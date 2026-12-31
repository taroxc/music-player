// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "ui/scroll_view.h"
#include "ui/view.h"

#include <functional>
#include <string>
#include <vector>

// The window's left column, in the settings sidebar's shape: the library's
// places.
class SidebarView : public cutefish::ui::View
{
public:
    struct Entry
    {
        std::string id;
        std::string title;
        // The mp-* glyph's name without the prefix, as in icons/.
        std::string icon;
    };

    SidebarView();

    void setEntries(std::vector<Entry> entries);
    const std::vector<Entry>& entries() const { return m_entries; }
    void setCurrent(const std::string& id);
    const std::string& current() const { return m_current; }

    // Room kept clear at the top, under a floating window header.
    void setTopInset(double inset) { m_topInset = inset; }

    // Up/down/enter for the header's search field while it has focus.
    bool navigateKey(const cutefish::ui::KeyEvent& event);

    std::function<void(const std::string& id)> onActivated;
    // A right press on a folder entry, for its menu.
    std::function<void(const std::string& id, cutefish::ui::PointF windowPosition)> onEntryMenu;

    cutefish::ui::SizeF sizeHint() const override { return {140, 0}; }

protected:
    void layout() override;
    void paint(cutefish::ui::Painter& painter) override;

private:
    class List;

    void activate(int index);
    void updateSelection();

    std::vector<Entry> m_entries;
    std::string m_current;
    double m_topInset = 0;
    cutefish::ui::ScrollView* m_scroll;
    List* m_list;
};
