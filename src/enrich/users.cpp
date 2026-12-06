#include "enrich/users.h"

#include <pwd.h>

namespace tcpview {

const std::string &UserNames::name(unsigned int uid)
{
    auto it = m_cache.find(uid);
    if (it != m_cache.end())
        return it->second;
    struct passwd *pw = getpwuid(uid);
    std::string value = pw && pw->pw_name ? pw->pw_name : std::to_string(uid);
    return m_cache.emplace(uid, std::move(value)).first->second;
}

}
