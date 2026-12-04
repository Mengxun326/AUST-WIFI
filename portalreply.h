#ifndef PORTALREPLY_H
#define PORTALREPLY_H

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTimer>
#include <QDateTime>
#include <QCryptographicHash>
#include <QUrlQuery>
#include <cstring>

namespace PortalProtocol {
inline QJsonObject parseObject(QByteArray body)
{
    body = body.trimmed();
    if (!body.startsWith('{')) {
        const int open = body.indexOf('(');
        const int close = body.lastIndexOf(')');
        if (open < 0 || close <= open) return {};
        body = body.mid(open + 1, close - open - 1);
    }
    return QJsonDocument::fromJson(body).object();
}

inline bool successful(const QByteArray &body)
{
    const auto object = parseObject(body);
    if (!object.isEmpty()) {
        const QString result = object.value("result").toVariant().toString();
        return result == "1" || result == "ok";
    }
    return body.contains("<!--Dr.COMWebLoginID_3.htm-->")
        || body.contains("<!--Dr.COMWebLoginID_1.htm-->");
}

inline QString message(const QByteArray &body)
{
    const auto object = parseObject(body);
    QString msg = object.value("msg").toString();
    if (msg.isEmpty()) msg = object.value("message").toString();
    // Only display server messages, never the full response containing account data.
    return msg.left(200);
}

inline QString variable(const QString &source, const QString &name, const QString &fallback = {})
{
    const QRegularExpression re("\\b" + QRegularExpression::escape(name)
        + "\\s*=\\s*(?:['\"]([^'\"]*)['\"]|([0-9]+))");
    const auto match = re.match(source);
    if (!match.hasMatch()) return fallback;
    return (match.captured(1).isNull() ? match.captured(2) : match.captured(1)).trimmed();
}

inline QString encodeField(const QString &value, const QString &keySource)
{
    ushort key = 0;
    for (const QChar ch : keySource) key ^= ch.unicode();
    QString out;
    for (const QChar ch : value) out += QString::number(ch.unicode() ^ key, 16).rightJustified(2, '0');
    return out;
}
}

// A single cancellable reply wraps portal discovery and the final authentication.
class PortalReply final : public QNetworkReply
{
public:
    PortalReply(const QString &user, const QString &password, const QString &server,
                bool mobile, QObject *parent, const QUrl &base = QUrl("http://10.255.0.19/"))
        : QNetworkReply(parent), m_manager(this), m_base(base), m_user(user),
          m_password(password), m_server(server), m_mobile(mobile)
    {
        m_manager.setProxy(QNetworkProxy::NoProxy);
        setUrl(base);
        open(QIODevice::ReadOnly);
        m_deadline.setSingleShot(true);
        connect(&m_deadline, &QTimer::timeout, this, [this] { fail(TimeoutError, QStringLiteral("认证流程超时，请检查校园网连接")); });
        m_deadline.start(30000);
        QTimer::singleShot(0, this, [this] { fetch(m_base.resolved(QUrl("a79.htm")), Stage::Page); });
    }

