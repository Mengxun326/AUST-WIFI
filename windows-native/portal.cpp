#include "core.h"
#include <algorithm>
#include <regex>
#include <sstream>
#include <iomanip>

namespace aust {
namespace {
int integer(const Json& object, const char* key, int fallback = 0) {
    if (!object.contains(key)) return fallback;
    const auto& v = object[key];
    if (v.is_number_integer()) return v.get<int>();
    if (v.is_boolean()) return v.get<bool>() ? 1 : 0;
    if (v.is_string()) { try { return std::stoi(v.get<std::string>()); } catch (...) {} }
    return fallback;
}
std::string encode(const std::string& value, const std::string& key) {
    auto text = wide(value), secret = wide(key); unsigned short code = 0;
    for (auto ch : secret) code ^= ch;
    std::ostringstream out;
    for (auto ch : text) out << std::hex << std::setw(2) << std::setfill('0') << (static_cast<unsigned short>(ch) ^ code);
    return out.str();
}
std::string escaped(const std::string& value) {
    std::ostringstream out;
    for (unsigned char ch : value) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.' || ch == '~') out << ch;
        else out << '%' << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(ch);
    }
    return out.str();
}
}
std::string portalVariable(const std::string& source, const std::string& key, const std::string& fallback) {
    std::regex expression("\\b" + key + "\\s*=\\s*(?:['\"]([^'\"]*)['\"]|([0-9]+))");
    std::smatch match;
    return std::regex_search(source, match, expression) ? (match[1].matched ? match[1].str() : match[2].str()) : fallback;
}
Json portalObject(std::string body) {
    auto start = body.find_first_not_of(" \r\n\t");
    if (start == std::string::npos) return Json::object();
    if (body[start] != '{') {
        auto open = body.find('('), close = body.find_last_of(')');
        if (open == std::string::npos || close <= open) return Json::object();
        body = body.substr(open + 1, close - open - 1);
    }
    auto value = Json::parse(body, nullptr, false);
    return value.is_object() ? value : Json::object();
}
bool portalSuccess(const std::string& body) {
    auto object = portalObject(body);
    if (!object.empty()) {
        auto result = object.value("result", Json());
        return (result.is_number_integer() && result.get<int>() == 1) || (result.is_string() && (result == "1" || result == "ok"));
    }
    return body.find("<!--Dr.COMWebLoginID_3.htm-->") != std::string::npos || body.find("<!--Dr.COMWebLoginID_1.htm-->") != std::string::npos;
}
std::wstring portalQuery(const std::vector<std::pair<std::string,std::string>>& fields) {
    std::string out;
    auto append = [&](const auto& field) { if (!out.empty()) out += '&'; out += escaped(field.first) + '=' + escaped(field.second); };
    for (auto& field : fields) if (field.first == "callback") append(field);
    for (auto& field : fields) if (field.first != "callback") append(field);
    return wide(out);
}
bool detectCampus(Http& http) {
    auto response = http.get(L"http://10.255.0.19/a79.htm");
    return response.status == 200 && (response.body.find("Dr.COM") != std::string::npos || response.body.find("a41.js") != std::string::npos || response.body.find("v46ip") != std::string::npos);
}
LoginResult login(Http& http, const Account& credential) {
    if (!credential.valid()) return {false, false, L"请先配置完整的账号和密码"};
    http.deadline(std::chrono::seconds(30));
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    auto fetch = [&](const std::wstring& url, bool optional = false) {
        if (std::chrono::steady_clock::now() > deadline) throw std::runtime_error("Portal authentication timed out");
        auto response = http.get(url);
        if (response.status != 200 && !optional) throw std::runtime_error("Portal response unavailable");
        return response.status == 200 ? response.body : std::string();
    };
    auto page = fetch(L"http://10.255.0.19/a79.htm");
    if (page.find("a41.js") == std::string::npos && page.find("Dr.COM") == std::string::npos && page.find("v46ip") == std::string::npos)
        return {false, true, L"未识别到校园网认证页面，请检查网络连接"};
    std::string script;
    try { script = fetch(L"http://10.255.0.19/a41.js", true); } catch (...) {}
    auto ip = portalVariable(page, "v46ip", portalVariable(page, "ss5", portalVariable(page, "v4ip")));
    auto ipv6 = portalVariable(page, "v6ip"), vlan = portalVariable(page, "vlanid", "1");
    auto port = portalVariable(script, "epHTTPPort", "801");
    if (!std::regex_match(port, std::regex("[0-9]{1,5}")) || std::stoi(port) > 65535) throw std::runtime_error("Invalid portal port");
    auto portalBase = L"http://10.255.0.19:" + wide(port) + L"/eportal/portal/";
    Json config = Json::object();
    std::string functions;
    if (!script.empty()) {
        try {
            auto body = fetch(portalBase + L"page/loadConfig?" + portalQuery({{"callback","dr1003"}, {"program_index",""}, {"wlan_vlan_id",vlan}, {"wlan_user_ip",base64(ip)}, {"wlan_user_ipv6",base64(ipv6)}, {"wlan_ac_ip",""}, {"wlan_user_ssid",""}, {"wlan_user_areaid",""}, {"wlan_ap_mac","000000000000"}, {"gw_id","000000000000"}, {"jsVersion","4.X"}}), true);
            auto parsed = portalObject(body);
            if (parsed.contains("data") && parsed["data"].is_object()) config = parsed["data"];
        } catch (...) {}
        try { functions = fetch(L"http://10.255.0.19/a40.js", true); } catch (...) {}
    }
    if (integer(config, "captcha_enable")) return {false, false, L"校园网已启用验证码，请在浏览器完成认证"};
    int method = integer(config, "login_method");
    if (method != 0 && method != 1 && method != 9) return {false, false, L"当前认证方式需要在浏览器完成登录"};
    auto account = utf8(credential.user);
    if (account.find('@') == std::string::npos) account += '@' + utf8(credential.server);
    auto plain = credential.password, password = plain;
    if (password.size() > 16) {
        switch (integer(config, "password_cut")) {
        case 1: password = password.substr(0,8); break;
        case 2: password = password.substr(password.size()-8); break;
        case 3: password = password.substr(0,16); break;
        case 4: password = password.substr(password.size()-16); break;
        }
    }
    if (method == 0 && integer(config,"en_md5")) {
        auto pid = portalVariable(page,"PID"), calg = portalVariable(page,"CALG");
        if (pid.empty() || calg.empty()) return {false,false,L"缺少认证摘要参数，请在浏览器完成登录"};
        password = wide(hash(pid + utf8(password) + calg, true) + calg + pid);
    }
    auto prefixed = (config.empty() || integer(config,"account_prefix") == 1 ? ",0," : "") + account;
    bool b64 = method != 0 && integer(config,"no_filter_accandpwd") == 1;
    std::vector<std::pair<std::string,std::string>> fields{
        {"callback","dr1003"}, {"DDDDD",account}, {"upass",utf8(password)}, {"0MKKey","123456"},
        {"R1","0"}, {"R2",integer(config,"en_md5") ? "1" : ""}, {"R3","0"}, {"R6","0"}, {"para","00"}, {"v6ip",ipv6},
        {"user_account",b64 ? base64(prefixed) : prefixed}, {"user_password",b64 ? base64(utf8(plain)) : utf8(plain)},
        {"wlan_user_ip",ip}, {"wlan_user_ipv6",ipv6}, {"wlan_user_mac",portalVariable(page,"ss4","000000000000")},
        {"wlan_ac_name",""}, {"wlan_ac_ip",""}, {"wlan_vlan_id",vlan}, {"login_method",std::to_string(method)},
        {"is_base64encode",b64 ? "1" : "0"}, {"user_agent","Mozilla/5.0 (Windows NT 10.0; Win64; x64)"},
        {"terminal_type","1"}, {"mac_type","0"}, {"lang","zh-cn"}, {"operate","portal_login"}, {"business_type","1"},
        {"enable_r3",config.contains("enable_r3") ? (config["enable_r3"].is_string() ? config["enable_r3"].get<std::string>() : config["enable_r3"].dump()) : ""},
        {"authex_enable","0"}, {"jsVersion",portalVariable(functions,"jsVersion","4.X")}
    };
    if (method != 0 && portalVariable(script,"page_data_encrypt") == "1") {
        auto key = portalVariable(script,"encryption_type") == "1" ? portalVariable(script,"secret_key") : ip;
        if (key.empty()) return {false,false,L"无法获取认证加密参数"};
        for (auto& field : fields) field.second = encode(field.second,key);
        fields.emplace_back("encrypt","1");
    }
    fields.emplace_back("v",std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count()));
    auto url = (method == 0 ? std::wstring(L"http://10.255.0.19/drcom/login") : portalBase + L"login") + L"?" + portalQuery(fields);
    auto body = fetch(url);
    // Never surface response bodies or request URLs: both may contain credentials.
    if (portalSuccess(body)) return {true,false,credential.server == L"jzg" ? L"教师账号登录成功" : L"学生账号登录成功"};
    if (portalObject(body).empty()) return {false,true,L"认证返回了无法识别的内容，稍后重试"};
    return {false,false,L"认证未通过，请检查账号、密码和运营商，或在浏览器中确认账户状态"};
}
}
