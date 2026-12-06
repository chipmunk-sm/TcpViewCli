#include "collect/net_sampler.h"

#include "collect/scanner.h"
#include "collect/sock_diag.h"
#include "collect/socket_events.h"

#include <poll.h>

#include <algorithm>
#include <random>

namespace tcpview {

namespace {

const size_t kEventLimit = 100000;

}

NetSampler::NetSampler(size_t capacity)
    : m_capacity(capacity < 2 ? 2 : capacity)
{
}

NetSampler::~NetSampler()
{
    stop();
}

void NetSampler::start(int intervalMs)
{
    if (m_thread.joinable())
        return;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = false;
        m_intervalMs = std::max(20, intervalMs);
        m_queue.clear();
        m_queuedEvents = 0;
    }
    m_eventsState = EventsState::Starting;
    m_thread = std::thread(&NetSampler::run, this);
}

void NetSampler::stop()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
    }
    m_cv.notify_all();
    if (m_thread.joinable())
        m_thread.join();
    std::lock_guard<std::mutex> lock(m_mutex);
    m_queue.clear();
    m_queuedEvents = 0;
    m_eventsState = EventsState::Off;
}

void NetSampler::setPaused(bool paused)
{
    m_paused = paused;
    m_cv.notify_all();
}

std::vector<NetSample> NetSampler::take()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<NetSample> result(std::make_move_iterator(m_queue.begin()), std::make_move_iterator(m_queue.end()));
    m_queue.clear();
    m_queuedEvents = 0;
    return result;
}

std::vector<std::string> NetSampler::takeMessages()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<std::string> result;
    result.swap(m_messages);
    return result;
}

bool NetSampler::waitUntil(std::chrono::steady_clock::time_point next, SocketEventMonitor &monitor,
                           std::vector<DestroyedSocket> &destroyed, bool &lost)
{
    using clock = std::chrono::steady_clock;
    while (true) {
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            if (m_stop)
                return false;
            if (!monitor.isOpen()) {
                m_cv.wait_until(lock, next, [this] { return m_stop; });
                return !m_stop;
            }
        }
        auto now = clock::now();
        if (now >= next)
            return true;
        auto wait = std::chrono::duration_cast<std::chrono::milliseconds>(next - now).count() + 1;
        struct pollfd item = {monitor.fd(), POLLIN, 0};
        ::poll(&item, 1, static_cast<int>(std::min<long long>(wait, 50)));
        monitor.drain(destroyed, kEventLimit, lost);
        if (m_paused) {
            destroyed.clear();
            lost = false;
        }
    }
}

void NetSampler::run()
{
    using clock = std::chrono::steady_clock;
    InetLister lister;
    SocketEventMonitor monitor;
    std::string error;
    if (monitor.open(error)) {
        m_eventsState = EventsState::Active;
    } else {
        m_eventsState = EventsState::Failed;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_messages.push_back("Kernel socket events unavailable (" + error +
                             "): sockets shorter than the sample period may be missed");
    }

    std::minstd_rand random(static_cast<unsigned>(clock::now().time_since_epoch().count()));
    std::uniform_int_distribution<int> jitter(m_intervalMs * 3 / 4, m_intervalMs * 5 / 4);
    std::vector<DestroyedSocket> destroyed;
    bool lost = false;
    auto next = clock::now();
    while (waitUntil(next, monitor, destroyed, lost)) {
        auto started = clock::now();
        monitor.drain(destroyed, kEventLimit, lost);
        if (m_paused) {
            destroyed.clear();
            lost = false;
            next = started + std::chrono::milliseconds(jitter(random));
            continue;
        }
        NetSample sample;
        sample.time = std::time(nullptr);
        sample.monotonic = monotonicSeconds();
        sample.sockets = lister.list();
        sample.destroyed.swap(destroyed);
        sample.eventsLost = lost;
        lost = false;
        auto spent = clock::now() - started;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            bool dropped = false;
            while (!m_queue.empty() &&
                   (m_queue.size() >= m_capacity || m_queuedEvents + sample.destroyed.size() > kEventLimit)) {
                m_queuedEvents -= m_queue.front().destroyed.size();
                m_queue.pop_front();
                dropped = true;
            }
            if (dropped)
                (m_queue.empty() ? sample : m_queue.front()).gap = true;
            m_queuedEvents += sample.destroyed.size();
            m_queue.push_back(std::move(sample));
        }
        next = started + std::max<clock::duration>(std::chrono::milliseconds(jitter(random)), spent * 5);
    }
}

}
