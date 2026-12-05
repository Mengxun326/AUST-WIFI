#pragma once
#include <windows.h>
#include <winhttp.h>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <stdexcept>
#include <vector>
#include <nlohmann/json.hpp>

namespace aust {
inline constexpr wchar_t Version[] = L"5.0.0-rc.3";
inline constexpr wchar_t ManifestUrl[] = L"https://www.meng-xun.top/aust-wifi/update.json";
using Json = nlohmann::json;
std::string utf8(std::wstring_view value);
std::wstring wide(std::string_view value);
std::wstring executable();
std::string base64(std::string_view value);
std::string unbase64(std::string_view value);
std::string hash(std::string_view value, bool md5 = false);
std::string hashFile(const std::filesystem::path& path);

struct Account { std::wstring user, password, server; bool valid() const { return !user.empty() && !password.empty() && !server.empty(); } };
struct Settings {
    Account student, teacher;
    bool autoLogin = true, autoStart = false, minimizeToTray = true;
    std::wstring theme = L"system";
    bool credentialError = false;
    Account effective() const { return teacher.valid() ? teacher : student; }
    bool configured() const { return effective().valid(); }
};
class ConfigStore {
public:
    explicit ConfigStore(std::wstring key = L"Software\\AUST_WIFI\\Config") : key_(std::move(key)) {}
    Settings load() const;
    void save(const Settings& settings) const;
    std::wstring read(std::wstring_view name, std::wstring_view fallback = {}) const;
    void write(std::wstring_view name, std::wstring_view value) const;
    static std::wstring protect(std::wstring_view password, std::wstring_view scope);
    static std::wstring unprotect(std::wstring_view password, std::wstring_view scope);
    static void autoStart(bool enabled);
private:
    Account account(std::wstring_view scope, bool& error) const;
    std::wstring key_;
};
struct Response { DWORD status = 0; std::string body; };
// Requests run on worker threads. Closing the active request cancels blocking I/O.
class Http {
public:
    explicit Http(bool direct = false);
    virtual ~Http();
    Http(const Http&) = delete;
    Http& operator=(const Http&) = delete;
    virtual Response get(const std::wstring& url, size_t maxBytes = 2 * 1024 * 1024);
    void download(const std::wstring& url, const std::filesystem::path& path, uint64_t size,
                  const std::function<void(uint64_t, uint64_t)>& progress);
    void cancel();
    bool cancelled() const { return cancelled_; }
    void deadline(std::chrono::seconds timeout) { deadline_ = std::chrono::steady_clock::now() + timeout; }
private:
    void request(const std::wstring& url, const std::function<void(const char*, size_t)>& sink, DWORD& status);
    HINTERNET session_ = nullptr, active_ = nullptr;
    std::mutex mutex_;
    std::atomic_bool cancelled_ = false;
    std::chrono::steady_clock::time_point deadline_ = std::chrono::steady_clock::now() + std::chrono::minutes(10);
};
struct NetworkInfo { bool wifi = false; std::wstring ssid; };
NetworkInfo networkInfo();
enum class State { Idle, Checking, NetworkAvailable, LoggingIn, Authenticated, Disconnected, CoolingDown, Paused, Configuring };
struct Snapshot { State state = State::Idle; std::wstring message, ssid, lastLogin; bool wifi = false, campus = false; };
struct LoginResult { bool success = false, retryable = false; std::wstring message; };
std::string portalVariable(const std::string& source, const std::string& key, const std::string& fallback = "");
Json portalObject(std::string body);
bool portalSuccess(const std::string& body);
std::wstring portalQuery(const std::vector<std::pair<std::string, std::string>>& fields);
LoginResult login(Http& http, const Account& account);
bool detectCampus(Http& http);

struct UpdateInfo { std::string version, url, sha256, notes; uint64_t size = 0; bool force = false; };
enum class UpdateFailure { Network, Manifest, Integrity, Storage };
struct UpdateError : std::runtime_error {
    UpdateFailure kind;
    explicit UpdateError(UpdateFailure reason) : std::runtime_error("Update failed"), kind(reason) {}
};
int compareVersions(const std::string& left, const std::string& right);
UpdateInfo parseManifest(const std::string& body);
UpdateInfo checkUpdate(Http& http);
std::filesystem::path downloadUpdate(Http& http, const UpdateInfo& info, const std::function<void(uint64_t,uint64_t)>& progress);
}
