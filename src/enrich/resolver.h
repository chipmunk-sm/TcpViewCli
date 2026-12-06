#pragma once

#include <memory>
#include <string>

namespace tcpview {

class Resolver {
public:
    explicit Resolver(bool enabled, int threads = 2);
    ~Resolver();
    Resolver(const Resolver &) = delete;
    Resolver &operator=(const Resolver &) = delete;

    bool lookup(const std::string &address, std::string &host);
    bool enabled() const { return m_enabled; }
    static std::string resolveNow(const std::string &address);

private:
    struct State;
    static void worker(std::shared_ptr<State> state);

    bool m_enabled;
    std::shared_ptr<State> m_state;
};

}
