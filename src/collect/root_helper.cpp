#include "collect/root_helper.h"

#include "collect/scanner.h"
#include "core/paths.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

namespace tcpview {

namespace {

bool writeAll(int fd, const std::string &data)
{
    const char *ptr = data.data();
    size_t left = data.size();
    while (left > 0) {
        ssize_t written = write(fd, ptr, left);
        if (written < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        ptr += written;
        left -= static_cast<size_t>(written);
    }
    return true;
}

std::string describeExit(int status, bool received)
{
    if (WIFEXITED(status)) {
        int code = WEXITSTATUS(status);
        if (code == 127)
            return "sudo was not found";
        if (code == 1 && !received)
            return "sudo refused to run the root helper";
        return "root helper exited with code " + std::to_string(code);
    }
    if (WIFSIGNALED(status))
        return "root helper was killed by signal " + std::to_string(WTERMSIG(status));
    return "root helper stopped";
}

}

bool authenticateSudo(std::string &error)
{
    pid_t pid = fork();
    if (pid < 0) {
        error = std::string("fork failed: ") + std::strerror(errno);
        return false;
    }
    if (pid == 0) {
        execlp("sudo", "sudo", "-v", "-p", "[tcpview-cli] password for %u: ", static_cast<char *>(nullptr));
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            error = std::string("waitpid failed: ") + std::strerror(errno);
            return false;
        }
    }
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
        return true;
    if (WIFEXITED(status) && WEXITSTATUS(status) == 127)
        error = "sudo was not found";
    else
        error = "sudo authentication failed";
    return false;
}

HelperLink::~HelperLink()
{
    stop();
}

bool HelperLink::start(int intervalMs, std::string &error)
{
    if (active())
        return true;

    std::string pattern = runtimeDirectory() + "/tcpview-cli.XXXXXX";
    std::vector<char> templ(pattern.begin(), pattern.end());
    templ.push_back(0);
    if (!mkdtemp(templ.data())) {
        error = std::string("mkdtemp failed: ") + std::strerror(errno);
        return false;
    }
    m_dir = templ.data();
    m_fifo = m_dir + "/helper.fifo";
    if (mkfifo(m_fifo.c_str(), S_IRUSR | S_IWUSR) != 0) {
        error = std::string("mkfifo failed: ") + std::strerror(errno);
        cleanupFiles();
        return false;
    }
    m_fd = open(m_fifo.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_fd < 0) {
        error = std::string("open fifo failed: ") + std::strerror(errno);
        cleanupFiles();
        return false;
    }

    std::string exe = selfExecutable();
    std::string interval = std::to_string(intervalMs);
    pid_t pid = fork();
    if (pid < 0) {
        error = std::string("fork failed: ") + std::strerror(errno);
        stop();
        return false;
    }
    if (pid == 0) {
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > STDERR_FILENO)
                close(devnull);
        }
        execlp("sudo", "sudo", "-n", exe.c_str(), "--root-helper", m_fifo.c_str(), "--interval", interval.c_str(),
               static_cast<char *>(nullptr));
        _exit(127);
    }
    m_pid = pid;
    m_received = false;
    return true;
}

void HelperLink::stop()
{
    if (m_fd >= 0) {
        close(m_fd);
        m_fd = -1;
    }
    if (m_pid > 0) {
        int status = 0;
        bool exited = false;
        for (int i = 0; i < 50 && !exited; ++i) {
            if (waitpid(m_pid, &status, WNOHANG) == m_pid)
                exited = true;
            else
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            if (i == 20)
                kill(m_pid, SIGTERM);
        }
        m_pid = -1;
    }
    cleanupFiles();
}

void HelperLink::cleanupFiles()
{
    if (!m_fifo.empty()) {
        unlink(m_fifo.c_str());
        m_fifo.clear();
    }
    if (!m_dir.empty()) {
        rmdir(m_dir.c_str());
        m_dir.clear();
    }
}

bool HelperLink::readAvailable(SnapshotDecoder &decoder)
{
    if (m_fd < 0)
        return false;
    bool got = false;
    char buffer[65536];
    for (int i = 0; i < 4096; ++i) {
        ssize_t n = read(m_fd, buffer, sizeof(buffer));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        decoder.feed(buffer, static_cast<size_t>(n));
        got = true;
        m_received = true;
    }
    return got;
}

bool HelperLink::checkExit(std::string &error)
{
    if (m_pid <= 0)
        return false;
    int status = 0;
    if (waitpid(m_pid, &status, WNOHANG) != m_pid)
        return false;
    m_pid = -1;
    error = describeExit(status, m_received);
    if (m_fd >= 0) {
        close(m_fd);
        m_fd = -1;
    }
    cleanupFiles();
    return true;
}

int runRootHelper(const std::string &fifoPath, int intervalMs)
{
    if (geteuid() != 0)
        return 2;

    signal(SIGPIPE, SIG_IGN);

    int fd = open(fifoPath.c_str(), O_WRONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return 3;

    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISFIFO(st.st_mode)) {
        close(fd);
        return 4;
    }
    const char *sudoUid = std::getenv("SUDO_UID");
    if (sudoUid && static_cast<uid_t>(std::strtoul(sudoUid, nullptr, 10)) != st.st_uid) {
        close(fd);
        return 5;
    }
    int flags = fcntl(fd, F_GETFL);
    fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);

    if (intervalMs < 100)
        intervalMs = 100;

    while (true) {
        Snapshot snapshot = scanSystem();
        if (!writeAll(fd, encodeSnapshot(snapshot)))
            break;
        struct pollfd pfd = {fd, 0, 0};
        int ready = ::poll(&pfd, 1, intervalMs);
        if (ready > 0 && (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)))
            break;
    }
    close(fd);
    return 0;
}

}
