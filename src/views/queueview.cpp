// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "queueview.h"

#include "application.h"
#include "base/i18n.h"
#include "library.h"
#include "playlist.h"
#include "ui/button.h"
#include "ui/cell_layout.h"
#include "ui/color_provider.h"
#include "ui/icon.h"
#include "ui/image_view.h"
#include "ui/label.h"
#include "ui/theme.h"
#include "widgets.h"

#include <algorithm>
#include <cmath>

using namespace cutefish;
using namespace cutefish::ui;
using namespace views;
using cutefish::i18n::tr;

namespace {

constexpr double kCoverSize = 32;
constexpr double kCoverRadius = 6;
constexpr double kCoverGap = 8;
constexpr double kEdgePadding = 10;
constexpr double kListInset = 6;
constexpr double kListMarginLeft = 6;
constexpr double kListMarginRight = 12;
constexpr double kTimeWidth = 52;
// The two text lines sit optically around the row's centre: the title
// rides kLineNudge high, the detail low (its centring extent a pixel
// shorter than its box).
constexpr double kTitleHeight = 18;
constexpr double kDetailExtent = 14;
constexpr double kDetailHeight = 15;
constexpr double kLineNudge = 8;
constexpr double kEmptyMinHeight = 40;
// The footer strip under the rows holding the clear button.
constexpr double kFooterHeight = 44;

// A row's cover: the track's art, or the music note when there is none.
class QueueCover : public View
{
public:
    QueueCover()
        : m_image(addChild<ImageView>())
        , m_icon(addChild<Icon>(glyph("music-note")))
    {
        m_image->setFillMode(ImageView::FillMode::PreserveAspectCrop);
        m_image->setCornerRadius(kCoverRadius);
        m_image->setSourceSize({kCoverSize * 2, kCoverSize * 2});
        m_image->setSmooth(true);
        m_icon->setColor(ColorId::DisabledText);
        m_icon->setSize(18);
    }

    void setCover(const std::string& path)
    {
        if (m_cover == path)
            return;
        m_cover = path;
        m_image->setSource(path);
        m_icon->setVisible(path.empty());
    }

    SizeF sizeHint() const override { return {kCoverSize, kCoverSize}; }

protected:
    void layout() override
    {
        m_image->setGeometry(localRect());
        m_icon->setGeometry(localRect());
    }

    void paint(Painter& painter) override
    {
        painter.fillRoundedRect(localRect(), kCoverRadius, Theme::current().alternateBackground);
    }

private:
    ImageView* m_image;
    Icon* m_icon;
    std::string m_cover;
};

} // namespace

// One queued song: cover, title over artist and album, the length at the
// right. A click plays from its place.
class QueueView::QueueRow : public View
{
public:
    explicit QueueRow(QueueView* owner)
        : m_owner(owner)
        , m_cover(addChild<QueueCover>())
        , m_title(addChild<Label>())
        , m_detail(addChild<Label>())
        , m_time(addChild<Label>())
    {
        m_title->setElide(Label::Elide::Middle);
        m_title->setVerticallyCentered(true);
        m_detail->setElide(Label::Elide::Right);
        m_detail->setColor(ColorId::DisabledText);
        m_detail->setFontSize(points(8));
        m_detail->setVerticallyCentered(true);
        m_time->setColor(ColorId::DisabledText);
        m_time->setFontSize(points(8));
        m_time->setTextAlignment(Label::TextAlignment::Right);
        m_time->setVerticallyCentered(true);
        setTabular(m_time);
    }

    void bind(int index)
    {
        m_index = index;
        const Item* item = m_owner->itemAt(index);
        if (!item) {
            setVisible(false);
            return;
        }
        setVisible(true);
        m_cover->setCover(item->cover);
        m_title->setText(item->title);
        m_detail->setText(item->detail);
        m_time->setText(item->duration > 0 ? ::Application::formatTime(item->duration) : std::string());
        requestLayout();
        requestPaint();
    }

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const double width = geometry().width;
        const double height = geometry().height;
        const double coverY = rounding::centeredStart(height, kCoverSize);
        m_cover->setGeometry({kEdgePadding, coverY, kCoverSize, kCoverSize});
        const double textX = kEdgePadding + kCoverSize + kCoverGap;
        const double textWidth = std::max(0.0, width - textX - kTimeWidth - kEdgePadding);
        m_title->setGeometry({textX, rounding::centeredStart(height, kTitleHeight) - kLineNudge, textWidth,
                              kTitleHeight});
        m_detail->setGeometry({textX, rounding::centeredStart(height, kDetailExtent) + kLineNudge, textWidth,
                               kDetailHeight});
        m_time->setGeometry({width - kTimeWidth - kEdgePadding, 0, kTimeWidth, height});

