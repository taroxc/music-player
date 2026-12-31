// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "sidebar.h"

#include "ui/cell_layout.h"
#include "ui/color_provider.h"
#include "ui/icon.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/theme.h"
#include "ui/window.h"
#include "widgets.h"

#include <algorithm>

using namespace cutefish;
using namespace cutefish::ui;
using namespace views;

namespace {

constexpr double kItemHeight = 32;
constexpr double kItemSpacing = 3;
constexpr double kMargin = 12;
// The files app's places list: 9 px of air, then 6 px between parts.
constexpr double kSideInset = 9;
constexpr double kSmallSpacing = 6;

class SidebarItem : public View
{
public:
    explicit SidebarItem(const SidebarView::Entry& entry)
        : m_entry(entry)
        , m_icon(addChild<Icon>(views::glyph(entry.icon), 20))
        , m_title(addChild<Label>(entry.title))
    {
        m_title->setVerticallyCentered(true);
        m_title->setElide(Label::Elide::Right);
    }

    void setEntry(const SidebarView::Entry& entry)
    {
        m_entry = entry;
        m_icon->setIconName(views::glyph(entry.icon));
        m_title->setText(entry.title);
    }

    bool acceptsPointer() const override { return true; }
    bool isCurrent() const { return m_current; }
    void setCurrent(bool current)
    {
        if (m_current == current)
            return;
        m_current = current;
        updateInk();
        requestPaint();
    }

    std::function<void()> onClicked;
    std::function<void(PointF)> onMenu;

protected:
    void layout() override
    {
        updateInk();
        const double iconX = kSideInset + kSmallSpacing;
        m_icon->setGeometry({iconX, (geometry().height - 20) / 2, 20, 20});
        const double left = iconX + 20 + kSmallSpacing;
        m_title->setGeometry({left, 0, std::max(0.0, geometry().width - left - kSideInset - kSmallSpacing),
                              geometry().height});
    }

    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        const RectF plate = {kSideInset, 0, std::max(0.0, geometry().width - 2 * kSideInset), geometry().height};
        if (m_current)
            painter.fillRoundedRect(plate, theme.mediumRadius, theme.text.withAlpha(0.05));
        else if (m_pressed)
            painter.fillRoundedRect(plate, theme.mediumRadius, color(ColorId::ItemPressed));
    }

    void pointerPress(const PointerEvent& event) override
    {
        if (event.button == MouseButton::Right) {
            if (onMenu)
                onMenu(mapToWindow(event.position));
            return;
        }
        if (event.button == MouseButton::Left) {
            m_pressed = true;
            requestPaint();
        }
    }

    void pointerRelease(const PointerEvent& event) override
    {
        if (!m_pressed)
            return;
        m_pressed = false;
        requestPaint();
        if (event.button == MouseButton::Left && localRect().contains(event.position) && onClicked)
            onClicked();
    }

    void enabledChanged() override
    {
        m_pressed = false;
        updateInk();
        requestPaint();
    }

private:
    // The files app's places list: the current row's glyph and title take the
    // accent over a quiet plate; an inactive window goes disabled.
    void updateInk()
    {
        const Theme& theme = Theme::current();
        const Window* window = this->window();
        const bool active = !window || window->isActive();
        m_ink = !active ? theme.disabledText : m_current ? theme.highlight : theme.text;
        m_icon->setColor(ColorRecipe(m_ink));
        m_title->setColor(m_ink);
    }

    SidebarView::Entry m_entry;
    Icon* m_icon;
    Label* m_title;
    Color m_ink;
    bool m_current = false;
    bool m_pressed = false;
};

} // namespace

// The rows, one under another.
class SidebarView::List : public View
{
public:
    void setEntries(const std::vector<SidebarView::Entry>& entries)
    {
        while (!children().empty())
            takeChild(children().front().get());
        m_entries = entries;
        m_items.clear();
        for (size_t i = 0; i < m_entries.size(); ++i) {
            auto* item = addChild<SidebarItem>(m_entries[i]);
            const int index = int(i);
            item->onClicked = [this, index] {
                if (onClicked)
                    onClicked(index);
            };
            item->onMenu = [this, index](PointF position) {
                if (onMenu)
                    onMenu(index, position);
            };
            m_items.push_back(item);
        }
        requestLayout();
    }

