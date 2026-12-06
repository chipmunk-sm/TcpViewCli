#include "collect/net_reader.h"

#include <arpa/inet.h>
#include <netinet/in.h>

#include <cstdio>
#include <cstring>

namespace tcpview {

namespace {

std::string decodeAddress(const char *hex, bool ipv6)
{
    if (ipv6) {
        uint32_t words[4] = {0, 0, 0, 0};
        if (std::sscanf(hex, "%08X%08X%08X%08X", &words[0], &words[1], &words[2], &words[3]) != 4)
            return std::string();
        return formatAddress(words, true);
    }
    uint32_t word = 0;
    if (std::sscanf(hex, "%X", &word) != 1)
        return std::string();
    return formatAddress(&word, false);
}

struct NetFile {
    Protocol protocol;
    const char *path;
};

const NetFile kNetFiles[] = {
    {Protocol::Tcp, "/proc/net/tcp"},   {Protocol::Udp, "/proc/net/udp"},   {Protocol::Tcp6, "/proc/net/tcp6"},
    {Protocol::Udp6, "/proc/net/udp6"}, {Protocol::Raw, "/proc/net/raw"},   {Protocol::Raw6, "/proc/net/raw6"},
};

}

std::string formatAddress(const void *bytes, bool ipv6)
{
    char text[INET6_ADDRSTRLEN] = {0};
    if (!inet_ntop(ipv6 ? AF_INET6 : AF_INET, bytes, text, sizeof(text)))
        return std::string();
    return text;
}

bool parseInetLine(const char *line, Protocol protocol, InetSocket &socket)
{
    char localHex[72] = {0};
    char remoteHex[72] = {0};
    unsigned int localPort = 0;
    unsigned int remotePort = 0;
    unsigned int state = 0;
    unsigned long long tx = 0;
    unsigned long long rx = 0;
    unsigned int uid = 0;
    unsigned long long inode = 0;

    int count = std::sscanf(line, "%*d: %64[0-9A-Fa-f]:%X %64[0-9A-Fa-f]:%X %X %llx:%llx %*x:%*x %*x %u %*d %llu",
                            localHex, &localPort, remoteHex, &remotePort, &state, &tx, &rx, &uid, &inode);
    if (count != 9)
        return false;

    bool ipv6 = isIpv6(protocol);
    socket.protocol = protocol;
    socket.localAddress = decodeAddress(localHex, ipv6);
    socket.remoteAddress = decodeAddress(remoteHex, ipv6);
    if (socket.localAddress.empty() || socket.remoteAddress.empty())
        return false;
    socket.localPort = static_cast<int>(localPort);
    socket.remotePort = static_cast<int>(remotePort);
    socket.state = state;
    socket.txQueue = tx;
    socket.rxQueue = rx;
    socket.uid = uid;
    socket.inode = inode;
    return true;
}

bool readInetFile(Protocol protocol, std::vector<InetSocket> &out)
{
    for (const auto &file : kNetFiles) {
        if (file.protocol != protocol)
            continue;
        FILE *fp = std::fopen(file.path, "re");
        if (!fp)
            return false;
        char line[1024];
        bool header = true;
        while (std::fgets(line, sizeof(line), fp)) {
            if (header) {
                header = false;
                continue;
            }
            InetSocket socket;
            if (parseInetLine(line, file.protocol, socket))
                out.push_back(std::move(socket));
        }
        std::fclose(fp);
        return true;
    }
    return false;
}

std::vector<InetSocket> readInetSockets()
{
    std::vector<InetSocket> result;
    for (const auto &file : kNetFiles)
        readInetFile(file.protocol, result);
    return result;
}

bool parseUnixLine(const char *line, UnixSocket &socket)
{
    unsigned int type = 0;
    unsigned int state = 0;
    unsigned long long inode = 0;
    int consumed = 0;
    if (std::sscanf(line, "%*x: %*x %*x %*x %x %x %llu%n", &type, &state, &inode, &consumed) != 3)
        return false;
    socket.type = static_cast<int>(type);
    socket.state = static_cast<int>(state);
    socket.inode = inode;
    const char *path = line + consumed;
    while (*path == ' ')
        ++path;
    socket.path = path;
    while (!socket.path.empty() && (socket.path.back() == '\n' || socket.path.back() == '\r'))
        socket.path.pop_back();
    return true;
}

std::unordered_map<uint64_t, UnixSocket> readUnixSockets()
{
    std::unordered_map<uint64_t, UnixSocket> result;
    FILE *fp = std::fopen("/proc/net/unix", "re");
    if (!fp)
        return result;
    char line[4096 + 128];
    bool header = true;
    while (std::fgets(line, sizeof(line), fp)) {
        if (header) {
            header = false;
            continue;
        }
        UnixSocket socket;
        if (parseUnixLine(line, socket) && socket.inode != 0)
            result.emplace(socket.inode, std::move(socket));
    }
    std::fclose(fp);
    return result;
}

}