    ~PortalReply() override { stopRequest(); }
    void abort() override { if (!isFinished()) fail(OperationCanceledError, QStringLiteral("登录已取消")); }
    qint64 bytesAvailable() const override { return m_body.size() - m_offset + QNetworkReply::bytesAvailable(); }
    bool isSequential() const override { return true; }

protected:
    qint64 readData(char *data, qint64 maxSize) override
    {
        const qint64 count = qMin(maxSize, qint64(m_body.size()) - m_offset);
        if (!count) return -1;
        std::memcpy(data, m_body.constData() + m_offset, size_t(count));
        m_offset += count;
        return count;
    }

private:
    enum class Stage { Page, Script, Config, Functions, Login };
    void stopRequest()
    {
        if (!m_pending) return;
        disconnect(m_pending, nullptr, this, nullptr);
        m_pending->abort();
        m_pending->deleteLater();
        m_pending = nullptr;
    }
    void fail(NetworkError error, const QString &text)
    {
        if (isFinished()) return;
        stopRequest();
        m_deadline.stop();
        m_password.clear();
        setError(error, text);
        setFinished(true);
        emit errorOccurred(error);
        emit finished();
    }
    void fetch(QUrl url, Stage stage, const QUrlQuery &query = {})
    {
        if (isFinished()) return;
        if (!query.isEmpty()) {
            QUrlQuery ordered;
            const auto items = query.queryItems();
            for (const auto &item : items) if (item.first == "callback") ordered.addQueryItem(item.first, item.second);
            for (const auto &item : items) if (item.first != "callback") ordered.addQueryItem(item.first, item.second);
            // QUrlQuery preserves literal '+', whereas portal query parsing treats it as space.
            url.setQuery(ordered.query(QUrl::FullyEncoded).replace('+', "%2B"));
        }
        QNetworkRequest request(url);
        request.setTransferTimeout(stage == Stage::Login ? 12000 : 5000);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setHeader(QNetworkRequest::UserAgentHeader, m_mobile ? "Mozilla/5.0 (Linux; Android)" : "Mozilla/5.0 (Windows NT 10.0; Win64; x64)");
        request.setRawHeader("Referer", m_base.toEncoded());
        m_pending = m_manager.get(request);
        connect(m_pending, &QNetworkReply::finished, this, [this, stage] {
            auto reply = m_pending;
            m_pending = nullptr;
            const auto body = reply->readAll();
            const auto error = reply->error();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QString text = QStringLiteral("认证请求失败（网络错误 %1，HTTP %2）").arg(int(error)).arg(status);
            reply->deleteLater();
            if (stage == Stage::Login) {
                if (error != NoError) { fail(error, text); return; }
                m_deadline.stop();
                m_password.clear();
                m_body = body;
                setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
                setFinished(true);
                emit readyRead();
                emit finished();
            } else if (stage == Stage::Page) {
                if (error != NoError) { fail(error, text); return; }
                // Portal variables and script names are ASCII even on GBK pages.
                m_page = QString::fromLatin1(body);
                m_ip = PortalProtocol::variable(m_page, "v46ip", PortalProtocol::variable(m_page, "ss5", PortalProtocol::variable(m_page, "v4ip")));
                fetch(m_base.resolved(QUrl("a41.js")), Stage::Script);
            } else if (stage == Stage::Script) {
                if (error != NoError) { submit(); return; }
                m_script = QString::fromUtf8(body);
                m_portalBase = m_base;
                m_portalBase.setPort(PortalProtocol::variable(m_script, "epHTTPPort", "801").toInt());
                m_portalBase.setPath("/eportal/portal/");
                QUrlQuery query;
                query.addQueryItem("callback", "dr1003");
                query.addQueryItem("program_index", "");
                query.addQueryItem("wlan_vlan_id", PortalProtocol::variable(m_page, "vlanid", "1"));
                query.addQueryItem("wlan_user_ip", QString::fromLatin1(m_ip.toUtf8().toBase64()));
                query.addQueryItem("wlan_user_ipv6", QString::fromLatin1(PortalProtocol::variable(m_page, "v6ip").toUtf8().toBase64()));
                query.addQueryItem("wlan_ac_ip", "");
                query.addQueryItem("wlan_user_ssid", "");
                query.addQueryItem("wlan_user_areaid", "");
                query.addQueryItem("wlan_ap_mac", "000000000000");
                query.addQueryItem("gw_id", "000000000000");
                query.addQueryItem("jsVersion", "4.X");
                fetch(m_portalBase.resolved(QUrl("page/loadConfig")), Stage::Config, query);
            } else if (stage == Stage::Config) {
                if (error == NoError) m_config = PortalProtocol::parseObject(body).value("data").toObject();
                fetch(m_base.resolved(QUrl("a40.js")), Stage::Functions);
            } else {
                if (error == NoError) m_jsVersion = PortalProtocol::variable(QString::fromUtf8(body), "jsVersion", "4.X");
                submit();
            }
        });
    }

