#pragma once

#include "collect/net_sampler.h"
#include "collect/types.h"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tcpview {

struct CollectorMessage {
    std::string text;
    bool error = false;
};

class Collector {
public:
    explicit Collector(int intervalMs);
    ~Collector();
    Collector(const Collector &) = delete;
    Collector &operator=(const Collector &) = delete;

    void start();
    void stop();
    void setPaused(bool paused);
    void refreshNow();
    void requestHelper(bool enable);
    bool helperActive() const { return m_helperActive; }
    bool helperWanted() const { return m_helperWanted; }
    std::shared_ptr<const Snapshot> latest(uint64_t &sequence) const;
    std::vector<CollectorMessage> takeMessages();
    void setSampling(int intervalMs);
    bool sampling() const { return m_sampler.running(); }
    std::vector<NetSample> takeNetSamples() { return m_sampler.take(); }
    bool socketEventsActive() const { return m_sampler.eventsState() == NetSampler::EventsState::Active; }

private:
    void run();
    void publish(Snapshot &&snapshot);
    void message(const std::string &text, bool error);

    int m_intervalMs;
    std::thread m_thread;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_stop = false;
    bool m_refresh = false;
    std::atomic<bool> m_paused{false};
    std::atomic<bool> m_helperWanted{false};
    std::atomic<bool> m_helperActive{false};
    std::shared_ptr<const Snapshot> m_latest;
    uint64_t m_sequence = 0;
    std::vector<CollectorMessage> m_messages;
    NetSampler m_sampler;
};

}
