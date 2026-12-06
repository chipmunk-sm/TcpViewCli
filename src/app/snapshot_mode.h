#pragma once

#include "app/config.h"
#include "output/export.h"

#include <string>

namespace tcpview {

struct SnapshotRequest {
    std::string view = "connections";
    std::string filter;
    int pid = 0;
    ExportFormat format = ExportFormat::Text;
};

int runSnapshot(const Config &config, const SnapshotRequest &request);

}