    void submit()
    {
        // A page-only slider does not imply that the Dr.COM client API requires it.
        if (m_config.value("captcha_enable").toVariant().toInt() != 0) {
            fail(AuthenticationRequiredError, QStringLiteral("校园网已启用验证码，请在浏览器完成认证"));
            return;
        }
        const int method = m_config.value("login_method").toVariant().toInt();
        if (method != 0 && method != 1 && method != 9) {
            fail(ProtocolFailure, QStringLiteral("当前认证方式需要在浏览器完成登录"));
            return;
        }
        QUrl url = method == 0 ? m_base.resolved(QUrl("drcom/login")) : m_portalBase.resolved(QUrl("login"));
        QUrlQuery query;
        const QString account = m_user.contains('@') ? m_user : m_user + '@' + m_server;
        QString password = m_password;
        const int cut = m_config.value("password_cut").toVariant().toInt();
        if (password.size() > 16) {
            if (cut == 1) password = password.left(8);
            else if (cut == 2) password = password.right(8);
            else if (cut == 3) password = password.left(16);
            else if (cut == 4) password = password.right(16);
        }
        if (method == 0 && m_config.value("en_md5").toVariant().toInt() != 0) {
            const QString pid = PortalProtocol::variable(m_page, "PID");
            const QString calg = PortalProtocol::variable(m_page, "CALG");
            if (pid.isEmpty() || calg.isEmpty()) {
                fail(ProtocolFailure, QStringLiteral("缺少认证摘要参数，请在浏览器完成登录"));
                return;
            }
            password = QString::fromLatin1(QCryptographicHash::hash((pid + password + calg).toUtf8(), QCryptographicHash::Md5).toHex()) + calg + pid;
        }
        query.addQueryItem("DDDDD", account);
        query.addQueryItem("upass", password);
        query.addQueryItem("0MKKey", "123456");
        query.addQueryItem("R1", "0");
        query.addQueryItem("R2", m_config.value("en_md5").toVariant().toInt() ? "1" : "");
        query.addQueryItem("R3", "0");
        query.addQueryItem("R6", m_mobile ? "1" : "0");
        query.addQueryItem("para", "00");
        query.addQueryItem("v6ip", PortalProtocol::variable(m_page, "v6ip"));
        const bool prefix = m_config.isEmpty() || m_config.value("account_prefix").toVariant().toInt() == 1;
        query.addQueryItem("user_account", (prefix ? (m_mobile ? ",1," : ",0,") : "") + account);
        query.addQueryItem("user_password", m_password);
        query.addQueryItem("wlan_user_ip", m_ip);
        query.addQueryItem("wlan_user_ipv6", PortalProtocol::variable(m_page, "v6ip"));
        query.addQueryItem("wlan_user_mac", PortalProtocol::variable(m_page, "ss4", "000000000000"));
        query.addQueryItem("wlan_ac_name", "");
        query.addQueryItem("wlan_ac_ip", "");
        query.addQueryItem("wlan_vlan_id", PortalProtocol::variable(m_page, "vlanid", "1"));
        query.addQueryItem("login_method", QString::number(method));
        query.addQueryItem("is_base64encode", "0");
        if (method != 0 && m_config.value("no_filter_accandpwd").toVariant().toInt() == 1) {
            const QString prefixedAccount = query.queryItemValue("user_account");
            query.removeAllQueryItems("user_account");
            query.removeAllQueryItems("user_password");
            query.removeAllQueryItems("is_base64encode");
            query.addQueryItem("user_account", QString::fromLatin1(prefixedAccount.toUtf8().toBase64()));
            query.addQueryItem("user_password", QString::fromLatin1(m_password.toUtf8().toBase64()));
            query.addQueryItem("is_base64encode", "1");
        }
        query.addQueryItem("user_agent", m_mobile ? "Mozilla/5.0 (Linux; Android)" : "Mozilla/5.0 (Windows NT 10.0; Win64; x64)");
        query.addQueryItem("terminal_type", m_mobile ? "2" : "1");
        query.addQueryItem("mac_type", m_mobile ? "1" : "0");
        query.addQueryItem("lang", "zh-cn");
        query.addQueryItem("operate", "portal_login");
        query.addQueryItem("business_type", "1");
        query.addQueryItem("enable_r3", m_config.value("enable_r3").toVariant().toString());
        query.addQueryItem("authex_enable", "0");
        query.addQueryItem("jsVersion", m_jsVersion);
        query.addQueryItem("callback", "dr1003");
        if (method != 0 && PortalProtocol::variable(m_script, "page_data_encrypt") == "1") {
            const QString key = PortalProtocol::variable(m_script, "encryption_type") == "1"
                ? PortalProtocol::variable(m_script, "secret_key") : m_ip;
            if (key.isEmpty()) { fail(ProtocolFailure, QStringLiteral("无法获取认证加密参数")); return; }
            QUrlQuery encrypted;
            for (const auto &item : query.queryItems()) encrypted.addQueryItem(item.first, PortalProtocol::encodeField(item.second, key));
            encrypted.addQueryItem("encrypt", "1");
            query = encrypted;
        }
        query.addQueryItem("v", QString::number(QDateTime::currentMSecsSinceEpoch()));
        fetch(url, Stage::Login, query);
    }

    QNetworkAccessManager m_manager;
    QNetworkReply *m_pending = nullptr;
    QTimer m_deadline;
    QUrl m_base, m_portalBase;
    QString m_user, m_password, m_server, m_page, m_script, m_ip;
    QString m_jsVersion = "4.X";
    QJsonObject m_config;
    bool m_mobile;
    QByteArray m_body;
    qint64 m_offset = 0;
};

#endif
