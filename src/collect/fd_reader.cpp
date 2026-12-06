#include "collect/fd_reader.h"

#include "core/paths.h"
#include "core/text.h"

#include <dirent.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>

namespace tcpview {

namespace {

uint64_t bracketNumber(const std::string &target, size_t start)
{
    if (start >= target.size())
        return 0;
    return std::strtoull(target.c_str() + start, nullptr, 10);
}

}

OpenFile classifyLink(int fd, const std::string &target)
{
    OpenFile file;
    file.fd = fd;
    file.target = target;
    if (startsWith(target, "socket:[")) {
        file.kind = FileKind::Socket;
        file.inode = bracketNumber(target, 8);
    } else if (startsWith(target, "[0000]:")) {
        file.kind = FileKind::Socket;
        file.inode = bracketNumber(target, 7);
    } else if (startsWith(target, "pipe:[")) {
        file.kind = FileKind::Pipe;
        file.inode = bracketNumber(target, 6);
    } else if (startsWith(target, "anon_inode:")) {
        file.kind = FileKind::AnonInode;
    } else if (startsWith(target, "/memfd:")) {
        file.kind = FileKind::Memfd;
    } else if (endsWith(target, " (deleted)")) {
        file.kind = FileKind::Deleted;
    } else if (startsWith(target, "/dev/")) {
        file.kind = FileKind::Device;
    } else if (startsWith(target, "/")) {
        file.kind = FileKind::File;
    } else {
        file.kind = FileKind::Other;
    }
    return file;
}

bool readOpenFiles(int pid, std::vector<OpenFile> &files)
{
    files.clear();
    std::string base = "/proc/" + std::to_string(pid) + "/fd";
    DIR *dir = opendir(base.c_str());
    if (!dir)
        return false;
    char link[4096];
    std::string path;
    int denied = 0;
    while (struct dirent *entry = readdir(dir)) {
        if (entry->d_name[0] < '0' || entry->d_name[0] > '9')
            continue;
        path = base + "/" + entry->d_name;
        ssize_t len = readlink(path.c_str(), link, sizeof(link) - 1);
        if (len <= 0) {
            if (errno == EACCES || errno == EPERM)
                ++denied;
            continue;
        }
        link[len] = 0;
        files.push_back(classifyLink(std::atoi(entry->d_name), std::string(link, static_cast<size_t>(len))));
    }
    closedir(dir);
    if (denied > 0 && files.empty())
        return false;
    std::sort(files.begin(), files.end(), [](const OpenFile &a, const OpenFile &b) { return a.fd < b.fd; });
    return true;
}

std::string readFdInfo(int pid, int fd)
{
    std::string content;
    if (!readFile("/proc/" + std::to_string(pid) + "/fdinfo/" + std::to_string(fd), content, 16384))
        return std::string();
    return content;
}

}
