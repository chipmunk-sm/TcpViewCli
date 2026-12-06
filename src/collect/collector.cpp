#include "collect/collector.h"

#include "collect/root_helper.h"
#include "collect/scanner.h"

#include <poll.h>

#include <chrono>

namespace tcpview {

Collector::Collector(int intervalMs)
    : m_intervalMs(intervalMs < 100 ? 100 : intervalMs)
{
}

Collector::~Collector()
{
    stop();
}

void Collector::start()
{
    if (m_thread.joinable())
        return;
    m_stop = false;
    m_thread = std::thread(&Collector::run, this);
}

void Collector::stop()
{
    m_sampler.stop();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
    }
    m_cv.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

void Collector::setPaused(bool paused)
{
    m_paused = paused;
    m_sampler.setPaused(paused);
    m_cv.notify_all();
}

void Collector::setSampling(int intervalMs)
{
    if (intervalMs <= 0) {
        m_sampler.stop();
        return;
    }
    m_sampler.setPaused(m_paused);
    m_sampler.start(intervalMs);
}

void Collector::refreshNow()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_refresh = true;
    }
    m_cv.notify_all();
}

void Collector::requestHelper(bool enable)
{
    m_helperWanted = enable;
    m_cv.notify_all();
}

std::shared_ptr<const Snapshot> Collector::latest(uint64_t &sequence) const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    sequence = m_sequence;
    return m_latest;
}

std::vector<CollectorMessage> Collector::takeMessages()
{
    std::vector<CollectorMessage> result;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        result.swap(m_messages);
    }
    for (auto &text : m_sampler.takeMessages())
        result.push_back({std::move(text), true});
    return result;
}

void Collector::publish(Snapshot &&snapshot)
{
    auto shared = std::make_shared<const Snapshot>(std::move(snapshot));
    std::lock_guard<std::mutex> lock(m_mutex);
    m_latest = std::move(shared);
    ++m_sequence;
}

void Collector::message(const std::string &text, bool error)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_messages.push_back({text, error});
}

void Collector::run()
{
    using clock = std::chrono::steady_clock;
    HelperLink helper;
    SnapshotDecoder decoder;
    auto nextScan = clock::now();
    bool announced = false;

    while (true) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_stop)
                break;
            if (m_refresh) {
                m_refresh = false;
                nextScan = clock::now();
            }
        }

        if (m_helperWanted && !helper.active()) {
            std::string error;
            decoder.reset();
            if (helper.start(m_intervalMs, error)) {
                m_helperActive = true;
                announced = false;
            } else {
                m_helperWanted = false;
                message(error, true);
            }
        } else if (!m_helperWanted && helper.active()) {
            helper.stop();
            m_helperActive = false;
            message("Root helper stopped", false);
            nextScan = clock::now();
        }

        if (helper.active()) {
            struct pollfd pfd = {helper.fd(), POLLIN, 0};
            int ready = ::poll(&pfd, 1, 200);
            bool got = helper.readAvailable(decoder);
            Snapshot snapshot;
            if (decoder.take(snapshot)) {
                if (!announced) {
                    announced = true;
                    message("Root helper started: processes of all users are visible", false);
                }
                if (!m_paused)
                    publish(std::move(snapshot));
            }
            std::string error;
            if (helper.checkExit(error)) {
                m_helperActive = false;
                m_helperWanted = false;
                message(error, true);
                nextScan = clock::now();
            } else if (ready > 0 && !got) {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_cv.wait_for(lock, std::chrono::milliseconds(50), [this] { return m_stop; });
            }
            continue;
        }

        auto now = clock::now();
        if (now >= nextScan && !m_paused) {
            publish(scanSystem());
            nextScan = clock::now() + std::chrono::milliseconds(m_intervalMs);
        }

        std::unique_lock<std::mutex> lock(m_mutex);
        auto wakeAt = std::min(nextScan, clock::now() + std::chrono::milliseconds(250));
        m_cv.wait_until(lock, wakeAt, [this] {
            return m_stop || m_refresh || (m_helperWanted && !m_helperActive) || (!m_helperWanted && m_helperActive);
        });
    }
    helper.stop();
    m_helperActive = false;
}

}
