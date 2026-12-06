#pragma once

#include "collect/snapshot_codec.h"

#include <string>
#include <sys/types.h>

namespace tcpview {

bool authenticateSudo(std::string &error);

class HelperLink {
public:
    HelperLink() = default;
    ~HelperLink();
    HelperLink(const HelperLink &) = delete;
    HelperLink &operator=(const HelperLink &) = delete;

    bool start(int intervalMs, std::string &error);
    void stop();
    bool active() const { return m_pid > 0; }
    int fd() const { return m_fd; }
    bool readAvailable(SnapshotDecoder &decoder);
    bool checkExit(std::string &error);
    bool receivedData() const { return m_received; }

private:
    void cleanupFiles();

    pid_t m_pid = -1;
    int m_fd = -1;
    bool m_received = false;
    std::string m_dir;
    std::string m_fifo;
};

int runRootHelper(const std::string &fifoPath, int intervalMs);

}
