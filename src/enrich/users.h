#pragma once

#include <string>
#include <unordered_map>

namespace tcpview {

class UserNames {
public:
    const std::string &name(unsigned int uid);

private:
    std::unordered_map<unsigned int, std::string> m_cache;
};

}
