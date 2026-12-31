// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "ui/list_view.h"
#include "ui/view.h"

#include <functional>
#include <string>
#include <vector>

class Library;
class Playlist;

namespace cutefish::ui {
class Button;
class Label;
}

// The playing queue, dropped down from the player bar's queue button: the
// playlist's rows with their covers; a click plays from that place.
class QueueView : public cutefish::ui::View
{
public:
    QueueView(Playlist& playlist, Library& library);

    // Rebuilds the rows after the queue's membership changed.
    void refresh();
    // Rebinds the visible rows, for per-row changes like the current mark.
    void reload();
    // One row changed: a probed duration may have landed since refresh().
    void rowChanged(int index);
    // Brings the playing row into view as the popup opens.
    void showCurrent();
    // The tallest the popup may grow, from the window's room above the bar;
    // 0 leaves the row cap alone.
    void setMaxHeight(double height);
    void retranslate();

    std::function<void(int index)> onPlayIndex;
    std::function<void(const std::string& url, cutefish::ui::PointF windowPosition)> onTrackMenu;
    // The clear button's press, before the queue empties: the popup closes
    // first so its resize can't detach from the button.
    std::function<void()> onCleared;

    cutefish::ui::SizeF sizeHint() const override { return {kWidth, 0}; }
    double heightForWidth(double width) const override;

protected:
    void layout() override;

private:
    class QueueRow;

    struct Item
    {
        std::string url;
        std::string title;
        std::string detail;
        std::string cover;
        double duration = 0;
    };

    const Item* itemAt(int index) const;
    int currentRow() const;

    static constexpr double kWidth = 360;
    static constexpr double kRowHeight = 48;
    // The popup never grows past this many rows; the list scrolls the rest.
    static constexpr int kVisibleRows = 15;

    Playlist& m_playlist;
    Library& m_library;
    std::vector<Item> m_items;
    cutefish::ui::ListView* m_list;
    cutefish::ui::Label* m_empty;
    // The footer's "Clear Queue", hidden while the queue is empty.
    cutefish::ui::Button* m_clear;
    double m_maxHeight = 0;
};
