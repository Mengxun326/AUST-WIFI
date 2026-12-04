#include "../../portalreply.h"
#include <QCoreApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QEventLoop>
#include <QTextStream>
#include <memory>

static void require(bool value, const char *message)
{
    if (!value) qFatal("%s", message);
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains("--login-real")) {
        QTextStream input(stdin);
        const QString user = input.readLine().trimmed();
        const QString password = input.readLine();
        if (user.isEmpty() || password.isEmpty()) return 2;
        const bool mobile = app.arguments().contains("--mobile");
        PortalReply reply(user, password, "aust", mobile, nullptr);
        QEventLoop loop;
        QObject::connect(&reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        const QByteArray body = reply.readAll();
        const auto object = PortalProtocol::parseObject(body);
        QTextStream(stdout) << "mode=" << (mobile ? "mobile" : "desktop")
            << " network_error=" << int(reply.error())
            << " http=" << reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()
            << " success=" << PortalProtocol::successful(body)
            << " result=" << object.value("result").toVariant().toString()
            << " ret_code=" << object.value("ret_code").toVariant().toString()
            << " message=" << PortalProtocol::message(body)
            << (reply.error() == QNetworkReply::NoError ? QString() : " " + reply.errorString()) << "\n";
        return reply.error() == QNetworkReply::NoError && PortalProtocol::successful(body) ? 0 : 1;
    }
    if (app.arguments().contains("--probe")) {
        QNetworkAccessManager manager;
        manager.setProxy(QNetworkProxy::NoProxy);
        for (const QString &path : {QString("a79.htm"), QString("a41.js"), QString("a40.js")}) {
            QNetworkRequest request(QUrl("http://10.255.0.19/" + path));
            request.setTransferTimeout(5000);
            auto reply = manager.get(request);
            QEventLoop loop;
            QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
            loop.exec();
            const auto body = reply->readAll();
            require(reply->error() == QNetworkReply::NoError, "read-only gateway probe");
            const QString source = QString::fromUtf8(body);
            if (path == "a41.js") require(PortalProtocol::variable(source, "epHTTPPort") == "801", "live gzip script decoded");
            if (path == "a40.js") require(!PortalProtocol::variable(source, "jsVersion").isEmpty(), "live function script version discovered");
            QTextStream(stdout) << path << ": HTTP OK, " << body.size() << " decoded bytes\n";
            reply->deleteLater();
        }
        return 0;
    }
    require(PortalProtocol::successful("cb({\"result\": \"ok\"})"), "JSONP ok");
    require(PortalProtocol::successful("{\"result\":1}"), "JSON number");
    require(PortalProtocol::successful("{\"result\":\"1\"}"), "JSON string");
    require(!PortalProtocol::successful("{\"result\":0,\"uid\":\"teacher@jzg\",\"ss5\":\"1\"}"), "failure with user metadata");
    require(!PortalProtocol::successful("{\"result\":10}"), "result 10 must fail");
    require(!PortalProtocol::successful("<script>var hint='login_ok';</script>"), "script text is not success");
    require(PortalProtocol::variable("var port=801;", "port") == "801", "numeric variable");
    require(PortalProtocol::encodeField("abc", "10.0.0.1") == "7f7c7d", "browser XOR vector");

    for (const int scenario : {0, 1, 2, 3, 4}) {
        const bool portal = scenario == 1;
        const bool captcha = scenario == 2;
        const bool teacher = scenario == 3;
        QTcpServer server;
        require(server.listen(QHostAddress::LocalHost), "listen");
        bool submitted = false;
        QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
            while (auto socket = server.nextPendingConnection()) {
                auto buffer = std::make_shared<QByteArray>();
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket, buffer] {
                    buffer->append(socket->readAll());
                    if (!buffer->contains("\r\n\r\n")) return;
                    const auto target = buffer->split(' ').value(1);
                    const QUrl url("http://localhost" + QString::fromLatin1(target));
                    QByteArray body;
                    if (url.path() == "/a79.htm") body = "ss5='10.0.0.1';ss4='123456abcdef';vlanid='115';";
                    else if (url.path() == "/a41.js") body = "epHTTPPort=" + QByteArray::number(server.serverPort()) + ";page_data_encrypt='1';encryption_type='0';";
                    else if (url.path() == "/a40.js") body = "var jsVersion='4.5.1';";
                    else if (url.path().endsWith("loadConfig")) body = captcha
                        ? "cb({\"data\":{\"captcha_enable\":1}})" : (portal
                        ? "cb({\"data\":{\"login_method\":1,\"account_prefix\":1,\"enable_slide_verify\":\"1\"}})" : "cb({\"code\":500,\"result\":0})");
                    else {
                        require(target.split('?').value(1).startsWith("callback="), "Dr.COM callback must be first");
                        const QUrlQuery query(url);
                        require(url.path() == (portal ? "/eportal/portal/login" : "/drcom/login"), "selected endpoint");
                        require(query.queryItemValue("upass", QUrl::FullyDecoded) == (portal ? PortalProtocol::encodeField("p+&= test", "10.0.0.1") : "p+&= test"), "special password preserved");
                        const QString account = teacher ? ",0,teacher@jzg" : ",1,student@aust";
                        require(query.queryItemValue("user_account", QUrl::FullyDecoded) == (portal ? PortalProtocol::encodeField(account, "10.0.0.1") : account), "terminal account prefix and suffix");
                        require(query.queryItemValue("encrypt") == (portal ? "1" : ""), "encryption flag");
                        require(query.queryItemValue("jsVersion") == (portal ? PortalProtocol::encodeField("4.5.1", "10.0.0.1") : "4.5.1"), "discovered script version");
                        require(query.queryItemValue("callback") == (portal ? PortalProtocol::encodeField("dr1003", "10.0.0.1") : "dr1003"), "callback follows browser encryption");
                        submitted = true;
                        body = "cb({\"result\":1})";
                    }
                    const QByteArray status = scenario == 4 && url.path().endsWith("/login") ? "404 Not Found" : "200 OK";
                    socket->write("HTTP/1.1 " + status + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
        QEventLoop loop;
        PortalReply reply(teacher ? "teacher@jzg" : "student", "p+&= test", teacher ? "jzg" : "aust", !teacher, nullptr,
            QUrl("http://127.0.0.1:" + QString::number(server.serverPort()) + "/"));
        QObject::connect(&reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        if (captcha) {
            require(reply.error() == QNetworkReply::AuthenticationRequiredError && !submitted, "captcha does not submit credentials");
        } else if (scenario == 4) {
            require(reply.error() != QNetworkReply::NoError && submitted, "network failure propagated");
            require(!reply.errorString().contains("upass") && !reply.errorString().contains("p+&= test"), "network errors omit credential URL");
        } else {
            require(reply.error() == QNetworkReply::NoError && submitted, "complete discovery and login");
            require(PortalProtocol::successful(reply.readAll()), "final reply readable");
        }
    }
    PortalReply cancelled("student", "unused", "aust", false, nullptr);
    int finishes = 0;
    QObject::connect(&cancelled, &QNetworkReply::finished, &app, [&] { ++finishes; });
    cancelled.abort();
    cancelled.abort();
    require(finishes == 1 && cancelled.error() == QNetworkReply::OperationCanceledError, "cancellation completes once");
    QTextStream(stdout) << "Portal protocol tests passed\n";
}
