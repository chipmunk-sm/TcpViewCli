#include "ui/keymap.h"

#include "core/text.h"

namespace tcpview {

const std::vector<Binding> &bindings()
{
    static const std::vector<Binding> table = {
        {Key::Function, 0, 1, Command::Help},
        {Key::Char, L'h', 0, Command::Help},
        {Key::Char, L'?', 0, Command::Help},
        {Key::Function, 0, 2, Command::Privileged},
        {Key::Char, L'P', 0, Command::Privileged},
        {Key::Function, 0, 3, Command::Filter},
        {Key::Char, L'/', 0, Command::Filter},
        {Key::Char, L'f', 0, Command::Filter},
        {Key::Function, 0, 4, Command::Inspect},
        {Key::Char, L'w', 0, Command::Inspect},
        {Key::Function, 0, 5, Command::Pause},
        {Key::Char, L'p', 0, Command::Pause},
        {Key::Char, L' ', 0, Command::Pause},
        {Key::Function, 0, 6, Command::PrimaryToggle},
        {Key::Function, 0, 7, Command::Kill},
        {Key::Char, L'k', 0, Command::Kill},
        {Key::Char, L'y', 0, Command::Copy},
        {Key::Function, 0, 8, Command::Save},
        {Key::Char, L's', 0, Command::Save},
        {Key::Function, 0, 9, Command::Sort},
        {Key::Char, L'o', 0, Command::Sort},
        {Key::Function, 0, 10, Command::Quit},
        {Key::Char, L'q', 0, Command::Quit},
        {Key::Char, L'<', 0, Command::SortPrev},
        {Key::Char, L'>', 0, Command::SortNext},
        {Key::Char, L'i', 0, Command::SortInvert},
        {Key::Char, L'c', 0, Command::Columns},
        {Key::Enter, 0, 0, Command::Details},
        {Key::Escape, 0, 0, Command::ClearFilter},
        {Key::Tab, 0, 0, Command::NextView},
        {Key::BackTab, 0, 0, Command::PrevView},
        {Key::Char, L'1', 0, Command::ShowConnections},
        {Key::Char, L'2', 0, Command::ShowProcesses},
        {Key::Char, L'3', 0, Command::ShowFiles},
        {Key::Char, L'l', 0, Command::OpenFiles},
        {Key::Char, L'+', 0, Command::Expand},
        {Key::Char, L'=', 0, Command::Expand},
        {Key::Char, L'-', 0, Command::Collapse},
        {Key::Char, 12, 0, Command::Refresh},
        {Key::Up, 0, 0, Command::Up},
        {Key::Down, 0, 0, Command::Down},
        {Key::PageUp, 0, 0, Command::PageUp},
        {Key::PageDown, 0, 0, Command::PageDown},
        {Key::Home, 0, 0, Command::Home},
        {Key::End, 0, 0, Command::End},
        {Key::Left, 0, 0, Command::Left},
        {Key::Right, 0, 0, Command::Right},
    };
    return table;
}

const std::vector<CommandInfo> &commandInfos()
{
    static const std::vector<CommandInfo> table = {
        {Command::Help, "Help"},
        {Command::Privileged, "Read processes of all users (runs a helper with sudo), again to stop"},
        {Command::Filter, "Filter rows (regular expression, case insensitive)"},
        {Command::Inspect, "Connections: whois, Processes: open files, Files: show process"},
        {Command::Pause, "Pause / resume reading new data"},
        {Command::PrimaryToggle, "Main switch of the view (Record with a log file, Tree, All processes)"},
        {Command::Copy, "Copy the selected row to the clipboard (OSC 52)"},
        {Command::Save, "Save the rows of the view to a CSV, JSON or text file"},
        {Command::Sort, "Choose sort column"},
        {Command::Quit, "Quit"},
        {Command::SortPrev, "Sort by previous visible column"},
        {Command::SortNext, "Sort by next visible column"},
        {Command::SortInvert, "Invert sort order"},
        {Command::Columns, "Show / hide columns"},
        {Command::Details, "Details of the selected row"},
        {Command::ClearFilter, "Clear filter"},
        {Command::NextView, "Next view"},
        {Command::PrevView, "Previous view"},
        {Command::ShowConnections, "Connections view"},
        {Command::ShowProcesses, "Processes view"},
        {Command::ShowFiles, "Files view"},
        {Command::OpenFiles, "Open files of the process of the selected row"},
        {Command::Kill, "Kill the process of the selected row: choose a signal, then confirm"},
        {Command::Expand, "Expand tree branch"},
        {Command::Collapse, "Collapse tree branch"},
        {Command::Refresh, "Redraw the screen and read data now"},
    };
    return table;
}

const std::vector<FooterSlot> &footerSlots()
{
    static const std::vector<FooterSlot> table = {
        {1, Command::Help, "Help"},     {2, Command::Privileged, "Sudo"},  {3, Command::Filter, "Filter"},
        {4, Command::Inspect, ""},      {5, Command::Pause, "Pause"},      {6, Command::PrimaryToggle, ""},
        {7, Command::Kill, "Kill"},     {8, Command::Save, "Save"},        {9, Command::Sort, "Sort"},
        {10, Command::Quit, "Quit"},
    };
    return table;
}

Command commandFor(const InputEvent &event)
{
    for (const auto &binding : bindings()) {
        if (binding.key != event.key)
            continue;
        if (binding.key == Key::Char && binding.ch != event.ch)
            continue;
        if (binding.key == Key::Function && binding.function != event.function)
            continue;
        return binding.command;
    }
    return Command::None;
}

std::string keyName(const Binding &binding)
{
    switch (binding.key) {
    case Key::Function: return "F" + std::to_string(binding.function);
    case Key::Enter: return "Enter";
    case Key::Escape: return "Esc";
    case Key::Tab: return "Tab";
    case Key::BackTab: return "S-Tab";
    case Key::Up: return "Up";
    case Key::Down: return "Down";
    case Key::PageUp: return "PgUp";
    case Key::PageDown: return "PgDn";
    case Key::Home: return "Home";
    case Key::End: return "End";
    case Key::Left: return "Left";
    case Key::Right: return "Right";
    case Key::Char:
        if (binding.ch == L' ')
            return "Space";
        if (binding.ch < 32)
            return "^" + std::string(1, static_cast<char>('@' + binding.ch));
        return narrow(std::wstring(1, binding.ch));
    default: return "?";
    }
}

std::string keysFor(Command command)
{
    std::string keys;
    for (const auto &binding : bindings()) {
        if (binding.command != command)
            continue;
        if (!keys.empty())
            keys += " ";
        keys += keyName(binding);
    }
    return keys;
}

}
