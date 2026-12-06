#pragma once

#include "collect/types.h"

namespace tcpview {

struct ScanOptions {
    bool openFiles = true;
};

Snapshot scanSystem(const ScanOptions &options = ScanOptions());
void linkSocketOwners(Snapshot &snapshot);
double monotonicSeconds();

}
