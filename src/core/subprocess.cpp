#include "core/subprocess.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <algorithm>
#include <cstring>

namespace tcpview {

bool runCapture(const std::vector<std::string> &argv, int timeoutMs, std::string &output, std::string &error,
                const std::atomic<bool> *cancel)
{
    output.clear();
    if (argv.empty()) {
        error = "empty command";
        return false;
    }

    int pipes[2];
    if (pipe2(pipes, O_CLOEXEC) != 0) {
        error = std::string("pipe failed: ") + std::strerror(errno);
        return false;
    }

    std::vector<char *> args;
    for (const auto &arg : argv)
        args.push_back(const_cast<char *>(arg.c_str()));
    args.push_back(nullptr);

    pid_t pid = fork();
    if (pid < 0) {
        error = std::string("fork failed: ") + std::strerror(errno);
        close(pipes[0]);
        close(pipes[1]);
        return false;
    }
    if (pid == 0) {
        setpgid(0, 0);
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0)
            dup2(devnull, STDIN_FILENO);
        dup2(pipes[1], STDOUT_FILENO);
        dup2(pipes[1], STDERR_FILENO);
        execvp(args[0], args.data());
        _exit(127);
    }
    close(pipes[1]);
    setpgid(pid, pid);

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    bool timedOut = false;
    bool cancelled = false;
    char buffer[4096];
    while (true) {
        auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        if (left.count() <= 0) {
            timedOut = true;
            break;
        }
        if (cancel && *cancel) {
            cancelled = true;
            break;
        }
        struct pollfd pfd = {pipes[0], POLLIN, 0};
        int ready = ::poll(&pfd, 1, static_cast<int>(std::min<long long>(100, left.count())));
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (ready == 0)
            continue;
        ssize_t got = read(pipes[0], buffer, sizeof(buffer));
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0)
            break;
        output.append(buffer, static_cast<size_t>(got));
        if (output.size() > 4 * 1024 * 1024)
            break;
    }
    close(pipes[0]);

    if (timedOut || cancelled)
        kill(-pid, SIGKILL);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }

    if (cancelled) {
        error = "cancelled";
        return false;
    }
    if (timedOut) {
        error = "timed out";
        return false;
    }
    if (WIFEXITED(status) && WEXITSTATUS(status) == 127 && output.empty()) {
        error = "command '" + argv[0] + "' not found";
        return false;
    }
    return true;
}

}
