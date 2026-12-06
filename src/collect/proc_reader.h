#pragma once

#include "collect/types.h"

#include <map>
#include <string>

namespace tcpview {

SystemInfo readSystemInfo();
std::map<int, Process> readProcesses();
bool readProcess(int pid, Process &process);
bool parseStatLine(const std::string &line, Process &process, uint64_t &flags);
std::string readCommandLine(int pid);

}
