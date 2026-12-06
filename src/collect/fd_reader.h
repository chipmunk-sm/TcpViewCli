#pragma once

#include "collect/types.h"

#include <string>
#include <vector>

namespace tcpview {

bool readOpenFiles(int pid, std::vector<OpenFile> &files);
OpenFile classifyLink(int fd, const std::string &target);
std::string readFdInfo(int pid, int fd);

}
