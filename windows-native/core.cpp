#include "core.h"
#include <bcrypt.h>
#include <wincrypt.h>
#include <wlanapi.h>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace aust {
namespace {
struct Key { HKEY value = nullptr; ~Key() { if (value) RegCloseKey(value); } };
struct Internet { HINTERNET value = nullptr; ~Internet() { if (value) WinHttpCloseHandle(value); } };
void require(bool ok, const char* error) { if (!ok) throw std::runtime_error(error); }
std::wstring scoped(std::wstring_view scope, std::wstring_view name) {
    return scope.empty() ? std::wstring(name) : std::wstring(scope) + L"\\" + std::wstring(name);
}
std::wstring crypt(std::wstring_view input, std::wstring_view scope, bool decrypt) {
    if (input.empty()) return {};
    std::string bytes = decrypt ? unbase64(utf8(input.starts_with(L"dpapi:") ? input.substr(6) : input)) : utf8(input);
    auto entropy = std::string("AUST-WIFI credential v1:") + utf8(scope);
    DATA_BLOB data{static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE*>(bytes.data())};
    DATA_BLOB salt{static_cast<DWORD>(entropy.size()), reinterpret_cast<BYTE*>(entropy.data())}, output{};
    BOOL ok = decrypt ? CryptUnprotectData(&data, nullptr, &salt, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)
                      : CryptProtectData(&data, L"AUST-WIFI credential", &salt, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output);
    SecureZeroMemory(bytes.data(), bytes.size());
    require(ok != FALSE, "Unable to protect or decrypt account. Re-enter your password.");
    std::string result(reinterpret_cast<char*>(output.pbData), output.cbData);
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    auto value = decrypt ? wide(result) : L"dpapi:" + wide(base64(result));
    SecureZeroMemory(result.data(), result.size());
    return value;
}
}
std::string utf8(std::wstring_view value) {
    if (value.empty()) return {};
    int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    require(count > 0, "Invalid Unicode text");
    std::string result(count, 0);
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), result.data(), count, nullptr, nullptr);
    return result;
}
std::wstring wide(std::string_view value) {
    if (value.empty()) return {};
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    require(count > 0, "Invalid UTF-8 response");
    std::wstring result(count, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), result.data(), count);
    return result;
}
std::wstring executable() {
    std::wstring path(32768, 0);
    auto count = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    require(count > 0 && count < path.size(), "Unable to locate application");
    path.resize(count); return path;
}
std::string base64(std::string_view value) {
    if(value.empty()) return {};
    DWORD size = 0;
    require(CryptBinaryToStringA(reinterpret_cast<const BYTE*>(value.data()), static_cast<DWORD>(value.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &size), "Base64 error");
    std::string out(size, 0);
    CryptBinaryToStringA(reinterpret_cast<const BYTE*>(value.data()), static_cast<DWORD>(value.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, out.data(), &size);
    out.resize(size); while(!out.empty() && out.back()==0) out.pop_back(); return out;
}
std::string unbase64(std::string_view value) {
    if(value.empty()) return {};
    DWORD size = 0;
    require(CryptStringToBinaryA(value.data(), static_cast<DWORD>(value.size()), CRYPT_STRING_BASE64, nullptr, &size, nullptr, nullptr), "Invalid base64");
    std::string out(size, 0);
    require(CryptStringToBinaryA(value.data(), static_cast<DWORD>(value.size()), CRYPT_STRING_BASE64, reinterpret_cast<BYTE*>(out.data()), &size, nullptr, nullptr), "Invalid base64");
    out.resize(size); return out;
}
std::wstring ConfigStore::read(std::wstring_view name, std::wstring_view fallback) const {
    DWORD type = 0, size = 0;
    auto full = key_ + L"\\" + std::wstring(name);
    auto split = full.find_last_of(L'\\');
    auto path = full.substr(0, split), field = full.substr(split + 1);
    if (RegGetValueW(HKEY_CURRENT_USER, path.c_str(), field.c_str(), RRF_RT_REG_SZ | RRF_RT_REG_DWORD, &type, nullptr, &size) != ERROR_SUCCESS) return std::wstring(fallback);
    if (type == REG_DWORD) {
        DWORD v = 0; size = sizeof(v);
        require(RegGetValueW(HKEY_CURRENT_USER, path.c_str(), field.c_str(), RRF_RT_REG_DWORD, nullptr, &v, &size) == ERROR_SUCCESS, "Unable to read setting");
        return v ? L"true" : L"false";
    }
    std::wstring value(size / sizeof(wchar_t), 0);
    require(RegGetValueW(HKEY_CURRENT_USER, path.c_str(), field.c_str(), RRF_RT_REG_SZ, nullptr, value.data(), &size) == ERROR_SUCCESS, "Unable to read setting");
    while (!value.empty() && value.back() == 0) value.pop_back();
    return value;
}
void ConfigStore::write(std::wstring_view name, std::wstring_view value) const {
    auto full = key_ + L"\\" + std::wstring(name);
    auto split = full.find_last_of(L'\\');
    Key key;
    require(RegCreateKeyExW(HKEY_CURRENT_USER, full.substr(0, split).c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key.value, nullptr) == ERROR_SUCCESS, "Unable to open settings");
    std::wstring text(value);
    require(RegSetValueExW(key.value, full.substr(split + 1).c_str(), 0, REG_SZ, reinterpret_cast<const BYTE*>(text.c_str()), static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS, "Unable to save settings");
}
std::wstring ConfigStore::protect(std::wstring_view password, std::wstring_view scope) { return crypt(password, scope, false); }
std::wstring ConfigStore::unprotect(std::wstring_view password, std::wstring_view scope) { return crypt(password, scope, true); }
Account ConfigStore::account(std::wstring_view scope, bool& error) const {
    Account out{read(scoped(scope, L"user")), {}, read(scoped(scope, L"server"), scope == L"teacher" ? L"jzg" : L"aust")};
    if (out.user.empty()) return out;
    auto encrypted = read(scoped(scope, L"password_dpapi"));
    if (!encrypted.empty()) {
        try { out.password = unprotect(encrypted, scope); } catch (...) { error = true; }
    } else out.password = read(scoped(scope, L"password"));
    if (scope == L"teacher") out.server = L"jzg";
    return out;
}
Settings ConfigStore::load() const {
    Settings out;
    out.student = account(L"student", out.credentialError);
    out.teacher = account(L"teacher", out.credentialError);
    if (out.student.user.empty() && out.teacher.user.empty() && read(L"nativeSchema")!=L"1") {
        auto old = account(L"", out.credentialError);
        if (old.server == L"jzg" || read(L"userType") == L"teacher") out.teacher = old;
        else out.student = old;
    }
    auto boolean = [this](const wchar_t* key, bool fallback) { auto v = read(key, fallback ? L"true" : L"false"); return v == L"true" || v == L"1"; };
    out.autoStart = boolean(L"autoStart", false);
    out.minimizeToTray = boolean(L"minimizeToTray", true);
    out.autoLogin = boolean(L"autoLogin", true);
    out.theme = read(L"theme", L"system");
    return out;
}
void ConfigStore::save(const Settings& s) const {
    // Encrypt both passwords before writing anything; DPAPI failure must not erase old credentials.
    auto student = protect(s.student.password, L"student"), teacher = protect(s.teacher.password, L"teacher");
    for (auto scope : {L"student", L"teacher"}) {
        const auto& a = std::wstring_view(scope) == L"student" ? s.student : s.teacher;
        write(scoped(scope, L"user"), a.user);
        write(scoped(scope, L"password_dpapi"), std::wstring_view(scope) == L"student" ? student : teacher);
        write(scoped(scope, L"server"), a.server);
        write(scoped(scope, L"password_storage"), L"Windows DPAPI");
        write(scoped(scope, L"password"), L"");
    }
    write(L"autoStart", s.autoStart ? L"true" : L"false");
    write(L"minimizeToTray", s.minimizeToTray ? L"true" : L"false");
    write(L"autoLogin", s.autoLogin ? L"true" : L"false");
    write(L"theme", s.theme);
    write(L"nativeSchema", L"1");
    write(L"password", L"");
}
void ConfigStore::autoStart(bool enabled) {
    Key key;
    require(RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key.value, nullptr) == ERROR_SUCCESS, "Unable to change startup setting");
    if (enabled) {
        auto value = L"\"" + executable() + L"\" --background";
        require(RegSetValueExW(key.value, L"AUST_WIFI", 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>((value.size()+1)*sizeof(wchar_t))) == ERROR_SUCCESS, "Unable to enable startup");
    } else { auto code = RegDeleteValueW(key.value, L"AUST_WIFI"); require(code == ERROR_SUCCESS || code == ERROR_FILE_NOT_FOUND, "Unable to disable startup"); }
}
Http::Http(bool direct) {
    session_ = WinHttpOpen(L"AUST-WiFi/5.0 (Windows NT 10.0; Win64; x64)", direct ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    require(session_ != nullptr, "Unable to initialize Windows HTTP");
    WinHttpSetTimeouts(session_, 4000, 4000, 5000, 8000);
}
Http::~Http() { cancel(); if (session_) WinHttpCloseHandle(session_); }
void Http::cancel() {
    cancelled_ = true;
    std::lock_guard lock(mutex_);
    if (active_) { WinHttpCloseHandle(active_); active_ = nullptr; }
}
void Http::request(const std::wstring& url, const std::function<void(const char*, size_t)>& sink, DWORD& status) {
    require(!cancelled_, "Request cancelled");
    URL_COMPONENTS parts{sizeof(parts)};
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    require(WinHttpCrackUrl(url.c_str(), 0, 0, &parts), "Invalid URL");
    require(parts.nScheme == INTERNET_SCHEME_HTTP || parts.nScheme == INTERNET_SCHEME_HTTPS, "Unsupported URL scheme");
    std::wstring host(parts.lpszHostName, parts.dwHostNameLength), path(parts.lpszUrlPath, parts.dwUrlPathLength);
    if (parts.dwExtraInfoLength) path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    Internet connection{WinHttpConnect(session_, host.c_str(), parts.nPort, 0)};
    require(connection.value != nullptr, "Connection failed");
    auto request = WinHttpOpenRequest(connection.value, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    require(request != nullptr, "Unable to create request");
    { std::lock_guard lock(mutex_); if (cancelled_) { WinHttpCloseHandle(request); throw std::runtime_error("Request cancelled"); } active_ = request; }
    auto cleanup = [&] { std::lock_guard lock(mutex_); if (active_ == request) { WinHttpCloseHandle(request); active_ = nullptr; } };
    try {
        auto remaining=std::chrono::duration_cast<std::chrono::milliseconds>(deadline_-std::chrono::steady_clock::now()).count();
        require(remaining>0,"Request deadline exceeded");
        int timeout=static_cast<int>(std::min<int64_t>(8000,remaining));
        WinHttpSetTimeouts(request,timeout,timeout,timeout,timeout);
        DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect));
        require(WinHttpSendRequest(request, L"Cache-Control: no-cache\r\n", static_cast<DWORD>(-1), nullptr, 0, 0, 0), "Network request failed");
        require(WinHttpReceiveResponse(request, nullptr), "Network response failed or timed out");
        DWORD bytes = sizeof(status);
        require(WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &bytes, nullptr), "Invalid HTTP response");
        char buffer[32768]; DWORD count;
        while (true) {
            require(!cancelled_, "Request cancelled");
            require(std::chrono::steady_clock::now()<deadline_, "Request deadline exceeded");
            require(WinHttpReadData(request, buffer, sizeof(buffer), &count), "Download failed or timed out");
            if (!count) break;
            sink(buffer, count);
        }
        cleanup();
    } catch (...) { cleanup(); throw; }
}
Response Http::get(const std::wstring& url, size_t maxBytes) {
    Response out;
    request(url, [&](const char* data, size_t count) { require(out.body.size()+count <= maxBytes, "Response too large"); out.body.append(data, count); }, out.status);
    return out;
}
void Http::download(const std::wstring& url, const std::filesystem::path& path, uint64_t size, const std::function<void(uint64_t,uint64_t)>& progress) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if(!file.good()) throw UpdateError(UpdateFailure::Storage);
    uint64_t total = 0; DWORD status = 0;
    try {
        request(url, [&](const char* data, size_t count) {
            total += count; require(total <= size, "Installer exceeds signed size");
            file.write(data, count); if(!file.good()) throw UpdateError(UpdateFailure::Storage); progress(total, size);
        }, status);
        file.close(); if(!file.good()) throw UpdateError(UpdateFailure::Storage);
        if(status!=200) throw UpdateError(UpdateFailure::Network);
        if(total!=size) throw UpdateError(UpdateFailure::Integrity);
    } catch (const UpdateError&) { file.close(); std::error_code error; std::filesystem::remove(path,error); throw; }
    catch(...) {file.close(); std::error_code error; std::filesystem::remove(path,error); throw UpdateError(UpdateFailure::Network);}
}
std::string hash(std::string_view value, bool md5) {
    BCRYPT_ALG_HANDLE algorithm = nullptr; BCRYPT_HASH_HANDLE h = nullptr;
    require(BCryptOpenAlgorithmProvider(&algorithm, md5 ? BCRYPT_MD5_ALGORITHM : BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0, "Hash unavailable");
    std::vector<unsigned char> digest(md5 ? 16 : 32);
    auto status = BCryptCreateHash(algorithm, &h, nullptr, 0, nullptr, 0, 0);
    if (status >= 0) status = BCryptHashData(h, reinterpret_cast<PUCHAR>(const_cast<char*>(value.data())), static_cast<ULONG>(value.size()), 0);
    if (status >= 0) status = BCryptFinishHash(h, digest.data(), static_cast<ULONG>(digest.size()), 0);
    if (h) BCryptDestroyHash(h); BCryptCloseAlgorithmProvider(algorithm, 0);
    require(status >= 0, "Hash failed");
    std::ostringstream out; for (auto b : digest) out << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(b); return out.str();
}
std::string hashFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    require(file.good(), "Unable to read installer");
    // Installers are capped at 256 MiB by the signed manifest validator.
    std::string bytes((std::istreambuf_iterator<char>(file)), {});
    require(!file.bad(), "Unable to read complete installer"); return hash(bytes);
}
NetworkInfo networkInfo() {
    NetworkInfo out; HANDLE client = nullptr; DWORD version = 0;
    if (WlanOpenHandle(2, nullptr, &version, &client) != ERROR_SUCCESS) return out;
    PWLAN_INTERFACE_INFO_LIST interfaces = nullptr;
    if (WlanEnumInterfaces(client, nullptr, &interfaces) == ERROR_SUCCESS) {
        for (DWORD i=0; i<interfaces->dwNumberOfItems; ++i) {
            auto& iface = interfaces->InterfaceInfo[i];
            if (iface.isState != wlan_interface_state_connected) continue;
            out.wifi = true;
            DWORD size = 0; PWLAN_CONNECTION_ATTRIBUTES connection = nullptr;
            if (WlanQueryInterface(client, &iface.InterfaceGuid, wlan_intf_opcode_current_connection, nullptr, &size, reinterpret_cast<PVOID*>(&connection), nullptr) == ERROR_SUCCESS) {
                auto& ssid = connection->wlanAssociationAttributes.dot11Ssid;
                try { out.ssid = wide(std::string(reinterpret_cast<char*>(ssid.ucSSID), ssid.uSSIDLength)); } catch (...) {}
                WlanFreeMemory(connection);
            }
            break;
        }
        WlanFreeMemory(interfaces);
    }
    WlanCloseHandle(client, nullptr); return out;
}
}
