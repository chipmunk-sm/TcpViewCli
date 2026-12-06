#pragma once

#include "collect/types.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tcpview {

class SocketEventMonitor;

class NetSampler {
public:
    enum class EventsState { Off, Starting, Active, Failed };

    explicit NetSampler(size_t capacity = 64);
    ~NetSampler();
    NetSampler(const NetSampler &) = delete;
    NetSampler &operator=(const NetSampler &) = delete;

    void start(int intervalMs);
    void stop();
    bool running() const { return m_thread.joinable(); }
    void setPaused(bool paused);
    std::vector<NetSample> take();
    std::vector<std::string> takeMessages();
    EventsState eventsState() const { return m_eventsState; }

private:
    void run();
    bool waitUntil(std::chrono::steady_clock::time_point next, SocketEventMonitor &monitor,
                   std::vector<DestroyedSocket> &destroyed, bool &lost);

    size_t m_capacity;
    int m_intervalMs = 100;
    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_stop = false;
    std::atomic<bool> m_paused{false};
    std::atomic<EventsState> m_eventsState{EventsState::Off};
    std::deque<NetSample> m_queue;
    size_t m_queuedEvents = 0;
    std::vector<std::string> m_messages;
};

}
