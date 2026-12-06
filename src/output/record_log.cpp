#include "output/record_log.h"

#include "core/paths.h"
#include "core/text.h"
#include "output/export.h"

#include <sys/stat.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace tcpview {

namespace {

bool isDirectory(const std::string &path)
{
    struct stat st;
    return !path.empty() && stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool exists(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

std::string xdgDownloadDirectory(const std::string &home)
{
    const char *configHome = std::getenv("XDG_CONFIG_HOME");
    std::string config = configHome && *configHome ? configHome : home + "/.config";
    std::string content;
    if (!readFile(config + "/user-dirs.dirs", content))
        return std::string();
    for (const auto &raw : splitLines(content)) {
        std::string line = trim(raw);
        if (!startsWith(line, "XDG_DOWNLOAD_DIR="))
            continue;
        std::string value = line.substr(17);
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
            value = value.substr(1, value.size() - 2);
        if (startsWith(value, "$HOME"))
            value = home + value.substr(5);
        if (value.empty() || value.front() != '/' || value == home || value == home + "/")
            return std::string();
        return value;
    }
    return std::string();
}

}

std::string recordDirectory()
{
    std::string home = homeDirectory();
    for (const auto &candidate : {xdgDownloadDirectory(home), home + "/Downloads", home + "/Download"}) {
        if (isDirectory(candidate))
            return candidate + "/TcpView";
    }
    return home + "/TcpView";
}

bool RecordLog::open(const DataView &view, std::string &error)
{
    close();
    std::string directory = recordDirectory();
    if (!makeDirectories(directory)) {
        error = "cannot create " + directory + ": " + std::strerror(errno);
        return false;
    }
    std::string base = directory + "/" + view.id() + "-" + formatTime(std::time(nullptr), "%Y%m%d-%H%M%S");
    std::string path = base + ".csv";
    for (int n = 1; exists(path) && n < 100; ++n)
        path = base + "-" + std::to_string(n) + ".csv";
    m_out.open(path, std::ios::out | std::ios::trunc);
    if (!m_out) {
        error = "cannot write " + path + ": " + std::strerror(errno);
        m_out = std::ofstream();
        return false;
    }
    m_path = path;
    m_out << "Event Time,Event";
    for (const auto &column : view.columns())
        m_out << "," << csvField(column.title);
    m_out << "\n";
    m_out.flush();
    if (!m_out) {
        error = "cannot write " + path;
        close();
        return false;
    }
    return true;
}

bool RecordLog::write(const DataView &view, const std::vector<ConnectionEvent> &events)
{
    if (!m_out.is_open())
        return false;
    if (events.empty())
        return true;
    size_t count = view.columns().size();
    for (const auto &event : events) {
        m_out << formatTime(event.time, "%Y-%m-%d %H:%M:%S") << "," << event.kind;
        for (size_t col = 0; col < count; ++col) {
            m_out << ",";
            if (col < event.row.cells.size())
                m_out << csvField(event.row.cells[col].text);
        }
        m_out << "\n";
    }
    m_out.flush();
    return static_cast<bool>(m_out);
}

void RecordLog::close()
{
    if (m_out.is_open())
        m_out.close();
    m_out.clear();
}

}
