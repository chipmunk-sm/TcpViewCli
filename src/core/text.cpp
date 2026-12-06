#include "core/text.h"

#include <langinfo.h>

#include <cctype>
#include <climits>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace tcpview {

std::wstring widen(const std::string &text)
{
    std::wstring result;
    result.reserve(text.size());
    std::mbstate_t state;
    std::memset(&state, 0, sizeof(state));
    const char *ptr = text.data();
    size_t left = text.size();
    while (left > 0) {
        unsigned char first = static_cast<unsigned char>(*ptr);
        if (first < 0x80) {
            result.push_back(first < 0x20 || first == 0x7f ? L' ' : static_cast<wchar_t>(first));
            ++ptr;
            --left;
            continue;
        }
        wchar_t wc = 0;
        size_t used = std::mbrtowc(&wc, ptr, left, &state);
        if (used == static_cast<size_t>(-1) || used == static_cast<size_t>(-2)) {
            result.push_back(L'?');
            std::memset(&state, 0, sizeof(state));
            ++ptr;
            --left;
            continue;
        }
        if (used == 0)
            used = 1;
        if (wc < 0x20 || wc == 0x7f)
            wc = L' ';
        else if (wcwidth(wc) < 0)
            wc = L'?';
        result.push_back(wc);
        ptr += used;
        left -= used;
    }
    return result;
}

std::string narrow(const std::wstring &text)
{
    std::string result;
    std::mbstate_t state;
    std::memset(&state, 0, sizeof(state));
    char buffer[MB_LEN_MAX];
    for (wchar_t wc : text) {
        size_t used = std::wcrtomb(buffer, wc, &state);
        if (used == static_cast<size_t>(-1)) {
            result.push_back('?');
            std::memset(&state, 0, sizeof(state));
            continue;
        }
        result.append(buffer, used);
    }
    return result;
}

int displayWidth(const std::wstring &text)
{
    int width = 0;
    for (wchar_t wc : text) {
        int w = wcwidth(wc);
        width += w < 0 ? 1 : w;
    }
    return width;
}

int displayWidth(const std::string &text)
{
    for (unsigned char c : text) {
        if (c >= 0x80)
            return displayWidth(widen(text));
    }
    return static_cast<int>(text.size());
}

std::wstring sliceColumns(const std::wstring &text, int offset, int width, bool pad)
{
    std::wstring result;
    int column = 0;
    int used = 0;
    for (wchar_t wc : text) {
        int w = wcwidth(wc);
        if (w < 0)
            w = 1;
        if (column < offset) {
            column += w;
            if (column > offset) {
                int partial = column - offset;
                for (int i = 0; i < partial && used < width; ++i, ++used)
                    result.push_back(L' ');
            }
            continue;
        }
        if (used + w > width)
            break;
        result.push_back(wc);
        used += w;
        column += w;
    }
    if (pad) {
        while (used < width) {
            result.push_back(L' ');
            ++used;
        }
    }
    return result;
}

std::string base64Encode(const std::string &data)
{
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    size_t i = 0;
    while (i + 2 < data.size()) {
        unsigned int n = (static_cast<unsigned char>(data[i]) << 16) | (static_cast<unsigned char>(data[i + 1]) << 8) |
                         static_cast<unsigned char>(data[i + 2]);
        out.push_back(table[(n >> 18) & 63]);
        out.push_back(table[(n >> 12) & 63]);
        out.push_back(table[(n >> 6) & 63]);
        out.push_back(table[n & 63]);
        i += 3;
    }
    size_t rest = data.size() - i;
    if (rest == 1) {
        unsigned int n = static_cast<unsigned char>(data[i]) << 16;
        out.push_back(table[(n >> 18) & 63]);
        out.push_back(table[(n >> 12) & 63]);
        out += "==";
    } else if (rest == 2) {
        unsigned int n = (static_cast<unsigned char>(data[i]) << 16) | (static_cast<unsigned char>(data[i + 1]) << 8);
        out.push_back(table[(n >> 18) & 63]);
        out.push_back(table[(n >> 12) & 63]);
        out.push_back(table[(n >> 6) & 63]);
        out.push_back('=');
    }
    return out;
}

std::string toLower(std::string text)
{
    for (auto &c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

std::string trim(const std::string &text)
{
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])))
        ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])))
        --end;
    return text.substr(begin, end - begin);
}

bool startsWith(const std::string &text, const std::string &prefix)
{
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string &text, const std::string &suffix)
{
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::vector<std::string> splitLines(const std::string &text)
{
    std::vector<std::string> lines;
    std::string current;
    for (char c : text) {
        if (c == '\n') {
            lines.push_back(current);
            current.clear();
        } else if (c == '\t') {
            current.append(8 - (current.size() % 8), ' ');
        } else if (c != '\r') {
            current.push_back(c);
        }
    }
    if (!current.empty())
        lines.push_back(current);
    return lines;
}

std::string formatTime(std::time_t value, const char *format)
{
    struct tm parts;
    localtime_r(&value, &parts);
    char buffer[64] = {0};
    std::strftime(buffer, sizeof(buffer), format, &parts);
    return buffer;
}

std::string formatBytes(uint64_t bytes)
{
    static const char units[] = "BKMGTP";
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 5) {
        value /= 1024.0;
        ++unit;
    }
    char buffer[32];
    if (unit == 0)
        std::snprintf(buffer, sizeof(buffer), "%lluB", static_cast<unsigned long long>(bytes));
    else if (value < 10.0)
        std::snprintf(buffer, sizeof(buffer), "%.1f%c", value, units[unit]);
    else
        std::snprintf(buffer, sizeof(buffer), "%.0f%c", value, units[unit]);
    return buffer;
}

std::string formatDuration(uint64_t seconds)
{
    uint64_t days = seconds / 86400;
    uint64_t hours = (seconds % 86400) / 3600;
    uint64_t minutes = (seconds % 3600) / 60;
    char buffer[48];
    if (days > 0)
        std::snprintf(buffer, sizeof(buffer), "%llud %02llu:%02llu", static_cast<unsigned long long>(days),
                      static_cast<unsigned long long>(hours), static_cast<unsigned long long>(minutes));
    else
        std::snprintf(buffer, sizeof(buffer), "%02llu:%02llu:%02llu", static_cast<unsigned long long>(hours),
                      static_cast<unsigned long long>(minutes), static_cast<unsigned long long>(seconds % 60));
    return buffer;
}

bool utf8Locale()
{
    const char *codeset = nl_langinfo(CODESET);
    return codeset && (std::strcmp(codeset, "UTF-8") == 0 || std::strcmp(codeset, "utf8") == 0);
}

}
