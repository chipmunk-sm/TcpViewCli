#pragma once

#include "collect/types.h"

#include <memory>
#include <string>

namespace tcpview {

std::string encodeSnapshot(const Snapshot &snapshot);

class SnapshotDecoder {
public:
    void feed(const char *data, size_t size);
    bool take(Snapshot &snapshot);
    void reset();

private:
    void parseLine(const std::string &line);

    std::string m_pending;
    Snapshot m_building;
    Process *m_currentProcess = nullptr;
    std::unique_ptr<Snapshot> m_ready;
};

}
