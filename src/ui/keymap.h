#pragma once

#include "ui/terminal.h"

#include <string>
#include <vector>

namespace tcpview {

enum class Command {
    None,
    Help,
    Privileged,
    Filter,
    Inspect,
    Pause,
    PrimaryToggle,
    Copy,
    Save,
    Sort,
    Quit,
    SortPrev,
    SortNext,
    SortInvert,
    Columns,
    Details,
    ClearFilter,
    NextView,
    PrevView,
    ShowConnections,
    ShowProcesses,
    ShowFiles,
    OpenFiles,
    Kill,
    Expand,
    Collapse,
    Refresh,
    Up,
    Down,
    PageUp,
    PageDown,
    Home,
    End,
    Left,
    Right
};

struct Binding {
    Key key;
    wchar_t ch;
    int function;
    Command command;
};

struct CommandInfo {
    Command command;
    const char *description;
};

struct FooterSlot {
    int function;
    Command command;
    const char *label;
};

const std::vector<Binding> &bindings();
const std::vector<CommandInfo> &commandInfos();
const std::vector<FooterSlot> &footerSlots();
Command commandFor(const InputEvent &event);
std::string keyName(const Binding &binding);
std::string keysFor(Command command);

}