        const Item* item = m_owner->itemAt(m_index);
        const bool current = item && m_index == m_owner->currentRow();
        const Theme& theme = Theme::current();
        if (current) {
            m_title->setWeight(600);
            m_title->setColor(theme.highlightedText);
            for (Label* label : {m_detail, m_time})
                label->setColor(theme.highlightedText.withAlpha(0.7));
        } else {
            m_title->setWeight(500);
            m_title->setColor(ColorId::Text);
            for (Label* label : {m_detail, m_time})
                label->setColor(ColorId::DisabledText);
        }
    }

    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        const RectF rect = localRect();
        if (m_index % 2)
            painter.fillRoundedRect(rect, 6, theme.text.withAlpha(0.02));
        const Item* item = m_owner->itemAt(m_index);
        const bool current = item && m_index == m_owner->currentRow();
        if (current)
            painter.fillRoundedRect(rect, 6, theme.highlight);
        else if (m_pressed)
            painter.fillRoundedRect(rect, 6, color(ColorId::ItemPressed));
        else if (m_hovered)
            painter.fillRoundedRect(rect, 6, theme.text.withAlpha(0.05));
    }

    void pointerEnter() override
    {
        m_hovered = true;
        requestPaint();
    }

    void pointerLeave() override
    {
        m_hovered = false;
        requestPaint();
    }

    void pointerPress(const PointerEvent& event) override
    {
        if (event.button == MouseButton::Right) {
            const Item* item = m_owner->itemAt(m_index);
            if (item && m_owner->onTrackMenu)
                m_owner->onTrackMenu(item->url, mapToWindow(event.position));
            return;
        }
        if (event.button != MouseButton::Left)
            return;
        m_pressed = true;
        requestPaint();
    }

    void pointerRelease(const PointerEvent& event) override
    {
        if (!m_pressed)
            return;
        m_pressed = false;
        requestPaint();
        if (event.button != MouseButton::Left || !localRect().contains(event.position))
            return;
        if (m_owner->onPlayIndex)
            m_owner->onPlayIndex(m_index);
    }

    void enabledChanged() override
    {
        m_pressed = false;
        m_hovered = false;
        requestPaint();
    }

private:
    QueueView* m_owner;
    int m_index = -1;
    bool m_pressed = false;
    bool m_hovered = false;
    QueueCover* m_cover;
    Label* m_title;
    Label* m_detail;
    Label* m_time;
};

QueueView::QueueView(Playlist& playlist, Library& library)
    : m_playlist(playlist)
    , m_library(library)
{
    m_list = addChild<ListView>();
    m_list->setRowHeight(kRowHeight);
    // Side margins only: the insets match the library list's, so covers and
    // text sit in the same place relative to the edge.
    m_list->setMargins({kListMarginLeft, 0, kListMarginRight, 0});
    m_list->createItem = [this] { return std::make_unique<QueueRow>(this); };
    m_list->bindItem = [this](View* item, size_t row) {
        static_cast<QueueRow*>(item)->bind(int(row));
    };

    m_empty = addChild<Label>(tr("Queue is empty"));
    m_empty->setColor(ColorId::DisabledText);
    m_empty->setTextAlignment(Label::TextAlignment::Center);
    m_clear = addChild<Button>(tr("Clear Queue"));
    m_clear->onClicked = [this] {
        // The popup closes before the clear: DropDownPopup::updateSize()
        // resizes without re-placing, so an open popup would jump off its
        // anchor (cutefish-toolkit issue pending).
        if (onCleared)
            onCleared();
        m_playlist.clear();
    };
    refresh();
}

const QueueView::Item* QueueView::itemAt(int index) const
{
    return index >= 0 && index < int(m_items.size()) ? &m_items[size_t(index)] : nullptr;
}

int QueueView::currentRow() const
{
    return m_playlist.currentIndex();
}

void QueueView::refresh()
{
    m_items.clear();
    for (int i = 0; i < m_playlist.count(); ++i) {
        const std::string& url = m_playlist.url(i);
        Item item;
        item.url = url;
        if (const TrackInfo* track = m_library.track(url)) {
            item.title = track->title;
            item.cover = track->cover;
            item.duration = track->duration;
            if (!track->artist.empty() && !track->album.empty())
                item.detail = track->artist + " — " + track->album;
            else
                item.detail = !track->artist.empty() ? track->artist : track->album;
        } else {
            item.title = Playlist::titleFor(url);
        }
        if (m_playlist.duration(i) > 0)
            item.duration = m_playlist.duration(i);
        m_items.push_back(std::move(item));
    }
    const bool empty = m_items.empty();
    m_list->setRowCount(m_items.size());
    m_list->setVisible(!empty);
    m_empty->setVisible(empty);
    m_clear->setVisible(!empty);
    reload();
}

void QueueView::reload()
{
    m_list->reload();
}

void QueueView::retranslate()
{
    m_empty->setText(tr("Queue is empty"));
    m_clear->setText(tr("Clear Queue"));
}

void QueueView::rowChanged(int index)
{
    if (index >= 0 && index < int(m_items.size())) {
        const double duration = m_playlist.duration(index);
        if (duration > 0)
            m_items[size_t(index)].duration = duration;
    }
    reload();
}

void QueueView::showCurrent()
{
    if (m_playlist.currentIndex() >= 0)
        m_list->scrollToRow(size_t(m_playlist.currentIndex()));
}

void QueueView::setMaxHeight(double height)
{
    m_maxHeight = height;
}

double QueueView::heightForWidth(double) const
{
    double height = m_items.empty() ? 2 * kListInset + kEmptyMinHeight
                                    : 2 * kListInset + kFooterHeight
                                              + std::min<size_t>(m_items.size(), size_t(kVisibleRows))
                                                        * kRowHeight;
    if (m_maxHeight > 0)
        height = std::min(height, m_maxHeight);
    return height;
}

void QueueView::layout()
{
    const double width = geometry().width;
    const double height = geometry().height;
    const double footer = m_clear->isVisible() ? kFooterHeight : 0;
    m_list->setGeometry({0, kListInset, width, std::max(0.0, height - 2 * kListInset - footer)});
    if (footer > 0) {
        const SizeF size = m_clear->sizeHint();
        m_clear->setGeometry({width - size.width - kEdgePadding,
                              height - footer + (footer - size.height) / 2, size.width, size.height});
    }
    m_empty->setGeometry(localRect());
    m_empty->setVerticallyCentered(true);
}
