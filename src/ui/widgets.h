#pragma once

#include "ui/terminal.h"
#include "ui/theme.h"

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace tcpview {

class LineEditor {
public:
    void set(const std::string &text);
    std::string text() const;
    bool handle(const InputEvent &event);
    void draw(Terminal &terminal, int y, int x, int width, int style) const;

private:
    std::wstring m_text;
    size_t m_cursor = 0;
};

class DialogHost {
public:
    virtual ~DialogHost() = default;
    virtual Terminal &terminal() = 0;
    virtual const Theme &theme() const = 0;
    virtual void drawBackground() = 0;
    virtual void idle() = 0;
    virtual bool shouldExit() const = 0;
};

struct TextAction {
    wchar_t key = 0;
    std::string label;
    std::function<std::string()> run;
};

void showText(DialogHost &host, const std::string &title, const std::string &text,
              const std::vector<TextAction> &actions = {});
int chooseFromList(DialogHost &host, const std::string &title, const std::vector<std::string> &items, int current);
bool toggleList(DialogHost &host, const std::string &title, const std::vector<std::string> &items,
                std::vector<bool> &states);
bool prompt(DialogHost &host, const std::string &title, const std::string &label, std::string &value);
bool confirm(DialogHost &host, const std::string &question);
bool runWithProgress(DialogHost &host, const std::string &title, const std::string &message,
                     const std::function<void(const std::atomic<bool> &cancel)> &task);

}