    void setCurrentIndex(int index)
    {
        m_current = index;
        for (size_t i = 0; i < m_items.size(); ++i)
            m_items[i]->setCurrent(int(i) == index);
    }

    int currentIndex() const { return m_current; }

    RectF itemRect(int index) const
    {
        return index >= 0 && index < int(m_items.size()) ? m_items[size_t(index)]->geometry() : RectF{};
    }

    SizeF sizeHint() const override { return {0, height()}; }
    double heightForWidth(double) const override { return height(); }

    std::function<void(int)> onClicked;
    std::function<void(int, PointF)> onMenu;

protected:
    void layout() override
    {
        const double width = geometry().width;
        double y = kMargin;
        for (size_t i = 0; i < m_items.size(); ++i) {
            m_items[i]->setGeometry({0, y, width, kItemHeight});
            y += kItemHeight + kItemSpacing;
        }
    }

private:
    double height() const
    {
        return m_items.empty() ? 0 : 2 * kMargin + m_items.size() * (kItemHeight + kItemSpacing) - kItemSpacing;
    }

    std::vector<SidebarView::Entry> m_entries;
    std::vector<SidebarItem*> m_items;
    int m_current = -1;
};

SidebarView::SidebarView()
{
    m_scroll = addChild<ScrollView>();
    m_list = m_scroll->setContent<List>();
    m_list->onClicked = [this](int index) { activate(index); };
    m_list->onMenu = [this](int index, PointF position) {
        if (onEntryMenu && index >= 0 && index < int(m_entries.size()))
            onEntryMenu(m_entries[size_t(index)].id, position);
    };
}

void SidebarView::setEntries(std::vector<Entry> entries)
{
    m_entries = std::move(entries);
    m_list->setEntries(m_entries);
    setCurrent(m_current);
}

void SidebarView::setCurrent(const std::string& id)
{
    m_current = id;
    int index = -1;
    for (size_t i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].id == id)
            index = int(i);
    }
    m_list->setCurrentIndex(index);
    if (index >= 0)
        m_scroll->ensureVisible(m_list->itemRect(index));
}

void SidebarView::activate(int index)
{
    if (index < 0 || index >= int(m_entries.size()))
        return;
    m_current = m_entries[size_t(index)].id;
    m_list->setCurrentIndex(index);
    if (onActivated)
        onActivated(m_current);
}

void SidebarView::layout()
{
    const double width = geometry().width;
    const double height = geometry().height;
    const double top = m_topInset + 8;
    m_scroll->setGeometry({0, top, width, std::max(0.0, height - top)});
}

void SidebarView::paint(Painter& painter)
{
    const Theme& theme = Theme::current();
    // The files app's sidebar ground: the plain window background at 70%,
    // letting the window's blur show through.
    painter.fillRect(localRect(), theme.background.withAlpha(0.7));
    // The header backdrop's hairline, down the edge: 0.5 px, below 2x a
    // device pixel with its alpha scaled to the same weight.
    const double scale = painter.scale();
    const double devicePixels = std::max(1.0, std::round(0.5 * scale));
    const double lineWidth = devicePixels / scale;
    const Color separator = color(ColorId::HeaderSeparator);
    painter.drawRoundedRect({geometry().width - lineWidth, 0, lineWidth, geometry().height}, {0},
                            separator.withAlpha(separator.a / 255.0 * 0.5 * scale / devicePixels));
}

bool SidebarView::navigateKey(const KeyEvent& event)
{
    const int count = int(m_entries.size());
    switch (event.key) {
    case key::Down:
    case key::Up: {
        if (count == 0)
            return false;
        const int current = m_list->currentIndex();
        const int step = event.key == key::Down ? 1 : -1;
        const int next = std::clamp(current < 0 ? (step > 0 ? 0 : count - 1) : current + step, 0, count - 1);
        m_list->setCurrentIndex(next);
        m_scroll->ensureVisible(m_list->itemRect(next));
        m_current = m_entries[size_t(next)].id;
        return true;
    }
    case key::Return:
    case key::KeypadEnter:
        activate(m_list->currentIndex());
        return true;
    default:
        return false;
    }
}
