#pragma once

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

namespace tcpview {

std::wstring widen(const std::string &text);
std::string narrow(const std::wstring &text);
int displayWidth(const std::wstring &text);
int displayWidth(const std::string &text);
std::wstring sliceColumns(const std::wstring &text, int offset, int width, bool pad);
std::string base64Encode(const std::string &data);
std::string toLower(std::string text);
std::string trim(const std::string &text);
bool startsWith(const std::string &text, const std::string &prefix);
bool endsWith(const std::string &text, const std::string &suffix);
std::vector<std::string> splitLines(const std::string &text);
std::string formatTime(std::time_t value, const char *format);
std::string formatBytes(uint64_t bytes);
std::string formatDuration(uint64_t seconds);
bool utf8Locale();

}
