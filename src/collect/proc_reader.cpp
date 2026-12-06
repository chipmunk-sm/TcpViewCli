#include "collect/proc_reader.h"

#include "core/paths.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sstream>
#include <vector>

namespace tcpview {

namespace {

constexpr size_t kMaxCommandLength = 4096;
constexpr uint64_t kKernelThreadFlag = 0x00200000;

bool isNumber(const char *text)
{
    if (!text || !*text)
        return false;
    for (const char *p = text; *p; ++p) {
        if (*p < '0' || *p > '9')
            return false;
    }
    return true;
}

uint64_t meminfoValue(const std::string &content, const char *key)
{
    auto pos = content.find(key);
    if (pos == std::string::npos)
        return 0;
    return std::strtoull(content.c_str() + pos + std::strlen(key), nullptr, 10) * 1024;
}

}

SystemInfo readSystemInfo()
{
    SystemInfo info;
    std::string content;
    if (readFile("/proc/loadavg", content))
        std::sscanf(content.c_str(), "%lf %lf %lf", &info.load[0], &info.load[1], &info.load[2]);
    if (readFile("/proc/uptime", content))
        std::sscanf(content.c_str(), "%lf", &info.uptimeSec);
    if (readFile("/proc/meminfo", content)) {
        info.memTotalBytes = meminfoValue(content, "MemTotal:");
        info.memAvailableBytes = meminfoValue(content, "MemAvailable:");
    }
    long hz = sysconf(_SC_CLK_TCK);
    info.ticksPerSecond = hz > 0 ? hz : 100;
    info.bootTime = std::time(nullptr) - static_cast<std::time_t>(info.uptimeSec);
    char host[256] = {0};
    if (gethostname(host, sizeof(host) - 1) == 0)
        info.hostname = host;
    return info;
}

bool parseStatLine(const std::string &line, Process &process, uint64_t &flags)
{
    auto open = line.find('(');
    auto close = line.rfind(')');
    if (open == std::string::npos || close == std::string::npos || close < open)
        return false;
    process.name = line.substr(open + 1, close - open - 1);
    std::istringstream in(line.substr(close + 1));
    std::vector<std::string> fields;
    std::string field;
    while (fields.size() < 22 && in >> field)
        fields.push_back(field);
    if (fields.size() < 22)
        return false;
    process.state = fields[0].empty() ? '?' : fields[0][0];
    process.ppid = std::atoi(fields[1].c_str());
    flags = std::strtoull(fields[6].c_str(), nullptr, 10);
    process.cpuTicks = std::strtoull(fields[11].c_str(), nullptr, 10) + std::strtoull(fields[12].c_str(), nullptr, 10);
    process.nice = std::atoi(fields[16].c_str());
    process.threads = std::atoi(fields[17].c_str());
    process.startTicks = std::strtoull(fields[19].c_str(), nullptr, 10);
    static const long pageSize = sysconf(_SC_PAGESIZE);
    process.rssBytes = std::strtoull(fields[21].c_str(), nullptr, 10) * static_cast<uint64_t>(pageSize > 0 ? pageSize : 4096);
    return true;
}

std::string readCommandLine(int pid)
{
    std::string content;
    if (!readFile("/proc/" + std::to_string(pid) + "/cmdline", content, kMaxCommandLength))
        return std::string();
    for (auto &c : content) {
        unsigned char ch = static_cast<unsigned char>(c);
        if (ch < 0x20 || ch == 0x7f)
            c = ' ';
    }
    while (!content.empty() && content.back() == ' ')
        content.pop_back();
    return content;
}

bool readProcess(int pid, Process &process)
{
    std::string base = "/proc/" + std::to_string(pid);
    std::string line;
    if (!readFile(base + "/stat", line, 4096))
        return false;
    uint64_t flags = 0;
    if (!parseStatLine(line, process, flags))
        return false;
    process.pid = pid;
    process.kernelThread = (flags & kKernelThreadFlag) != 0;
    struct stat st;
    if (stat(base.c_str(), &st) == 0)
        process.uid = st.st_uid;
    if (!process.kernelThread)
        process.cmdline = readCommandLine(pid);
    return true;
}

std::map<int, Process> readProcesses()
{
    std::map<int, Process> result;
    DIR *proc = opendir("/proc");
    if (!proc)
        return result;
    while (struct dirent *entry = readdir(proc)) {
        if (!isNumber(entry->d_name))
            continue;
        int pid = std::atoi(entry->d_name);
        if (pid <= 0)
            continue;
        Process process;
        if (readProcess(pid, process))
            result.emplace(pid, std::move(process));
    }
    closedir(proc);
    return result;
}

}
