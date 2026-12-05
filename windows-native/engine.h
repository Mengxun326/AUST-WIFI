#pragma once
#include "core.h"
#include <condition_variable>
#include <thread>

namespace aust {
class Engine {
public:
    explicit Engine(std::function<void(Snapshot)> publish,
                    std::function<std::shared_ptr<Http>()> httpFactory=[] {return std::make_shared<Http>(true);},
                    std::function<NetworkInfo()> networkProbe=networkInfo);
    ~Engine();
    void configure(Settings settings);
    void connect();
    void cancelLogin();
    void pause(bool value);
    void refresh();
    void stop();
private:
    void run(std::stop_token stop);
    std::function<void(Snapshot)> publish_;
    std::function<std::shared_ptr<Http>()> httpFactory_;
    std::function<NetworkInfo()> networkProbe_;
    std::mutex mutex_;
    std::condition_variable wake_;
    Settings settings_;
    bool manual_ = false, refresh_ = true, paused_ = false;
    bool cancelLogin_ = false;
    uint64_t generation_ = 0;
    std::shared_ptr<Http> active_;
    std::jthread thread_;
};
}
