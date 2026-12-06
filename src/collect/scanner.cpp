#include "collect/scanner.h"

#include "collect/fd_reader.h"
#include "collect/net_reader.h"
#include "collect/proc_reader.h"

#include <unistd.h>

#include <chrono>

namespace tcpview {

double monotonicSeconds()
{
    using namespace std::chrono;
    return duration_cast<duration<double>>(steady_clock::now().time_since_epoch()).count();
}

void linkSocketOwners(Snapshot &snapshot)
{
    snapshot.socketOwners.clear();
    for (const auto &item : snapshot.processes) {
        for (const auto &file : item.second.files) {
            if (file.kind == FileKind::Socket && file.inode != 0) {
                auto &owners = snapshot.socketOwners[file.inode];
                if (owners.empty() || owners.back() != item.first)
                    owners.push_back(item.first);
            }
        }
    }
}

Snapshot scanSystem(const ScanOptions &options)
{
    Snapshot snapshot;
    snapshot.time = std::time(nullptr);
    snapshot.monotonic = monotonicSeconds();
    snapshot.privileged = geteuid() == 0;
    snapshot.system = readSystemInfo();
    snapshot.sockets = readInetSockets();
    snapshot.unixSockets = readUnixSockets();
    snapshot.processes = readProcesses();
    if (options.openFiles) {
        for (auto &item : snapshot.processes)
            item.second.filesKnown = readOpenFiles(item.first, item.second.files);
    }
    linkSocketOwners(snapshot);
    return snapshot;
}

}
