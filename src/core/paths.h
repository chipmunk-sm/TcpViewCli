#pragma once

#include <string>

namespace tcpview {

std::string homeDirectory();
std::string expandHome(const std::string &path);
bool makeDirectories(const std::string &path);
std::string selfExecutable();
std::string runtimeDirectory();
bool readFile(const std::string &path, std::string &content, size_t limit = 1 << 20);

}
