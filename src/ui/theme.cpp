#include "ui/theme.h"

#include "ui/terminal.h"

#include <set>

namespace tcpview {

namespace {

enum Color { Default = -1, Black, Red, Green, Yellow, Blue, Magenta, Cyan, White, BrightBlack, BrightRed, BrightGreen,
             BrightYellow, BrightBlue, BrightMagenta, BrightCyan, BrightWhite };

const std::set<std::string> kReverseWithoutColors = {
    "header", "header_sort", "selected", "footer_label", "footer_active", "tab_active", "popup_title",
};

const std::set<std::string> kDimWithoutColors = {"context", "removed", "proc_kernel"};

}

std::map<std::string, StyleColor> defaultColors()
{
    return {
        {"header", {Black, Green, false}},
        {"header_sort", {Black, Cyan, true}},
        {"selected", {Black, Cyan, false}},
        {"title", {Cyan, Default, true}},
        {"tab", {Default, Default, false}},
        {"tab_active", {Black, Green, true}},
        {"footer_key", {Default, Default, true}},
        {"footer_label", {Black, Cyan, false}},
        {"footer_active", {Black, Yellow, false}},
        {"status", {Yellow, Default, false}},
        {"error", {BrightRed, Default, true}},
        {"popup", {Default, Default, false}},
        {"popup_title", {Black, Green, true}},
        {"context", {BrightBlack, Default, false}},
        {"empty", {Default, Default, false}},
        {"established", {Green, Default, false}},
        {"syn_sent", {BrightGreen, Default, false}},
        {"syn_recv", {Default, Default, false}},
        {"fin_wait1", {Default, Default, false}},
        {"fin_wait2", {Default, Default, false}},
        {"time_wait", {Magenta, Default, false}},
        {"unconnected", {Blue, Default, false}},
        {"close_wait", {BrightMagenta, Default, false}},
        {"last_ack", {Yellow, Default, false}},
        {"listen", {Cyan, Default, false}},
        {"closing", {BrightRed, Default, false}},
        {"closed", {BrightRed, Default, false}},
        {"removed", {Red, Default, false}},
        {"proc_running", {Green, Default, true}},
        {"proc_zombie", {Red, Default, false}},
        {"proc_disk", {Yellow, Default, false}},
        {"proc_stopped", {Magenta, Default, false}},
        {"proc_kernel", {BrightBlack, Default, false}},
        {"file_socket", {Cyan, Default, false}},
        {"file_pipe", {Yellow, Default, false}},
        {"file_device", {Magenta, Default, false}},
        {"file_anon", {Blue, Default, false}},
        {"file_memfd", {Blue, Default, false}},
        {"file_deleted", {Red, Default, false}},
    };
}

void Theme::build(Terminal &terminal, const std::map<std::string, StyleColor> &colors)
{
    m_styles.clear();
    for (const auto &item : colors) {
        const StyleColor &c = item.second;
        if (terminal.hasColors()) {
            m_styles[item.first] = terminal.addStyle(c.foreground, c.background, c.bold, false, false);
        } else {
            bool reverse = kReverseWithoutColors.count(item.first) > 0;
            bool dim = kDimWithoutColors.count(item.first) > 0;
            m_styles[item.first] = terminal.addStyle(-1, -1, c.bold, reverse, dim);
        }
    }
}

int Theme::style(const std::string &name) const
{
    auto it = m_styles.find(name);
    return it == m_styles.end() ? 0 : it->second;
}

}
