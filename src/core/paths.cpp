#include "core/paths.h"

#include <fcntl.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <climits>
#include <cstdlib>

namespace tcpview {

std::string homeDirectory()
{
    if (geteuid() == 0 && std::getenv("SUDO_UID")) {
        struct passwd *root = getpwuid(0);
        if (root && root->pw_dir && *root->pw_dir)
            return root->pw_dir;
    }
    const char *home = std::getenv("HOME");
    if (home && *home)
        return home;
    struct passwd *pw = getpwuid(getuid());
    if (pw && pw->pw_dir)
        return pw->pw_dir;
    return ".";
}

std::string expandHome(const std::string &path)
{
    if (path == "~")
        return homeDirectory();
    if (path.size() > 1 && path[0] == '~' && path[1] == '/')
        return homeDirectory() + path.substr(1);
    return path;
}

bool makeDirectories(const std::string &path)
{
    if (path.empty())
        return true;
    struct stat st;
    if (stat(path.c_str(), &st) == 0)
        return S_ISDIR(st.st_mode);
    auto slash = path.find_last_of('/');
    if (slash != std::string::npos && slash > 0 && !makeDirectories(path.substr(0, slash)))
        return false;
    return mkdir(path.c_str(), 0700) == 0 || errno == EEXIST;
}

std::string selfExecutable()
{
    char buffer[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (len <= 0)
        return "tcpview-cli";
    buffer[len] = 0;
    return buffer;
}

std::string runtimeDirectory()
{
    const char *runtime = std::getenv("XDG_RUNTIME_DIR");
    struct stat st;
    if (runtime && *runtime && stat(runtime, &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == getuid())
        return runtime;
    return "/tmp";
}

bool readFile(const std::string &path, std::string &content, size_t limit)
{
    content.clear();
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    char buffer[8192];
    while (content.size() < limit) {
        ssize_t got = read(fd, buffer, sizeof(buffer));
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0)
            break;
        content.append(buffer, static_cast<size_t>(got));
    }
    close(fd);
    if (content.size() > limit)
        content.resize(limit);
    return true;
}

}
