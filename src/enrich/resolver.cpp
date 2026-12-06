#include "enrich/resolver.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace tcpview {

struct Resolver::State {
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<std::string> queue;
    std::unordered_set<std::string> queued;
    std::unordered_map<std::string, std::string> cache;
    bool stop = false;
};

Resolver::Resolver(bool enabled, int threads)
    : m_enabled(enabled)
    , m_state(std::make_shared<State>())
{
    if (!m_enabled)
        return;
    for (int i = 0; i < threads; ++i)
        std::thread(&Resolver::worker, m_state).detach();
}

Resolver::~Resolver()
{
    {
        std::lock_guard<std::mutex> lock(m_state->mutex);
        m_state->stop = true;
        m_state->queue.clear();
    }
    m_state->cv.notify_all();
}

std::string Resolver::resolveNow(const std::string &address)
{
    if (address == "0.0.0.0" || address == "::")
        return "*";

    struct sockaddr_storage storage;
    std::memset(&storage, 0, sizeof(storage));
    socklen_t length = 0;
    auto *v4 = reinterpret_cast<struct sockaddr_in *>(&storage);
    auto *v6 = reinterpret_cast<struct sockaddr_in6 *>(&storage);
    if (inet_pton(AF_INET, address.c_str(), &v4->sin_addr) == 1) {
        v4->sin_family = AF_INET;
        length = sizeof(*v4);
    } else if (inet_pton(AF_INET6, address.c_str(), &v6->sin6_addr) == 1) {
        v6->sin6_family = AF_INET6;
        length = sizeof(*v6);
    } else {
        return "*";
    }

    char host[NI_MAXHOST] = {0};
    if (getnameinfo(reinterpret_cast<struct sockaddr *>(&storage), length, host, sizeof(host), nullptr, 0,
                    NI_NAMEREQD) != 0)
        return "*";
    return host;
}

bool Resolver::lookup(const std::string &address, std::string &host)
{
    if (!m_enabled)
        return false;
    std::lock_guard<std::mutex> lock(m_state->mutex);
    auto it = m_state->cache.find(address);
    if (it != m_state->cache.end()) {
        host = it->second;
        return true;
    }
    if (m_state->queued.insert(address).second) {
        m_state->queue.push_back(address);
        m_state->cv.notify_one();
    }
    return false;
}

void Resolver::worker(std::shared_ptr<State> state)
{
    while (true) {
        std::string address;
        {
            std::unique_lock<std::mutex> lock(state->mutex);
            state->cv.wait(lock, [&state] { return state->stop || !state->queue.empty(); });
            if (state->stop)
                return;
            address = std::move(state->queue.front());
            state->queue.pop_front();
        }
        std::string host = resolveNow(address);
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->stop)
            return;
        state->cache[address] = host;
        state->queued.erase(address);
    }
}

}
