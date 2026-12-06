#pragma once

#include "collect/types.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace tcpview {

std::vector<InetSocket> readInetSockets();
bool readInetFile(Protocol protocol, std::vector<InetSocket> &out);
std::string formatAddress(const void *bytes, bool ipv6);
std::unordered_map<uint64_t, UnixSocket> readUnixSockets();
bool parseInetLine(const char *line, Protocol protocol, InetSocket &socket);
bool parseUnixLine(const char *line, UnixSocket &socket);

}
