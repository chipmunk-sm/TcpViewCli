#pragma once

#include <string>
#include <vector>

namespace tcpview {

enum class Key {
    None,
    Char,
    Up,
    Down,
    Left,
    Right,
    PageUp,
    PageDown,
    Home,
    End,
    Enter,
    Escape,
    Backspace,
    Delete,
    Tab,
    BackTab,
    Function,
    Resize,
    Mouse
};

enum class MouseAction { None, Press, WheelUp, WheelDown };

struct InputEvent {
    Key key = Key::None;
    wchar_t ch = 0;
    int function = 0;
    MouseAction mouse = MouseAction::None;
    int x = 0;
    int y = 0;

    bool valid() const { return key != Key::None; }
    bool isChar(wchar_t c) const { return key == Key::Char && ch == c; }
    bool isFunction(int n) const { return key == Key::Function && function == n; }
};

class Terminal {
public:
    Terminal() = default;
    ~Terminal();
    Terminal(const Terminal &) = delete;
    Terminal &operator=(const Terminal &) = delete;

    bool open(bool mouse);
    void close();
    bool isOpen() const { return m_open; }

    int width() const;
    int height() const;
    bool hasColors() const { return m_colors; }

    int addStyle(int foreground, int background, bool bold, bool reverse, bool dim);
    void clear();
    void present();
    void invalidate();
    void put(int y, int x, const std::wstring &text, int width, int style);
    void putText(int y, int x, const std::string &text, int width, int style);
    void fill(int y, int x, int width, int style);
    void box(int y, int x, int h, int w, int style);
    void showCursor(bool visible, int y = 0, int x = 0);
    InputEvent read(int timeoutMs);
    void suspend();
    void resume();
    void writeRaw(const std::string &data);

private:
    int normalizeColor(int color, bool &dim) const;

    bool m_open = false;
    bool m_colors = false;
    int m_nextPair = 1;
    std::vector<unsigned long> m_styles;
};

}
