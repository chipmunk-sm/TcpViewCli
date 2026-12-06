#include "ui/terminal.h"

#include "core/text.h"

#include <ncurses.h>
#include <unistd.h>

#include <algorithm>

namespace tcpview {

Terminal::~Terminal()
{
    close();
}

bool Terminal::open(bool mouse)
{
    if (m_open)
        return true;
    if (!initscr())
        return false;
    cbreak();
    noecho();
    nonl();
    keypad(stdscr, TRUE);
    set_escdelay(25);
    curs_set(0);
    if (mouse) {
        mousemask(BUTTON1_PRESSED | BUTTON4_PRESSED | BUTTON5_PRESSED, nullptr);
        mouseinterval(0);
    }
    m_colors = has_colors();
    if (m_colors) {
        start_color();
        use_default_colors();
    }
    m_styles.clear();
    m_styles.push_back(A_NORMAL);
    m_nextPair = 1;
    m_open = true;
    return true;
}

void Terminal::close()
{
    if (!m_open)
        return;
    m_open = false;
    endwin();
}

int Terminal::width() const
{
    return COLS;
}

int Terminal::height() const
{
    return LINES;
}

int Terminal::normalizeColor(int color, bool &dim) const
{
    if (color < 0)
        return -1;
    if (color >= COLORS && color >= 8) {
        color -= 8;
        if (color == COLOR_BLACK) {
            dim = true;
            return -1;
        }
    }
    if (color >= COLORS)
        return -1;
    return color;
}

int Terminal::addStyle(int foreground, int background, bool bold, bool reverse, bool dim)
{
    attr_t attr = A_NORMAL;
    if (m_colors && m_nextPair < COLOR_PAIRS && (foreground >= 0 || background >= 0)) {
        bool fgDim = false;
        bool bgDim = false;
        short fg = static_cast<short>(normalizeColor(foreground, fgDim));
        short bg = static_cast<short>(normalizeColor(background, bgDim));
        init_pair(static_cast<short>(m_nextPair), fg, bg);
        attr |= COLOR_PAIR(m_nextPair);
        ++m_nextPair;
        if (fgDim)
            attr |= A_DIM;
    }
    if (bold)
        attr |= A_BOLD;
    if (reverse)
        attr |= A_REVERSE;
    if (dim)
        attr |= A_DIM;
    m_styles.push_back(attr);
    return static_cast<int>(m_styles.size()) - 1;
}

void Terminal::clear()
{
    erase();
}

void Terminal::present()
{
    refresh();
}

void Terminal::invalidate()
{
    if (m_open)
        clearok(curscr, TRUE);
}

void Terminal::put(int y, int x, const std::wstring &text, int width, int style)
{
    if (width <= 0 || y < 0 || y >= LINES || x >= COLS || x < 0)
        return;
    width = std::min(width, COLS - x);
    std::wstring fitted = sliceColumns(text, 0, width, true);
    attr_t attr = style >= 0 && style < static_cast<int>(m_styles.size()) ? static_cast<attr_t>(m_styles[static_cast<size_t>(style)]) : A_NORMAL;
    attrset(attr);
    mvaddnwstr(y, x, fitted.c_str(), static_cast<int>(fitted.size()));
    attrset(A_NORMAL);
}

void Terminal::putText(int y, int x, const std::string &text, int width, int style)
{
    put(y, x, widen(text), width, style);
}

void Terminal::fill(int y, int x, int width, int style)
{
    put(y, x, std::wstring(), width, style);
}

void Terminal::box(int y, int x, int h, int w, int style)
{
    if (h < 2 || w < 2)
        return;
    for (int row = 0; row < h; ++row)
        fill(y + row, x, w, style);
    attr_t attr = style >= 0 && style < static_cast<int>(m_styles.size()) ? static_cast<attr_t>(m_styles[static_cast<size_t>(style)]) : A_NORMAL;
    attrset(attr);
    mvaddch(y, x, ACS_ULCORNER);
    mvaddch(y, x + w - 1, ACS_URCORNER);
    mvaddch(y + h - 1, x, ACS_LLCORNER);
    mvaddch(y + h - 1, x + w - 1, ACS_LRCORNER);
    mvhline(y, x + 1, ACS_HLINE, w - 2);
    mvhline(y + h - 1, x + 1, ACS_HLINE, w - 2);
    mvvline(y + 1, x, ACS_VLINE, h - 2);
    mvvline(y + 1, x + w - 1, ACS_VLINE, h - 2);
    attrset(A_NORMAL);
}

void Terminal::showCursor(bool visible, int y, int x)
{
    curs_set(visible ? 1 : 0);
    if (visible)
        move(y, x);
}

InputEvent Terminal::read(int timeoutMs)
{
    InputEvent event;
    timeout(timeoutMs);
    wint_t wch = 0;
    int rc = get_wch(&wch);
    if (rc == ERR)
        return event;
    if (rc == KEY_CODE_YES) {
        switch (wch) {
        case KEY_UP: event.key = Key::Up; break;
        case KEY_DOWN: event.key = Key::Down; break;
        case KEY_LEFT: event.key = Key::Left; break;
        case KEY_RIGHT: event.key = Key::Right; break;
        case KEY_PPAGE: event.key = Key::PageUp; break;
        case KEY_NPAGE: event.key = Key::PageDown; break;
        case KEY_HOME: event.key = Key::Home; break;
        case KEY_END: event.key = Key::End; break;
        case KEY_ENTER: event.key = Key::Enter; break;
        case KEY_BACKSPACE: event.key = Key::Backspace; break;
        case KEY_DC: event.key = Key::Delete; break;
        case KEY_BTAB: event.key = Key::BackTab; break;
        case KEY_RESIZE: event.key = Key::Resize; break;
        case KEY_MOUSE: {
            MEVENT mouse;
            if (getmouse(&mouse) != OK)
                return event;
            event.key = Key::Mouse;
            event.x = mouse.x;
            event.y = mouse.y;
            if (mouse.bstate & BUTTON4_PRESSED)
                event.mouse = MouseAction::WheelUp;
            else if (mouse.bstate & BUTTON5_PRESSED)
                event.mouse = MouseAction::WheelDown;
            else if (mouse.bstate & BUTTON1_PRESSED)
                event.mouse = MouseAction::Press;
            break;
        }
        default:
            if (wch >= KEY_F(1) && wch <= KEY_F(24)) {
                event.key = Key::Function;
                event.function = static_cast<int>(wch - KEY_F0);
            }
            break;
        }
        return event;
    }
    switch (wch) {
    case '\n':
    case '\r': event.key = Key::Enter; break;
    case 27: event.key = Key::Escape; break;
    case '\t': event.key = Key::Tab; break;
    case 127:
    case 8: event.key = Key::Backspace; break;
    default:
        event.key = Key::Char;
        event.ch = static_cast<wchar_t>(wch);
        break;
    }
    return event;
}

void Terminal::suspend()
{
    if (!m_open)
        return;
    def_prog_mode();
    endwin();
}

void Terminal::resume()
{
    if (!m_open)
        return;
    reset_prog_mode();
    clearok(curscr, TRUE);
    refresh();
}

void Terminal::writeRaw(const std::string &data)
{
    ssize_t ignored = ::write(STDOUT_FILENO, data.data(), data.size());
    (void)ignored;
}

}
