#include "enrich/services.h"

#include <netdb.h>
#include <netinet/in.h>

#include <cstring>

namespace tcpview {

ServiceNames::ServiceNames()
{
    setservent(0);
    while (struct servent *entry = getservent()) {
        int port = ntohs(static_cast<uint16_t>(entry->s_port));
        if (std::strcmp(entry->s_proto, "tcp") == 0)
            m_tcp.emplace(port, entry->s_name);
        else if (std::strcmp(entry->s_proto, "udp") == 0)
            m_udp.emplace(port, entry->s_name);
    }
    endservent();
}

std::string ServiceNames::name(int port, bool tcp) const
{
    const auto &names = tcp ? m_tcp : m_udp;
    auto it = names.find(port);
    return it == names.end() ? std::string() : it->second;
}

std::string ServiceNames::format(int port, bool tcp) const
{
    auto service = name(port, tcp);
    if (service.empty())
        return std::to_string(port);
    return std::to_string(port) + " (" + service + ")";
}

}
