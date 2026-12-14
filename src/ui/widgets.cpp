#include "ui/widgets.h"

#include "core/text.h"

#include <algorithm>
#include <thread>

namespace tcpview {

namespace {

struct Frame {
    int y = 0;
    int x = 0;
    int h = 0;
    int w = 0;

    bool contains(int py, int px) const { return py >= y && py < y + h && px >= x && px < x + w; }
};

Frame centered(Terminal &terminal, int h, int w)
{
    Frame frame;
    frame.w = std::max(4, std::min(w, terminal.width()));
    frame.h = std::max(3, std::min(h, terminal.height()));
    frame.y = std::max(0, (terminal.height() - frame.h) / 2);
    frame.x = std::max(0, (terminal.width() - frame.w) / 2);
    return frame;
}

void drawFrame(DialogHost &host, const Frame &frame, const std::string &title, const std::string &hint)
{
    Terminal &t = host.terminal();
    const Theme &theme = host.theme();
    t.box(frame.y, frame.x, frame.h, frame.w, theme.style("popup"));
    if (!title.empty() && frame.w > 6) {
        std::string text = " " + title + " ";
        t.putText(frame.y, frame.x + 2, text, std::min(displayWidth(text), frame.w - 4), theme.style("popup_title"));
    }
    int hintWidth = displayWidth(hint);
    if (!hint.empty() && hintWidth <= frame.w - 4)
        t.putText(frame.y + frame.h - 1, frame.x + frame.w - 2 - hintWidth, hint, hintWidth, theme.style("popup"));
}

bool isClose(const InputEvent &event)
{
    return event.key == Key::Escape || event.isChar(L'q') || event.isFunction(10);
}

}

void LineEditor::set(const std::string &text)
{
    m_text = widen(text);
    m_cursor = m_text.size();
}

std::string LineEditor::text() const
{
    return narrow(m_text);
}

bool LineEditor::handle(const InputEvent &event)
{
    switch (event.key) {
    case Key::Left:
        if (m_cursor > 0)
            --m_cursor;
        return false;
    case Key::Right:
        if (m_cursor < m_text.size())
            ++m_cursor;
        return false;
    case Key::Home:
        m_cursor = 0;
        return false;
    case Key::End:
        m_cursor = m_text.size();
        return false;
    case Key::Backspace:
        if (m_cursor == 0)
            return false;
        m_text.erase(m_cursor - 1, 1);
        --m_cursor;
        return true;
    case Key::Delete:
        if (m_cursor >= m_text.size())
            return false;
        m_text.erase(m_cursor, 1);
        return true;
    case Key::Char:
        break;
    default:
        return false;
    }
    wchar_t c = event.ch;
    if (c == 21) {
        bool changed = !m_text.empty();
        m_text.clear();
        m_cursor = 0;
        return changed;
    }
    if (c == 1) {
        m_cursor = 0;
        return false;
    }
    if (c == 5) {
        m_cursor = m_text.size();
        return false;
    }
    if (c < 32)
        return false;
    m_text.insert(m_cursor, 1, c);
    ++m_cursor;
    return true;
}

void LineEditor::draw(Terminal &terminal, int y, int x, int width, int style) const
{
    if (width <= 1)
        return;
    int cursorColumn = displayWidth(m_text.substr(0, m_cursor));
    int offset = std::max(0, cursorColumn - width + 1);
    terminal.put(y, x, sliceColumns(m_text, offset, width, true), width, style);
    terminal.showCursor(true, y, x + cursorColumn - offset);
}

void showText(DialogHost &host, const std::string &title, const std::string &text,
              const std::vector<TextAction> &actions)
{
    std::vector<std::wstring> lines;
    for (const auto &line : splitLines(text))
        lines.push_back(widen(line));
    int top = 0;
    int left = 0;
    std::string message;
    Terminal &t = host.terminal();
    while (!host.shouldExit()) {
        int maxWidth = displayWidth(title) + 6;
        for (const auto &line : lines)
            maxWidth = std::max(maxWidth, displayWidth(line));
        int actionsWidth = 9;
        for (const auto &action : actions)
            actionsWidth += 3 + displayWidth(action.label);
        actionsWidth += std::max(14, 3 * static_cast<int>(std::to_string(lines.size()).size()) + 7);
        Frame frame = centered(t, static_cast<int>(lines.size()) + 2,
                               std::max({20, actionsWidth, std::min(t.width() - 2, maxWidth + 4)}));
        frame.h = std::max(frame.h, std::min(5, t.height()));
        int innerH = std::max(1, frame.h - 2);
        int innerW = std::max(1, frame.w - 4);
        int maxTop = std::max(0, static_cast<int>(lines.size()) - innerH);
        int maxLeft = std::max(0, maxWidth - innerW);
        top = std::max(0, std::min(top, maxTop));
        left = std::max(0, std::min(left, maxLeft));

        struct HintItem {
            std::string text;
            int action;
        };
        std::vector<HintItem> items;
        for (size_t i = 0; i < actions.size(); ++i)
            items.push_back({std::string(1, static_cast<char>(actions[i].key)) + ":" + actions[i].label,
                             static_cast<int>(i)});
        items.push_back({"q:close", -1});
        std::string hint;
        for (const auto &item : items)
            hint += " " + item.text;
        if (maxTop > 0)
            hint += " " + std::to_string(top + 1) + "-" +
                    std::to_string(std::min<int>(top + innerH, static_cast<int>(lines.size()))) + "/" +
                    std::to_string(lines.size());
        hint += " ";
        int hintWidth = displayWidth(hint);
        bool hintShown = hintWidth <= frame.w - 4;
        int hintX = frame.x + frame.w - 2 - hintWidth;
        int bottom = frame.y + frame.h - 1;

        host.drawBackground();
        drawFrame(host, frame, title, hint);
        if (!message.empty()) {
            int room = (hintShown ? hintX : frame.x + frame.w - 2) - (frame.x + 2) - 1;
            std::string shown = " " + message + " ";
            if (room > 4)
                t.putText(bottom, frame.x + 2, shown, std::min(displayWidth(shown), room),
                          host.theme().style("popup_title"));
        }
        for (int i = 0; i < innerH; ++i) {
            size_t index = static_cast<size_t>(top + i);
            if (index >= lines.size())
                break;
            t.put(frame.y + 1 + i, frame.x + 2, sliceColumns(lines[index], left, innerW, true), innerW,
                  host.theme().style("popup"));
        }
        t.present();

        InputEvent event = t.read(250);
        if (!event.valid()) {
            host.idle();
            continue;
        }
        if (isClose(event) || event.key == Key::Enter)
            return;
        if (event.key == Key::Char) {
            auto found = std::find_if(actions.begin(), actions.end(),
                                      [&](const TextAction &action) { return action.key == event.ch; });
            if (found != actions.end()) {
                if (found->run)
                    message = found->run();
                continue;
            }
        }
        if (event.key == Key::Mouse && event.mouse == MouseAction::Press && hintShown && event.y == bottom) {
            int x = hintX;
            int hit = -2;
            for (const auto &item : items) {
                x += 1;
                int w = displayWidth(item.text);
                if (event.x >= x && event.x < x + w)
                    hit = item.action;
                x += w;
            }
            if (hit == -1)
                return;
            if (hit >= 0) {
                const auto &action = actions[static_cast<size_t>(hit)];
                if (action.run)
                    message = action.run();
                continue;
            }
        }
        switch (event.key) {
        case Key::Up: --top; break;
        case Key::Down: ++top; break;
        case Key::PageUp: top -= innerH; break;
        case Key::PageDown: top += innerH; break;
        case Key::Home: top = 0; break;
        case Key::End: top = maxTop; break;
        case Key::Left: left -= 8; break;
        case Key::Right: left += 8; break;
        case Key::Mouse:
            if (event.mouse == MouseAction::WheelUp)
                top -= 3;
            else if (event.mouse == MouseAction::WheelDown)
                top += 3;
            else if (event.mouse == MouseAction::Press && !frame.contains(event.y, event.x))
                return;
            break;
        case Key::Char:
            if (event.ch == L'k')
                --top;
            else if (event.ch == L'j')
                ++top;
            else if (event.ch == L' ')
                top += innerH;
            else if (event.ch == L'g')
                top = 0;
            else if (event.ch == L'G')
                top = maxTop;
            break;
        default:
            break;
        }
    }
}

int chooseFromList(DialogHost &host, const std::string &title, const std::vector<std::string> &items, int current)
{
    if (items.empty())
        return -1;
    Terminal &t = host.terminal();
    int count = static_cast<int>(items.size());
    int index = std::max(0, std::min(current, count - 1));
    int top = 0;
    while (!host.shouldExit()) {
        int maxWidth = displayWidth(title) + 6;
        for (const auto &item : items)
            maxWidth = std::max(maxWidth, displayWidth(item) + 4);
        Frame frame = centered(t, count + 2, maxWidth + 4);
        int innerH = std::max(1, frame.h - 2);
        if (index < top)
            top = index;
        if (index >= top + innerH)
            top = index - innerH + 1;

        host.drawBackground();
        drawFrame(host, frame, title, std::string());
        for (int i = 0; i < innerH; ++i) {
            int item = top + i;
            if (item >= count)
                break;
            std::string text = std::string(item == current ? " * " : "   ") + items[static_cast<size_t>(item)];
            int style = item == index ? host.theme().style("selected") : host.theme().style("popup");
            t.putText(frame.y + 1 + i, frame.x + 1, text, frame.w - 2, style);
        }
        t.present();

        InputEvent event = t.read(250);
        if (!event.valid()) {
            host.idle();
            continue;
        }
        if (isClose(event))
            return -1;
        if (event.key == Key::Enter || event.isChar(L' '))
            return index;
        if (event.key == Key::Up || event.isChar(L'k'))
            index = std::max(0, index - 1);
        else if (event.key == Key::Down || event.isChar(L'j'))
            index = std::min(count - 1, index + 1);
        else if (event.key == Key::PageUp)
            index = std::max(0, index - innerH);
        else if (event.key == Key::PageDown)
            index = std::min(count - 1, index + innerH);
        else if (event.key == Key::Home)
            index = 0;
        else if (event.key == Key::End)
            index = count - 1;
        else if (event.key == Key::Mouse && event.mouse == MouseAction::Press) {
            int item = top + event.y - frame.y - 1;
            if (frame.contains(event.y, event.x) && event.y > frame.y && event.y < frame.y + frame.h - 1 && item >= 0 &&
                item < count)
                return item;
            return -1;
        } else if (event.key == Key::Mouse && event.mouse == MouseAction::WheelUp) {
            index = std::max(0, index - 3);
        } else if (event.key == Key::Mouse && event.mouse == MouseAction::WheelDown) {
            index = std::min(count - 1, index + 3);
        }
    }
    return -1;
}

bool toggleList(DialogHost &host, const std::string &title, const std::vector<std::string> &items,
                std::vector<bool> &states)
{
    if (items.empty())
        return false;
    Terminal &t = host.terminal();
    std::vector<bool> work = states;
    int count = static_cast<int>(items.size());
    int index = 0;
    int top = 0;
    const std::string hint = " Space:toggle Enter:apply Esc:cancel ";
    while (!host.shouldExit()) {
        int maxWidth = std::max(displayWidth(title) + 6, displayWidth(hint));
        for (const auto &item : items)
            maxWidth = std::max(maxWidth, displayWidth(item) + 6);
        Frame frame = centered(t, count + 2, maxWidth + 4);
        int innerH = std::max(1, frame.h - 2);
        if (index < top)
            top = index;
        if (index >= top + innerH)
            top = index - innerH + 1;

        host.drawBackground();
        drawFrame(host, frame, title, hint);
        for (int i = 0; i < innerH; ++i) {
            int item = top + i;
            if (item >= count)
                break;
            std::string text = std::string(work[static_cast<size_t>(item)] ? " [x] " : " [ ] ") + items[static_cast<size_t>(item)];
            int style = item == index ? host.theme().style("selected") : host.theme().style("popup");
            t.putText(frame.y + 1 + i, frame.x + 1, text, frame.w - 2, style);
        }
        t.present();

        InputEvent event = t.read(250);
        if (!event.valid()) {
            host.idle();
            continue;
        }
        if (event.key == Key::Escape || event.isChar(L'q'))
            return false;
        if (event.key == Key::Enter) {
            states = work;
            return true;
        }
        if (event.isChar(L' ') || event.isChar(L'x'))
            work[static_cast<size_t>(index)] = !work[static_cast<size_t>(index)];
        else if (event.key == Key::Up || event.isChar(L'k'))
            index = std::max(0, index - 1);
        else if (event.key == Key::Down || event.isChar(L'j'))
            index = std::min(count - 1, index + 1);
        else if (event.key == Key::Home)
            index = 0;
        else if (event.key == Key::End)
            index = count - 1;
        else if (event.key == Key::Mouse && event.mouse == MouseAction::Press) {
            int item = top + event.y - frame.y - 1;
            if (frame.contains(event.y, event.x) && event.y > frame.y && event.y < frame.y + frame.h - 1 && item >= 0 &&
                item < count) {
                index = item;
                work[static_cast<size_t>(item)] = !work[static_cast<size_t>(item)];
            }
        }
    }
    return false;
}

bool prompt(DialogHost &host, const std::string &title, const std::string &label, std::string &value)
{
    Terminal &t = host.terminal();
    LineEditor editor;
    editor.set(value);
    bool result = false;
    while (!host.shouldExit()) {
        Frame frame = centered(t, 6, std::max(40, std::min(t.width() - 4, 80)));
        host.drawBackground();
        drawFrame(host, frame, title, " Enter:ok Esc:cancel ");
        t.putText(frame.y + 1, frame.x + 2, label, frame.w - 4, host.theme().style("popup"));
        editor.draw(t, frame.y + 3, frame.x + 2, frame.w - 4, host.theme().style("footer_label"));
        t.present();

        InputEvent event = t.read(250);
        if (!event.valid()) {
            host.idle();
            continue;
        }
        if (event.key == Key::Escape)
            break;
        if (event.key == Key::Enter) {
            value = editor.text();
            result = true;
            break;
        }
        editor.handle(event);
    }
    t.showCursor(false);
    return result;
}

bool confirm(DialogHost &host, const std::string &question)
{
    return chooseFromList(host, question, {"No", "Yes"}, 0) == 1;
}

bool runWithProgress(DialogHost &host, const std::string &title, const std::string &message,
                     const std::function<void(const std::atomic<bool> &cancel)> &task)
{
    Terminal &t = host.terminal();
    std::atomic<bool> cancel(false);
    std::atomic<bool> done(false);
    std::thread worker([&] {
        task(cancel);
        done = true;
    });
    while (!done) {
        if (host.shouldExit())
            cancel = true;
        host.idle();
        Frame frame = centered(t, 4, std::max(30, displayWidth(message) + 6));
        host.drawBackground();
        drawFrame(host, frame, title, " Esc:cancel ");
        t.putText(frame.y + 1, frame.x + 2, message, frame.w - 4, host.theme().style("popup"));
        t.present();
        InputEvent event = t.read(100);
        if (event.key == Key::Escape || event.isChar(L'q'))
            cancel = true;
    }
    worker.join();
    return !cancel;
}

}
