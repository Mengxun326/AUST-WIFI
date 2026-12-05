#include "engine.h"
#include <iomanip>
#include <sstream>

namespace aust {
Engine::Engine(std::function<void(Snapshot)> publish,std::function<std::shared_ptr<Http>()> httpFactory,std::function<NetworkInfo()> networkProbe)
    : publish_(std::move(publish)), httpFactory_(std::move(httpFactory)), networkProbe_(std::move(networkProbe)), thread_([this](std::stop_token token) { run(token); }) {}
Engine::~Engine() { stop(); }
void Engine::stop() {
    thread_.request_stop();
    { std::lock_guard lock(mutex_); if (active_) active_->cancel(); }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}
void Engine::configure(Settings settings) {
    { std::lock_guard lock(mutex_); settings_ = std::move(settings); ++generation_; refresh_ = true; if (active_) active_->cancel(); }
    wake_.notify_all();
}
void Engine::connect() { { std::lock_guard lock(mutex_); manual_ = true; } wake_.notify_all(); }
void Engine::cancelLogin() {std::lock_guard lock(mutex_); cancelLogin_=true; manual_=false; if(active_) active_->cancel();}
void Engine::refresh() { { std::lock_guard lock(mutex_); refresh_ = true; } wake_.notify_all(); }
void Engine::pause(bool value) {
    { std::lock_guard lock(mutex_); paused_ = value; refresh_ = true; if (active_) active_->cancel(); }
    wake_.notify_all();
}
void Engine::run(std::stop_token token) {
    Snapshot snapshot;
    int retries = 0;
    bool authenticated = false;
    bool credentialRejected = false;
    uint64_t generation = 0;
    auto next = std::chrono::steady_clock::now(), lastSuccess = next - std::chrono::minutes(1);
    auto publish = [&](State state, const std::wstring& message) { snapshot.state = state; snapshot.message = message; if (!token.stop_requested()) publish_(snapshot); };
    while (!token.stop_requested()) {
        Settings settings; bool manual, paused, explicitRefresh;
        {
            std::unique_lock lock(mutex_);
            wake_.wait_until(lock, next, [&] { return token.stop_requested() || manual_ || refresh_; });
            if (token.stop_requested()) break;
            manual = std::exchange(manual_, false); paused = paused_; explicitRefresh=refresh_; refresh_ = false; settings = settings_;
            if(generation!=generation_) { generation=generation_; retries=0; credentialRejected=false; authenticated=false; }
        }
        next = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        if (paused) { publish(State::Configuring, L"正在编辑账号，后台登录已暂停"); continue; }
        std::shared_ptr<Http> http;
        try {
            http = httpFactory_();
            { std::lock_guard lock(mutex_); active_ = http; cancelLogin_=false; }
            auto network = networkProbe_();
            bool networkChanged=snapshot.wifi!=network.wifi || snapshot.ssid!=network.ssid;
            if(networkChanged) authenticated=false;
            snapshot.wifi = network.wifi; snapshot.ssid = network.ssid;
            if(manual || explicitRefresh || networkChanged || (snapshot.state!=State::Authenticated && snapshot.state!=State::NetworkAvailable)) publish(State::Checking, L"正在识别网络环境");
            snapshot.campus = detectCampus(*http);
            if (!snapshot.campus) {
                authenticated=false;
                retries = 0;
                publish(State::Disconnected, L"未识别到校园网认证网关，请连接校园网或校园网路由器");
                continue;
            }
            bool online = false;
            if (!manual) {
                try { auto response = http->get(L"http://www.msftconnecttest.com/connecttest.txt", 4096); online = response.status == 200 && response.body == "Microsoft Connect Test"; } catch (...) {}
            }
            if (online) {
                retries = 0;
                publish(authenticated ? State::Authenticated : State::NetworkAvailable, authenticated ? L"校园网已连接" : L"网络可用，尚未由本程序验证账号登录");
                continue;
            }
            if (!manual && !settings.autoLogin) { publish(State::Paused, L"自动登录已关闭，可手动登录"); continue; }
            if (!manual && credentialRejected) { publish(State::Paused,L"认证未通过，已暂停重试。请修改账号或手动重试。"); continue; }
            if (!manual && std::chrono::steady_clock::now()-lastSuccess < std::chrono::seconds(15)) continue;
            auto credential = settings.effective();
            if(settings.credentialError) { publish(State::Idle,L"旧密码无法解密，请在账号页重新填写后再登录"); continue; }
            if (!credential.valid()) { publish(State::Idle, settings.credentialError ? L"密码无法解密，请在账号页重新填写" : L"请先配置学生或教师账号"); continue; }
            publish(State::LoggingIn, credential.server == L"jzg" ? L"正在使用教师账号登录" : L"正在使用学生账号登录");
            auto result = login(*http, credential);
            SecureZeroMemory(credential.password.data(), credential.password.size()*sizeof(wchar_t));
            {std::lock_guard lock(mutex_); if(cancelLogin_) throw std::runtime_error("Login cancelled");}
            if (result.success) {
                authenticated=true;
                retries = 0; lastSuccess = std::chrono::steady_clock::now();
                auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()); std::tm time{}; localtime_s(&time, &now);
                std::wostringstream text; text << std::put_time(&time,L"%m-%d %H:%M:%S"); snapshot.lastLogin = text.str();
                publish(State::Authenticated, result.message);
            } else {
                authenticated=false;
                publish(State::Disconnected,result.message);
                if (result.retryable && !manual) {
                    ++retries;
                    auto delay = retries <= 3 ? retries*3 : 30;
                    if (retries>3) retries=0;
                    next=std::chrono::steady_clock::now()+std::chrono::seconds(delay);
                    publish(State::CoolingDown,result.message + L"；稍后自动重试");
                } else { credentialRejected=!result.retryable; next=std::chrono::steady_clock::now()+std::chrono::minutes(1); }
            }
        } catch (const std::exception&) {
            if (token.stop_requested()) break;
            bool cancelled,editing;
            {std::lock_guard lock(mutex_); cancelled=std::exchange(cancelLogin_,false); editing=paused_;}
            publish(editing ? State::Configuring : cancelled ? State::Paused : State::Disconnected,
                editing ? L"账号修改尚未保存，后台登录已暂停" : cancelled ? L"已取消本次登录，30 秒后继续检测。自动登录设置未更改。" : L"网络请求未完成，请检查校园网连接后重试");
            next=std::chrono::steady_clock::now()+std::chrono::seconds(cancelled ? 30 : 15);
        }
        { std::lock_guard lock(mutex_); if (active_==http) active_.reset(); }
    }
}
}
