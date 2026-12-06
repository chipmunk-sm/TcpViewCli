#pragma once

#include <map>
#include <string>

namespace tcpview {

class ServiceNames {
public:
    ServiceNames();
    std::string name(int port, bool tcp) const;
    std::string format(int port, bool tcp) const;

private:
    std::map<int, std::string> m_tcp;
    std::map<int, std::string> m_udp;
};

}
