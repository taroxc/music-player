// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "libraryview.h"

#include "application.h"
#include "base/collator.h"
#include "base/i18n.h"
#include "base/strings.h"
#include "ui/cell_layout.h"
#include "ui/color_provider.h"
#include "ui/header_button.h"
#include "ui/header_button_group.h"
#include "ui/header_backdrop.h"
#include "ui/icon.h"
#include "ui/navigation_buttons.h"
#include "ui/image_view.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/scroll_bar.h"
#include "ui/search_field.h"
#include "ui/theme.h"
#include "ui/window.h"
#include "ui/window_controls.h"
#include "ui/window_header.h"
#include "urls.h"
#include "viewmodebuttons.h"

#include <unicode/ucasemap.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <unordered_map>

using namespace cutefish;
using namespace cutefish::ui;
using namespace views;
using cutefish::i18n::tr;
using cutefish::i18n::trn;
namespace base = cutefish::base;
namespace strings = cutefish::base::strings;
namespace fs = std::filesystem;

namespace {

constexpr double kRowHeight = 48;
constexpr double kHeaderHeight = 30;
// The gap between the window header and the column header, as the file
// manager's kSmallSpacing.
constexpr double kChromeGap = 6;
// The rows' and header's inset from the list's edges, and the cells' padding
// inside their columns, as the file manager's ListColumns.
constexpr double kListInsetLeft = 6;
constexpr double kListInsetRight = 12;
constexpr double kCellPadding = 10;
constexpr double kMinTitleWidth = 160;
constexpr double kMinColumnWidth = 64;
constexpr double kNumberWidth = 44;
constexpr double kTimeWidth = 64;
// The group lists' track-count column, right-aligned like the time one.
constexpr double kTracksWidth = 56;
constexpr double kDefaultArtistWidth = 150;
constexpr double kDefaultAlbumWidth = 170;
constexpr double kCoverSize = 32;
constexpr double kCoverGap = 8;
// The header search field's height; its width is whatever the title's span
// leaves once the magnifier and view switch take their share.
constexpr double kSearchHeight = 30;
// The header row's side padding: the title's inset and the right controls'
// margin, so everything lines up with the content below.
constexpr double kHeaderPadding = 14;
// The album grid's cells: a square cover, the title and artist under it, and
// the file manager's column sharing — fixed cells, the leftover width as the
// gap on both sides and between.
constexpr double kGridCover = 120;
constexpr double kGridCellWidth = kGridCover + 20;
constexpr double kGridSpacing = 16;
constexpr double kGridEndMargin = 6;
constexpr double kGridRowHeight = 184;
constexpr double kGridTopPad = 10;
constexpr double kGridLabelGap = 6;
constexpr double kGridLabelPad = 8;
constexpr double kGridTitleHeight = 20;
constexpr double kGridArtistHeight = 18;

// A disc or track position for sorting; unnumbered sorts last.
int orderKey(int number)
{
    return number > 0 ? number : std::numeric_limits<int>::max();
}

std::string folded(const std::string& text)
{
    UErrorCode status = U_ZERO_ERROR;
    std::unique_ptr<UCaseMap, decltype(&ucasemap_close)> map(ucasemap_open("", U_FOLD_CASE_DEFAULT, &status),
                                                             ucasemap_close);
    if (U_FAILURE(status))
        return text;
    std::string result(text.size() + 16, '\0');
    int32_t length = ucasemap_utf8FoldCase(map.get(), result.data(), int32_t(result.size()), text.data(),
                                           int32_t(text.size()), &status);
    if (status == U_BUFFER_OVERFLOW_ERROR) {
        status = U_ZERO_ERROR;
        result.resize(size_t(length));
        length = ucasemap_utf8FoldCase(map.get(), result.data(), int32_t(result.size()), text.data(),
                                       int32_t(text.size()), &status);
    }
    if (U_FAILURE(status))
        return text;
    result.resize(size_t(length));
    return result;
}

std::vector<std::string> queryWords(const std::string& query)
{
    std::vector<std::string> words;
    std::string word;
    for (const char c : folded(std::string(strings::trimmed(query)))) {
        if (c == ' ' || c == '\t' || c == '\n') {
            if (!word.empty())
                words.push_back(std::move(word));
            word.clear();
        } else {
            word += c;
        }
    }
    if (!word.empty())
        words.push_back(std::move(word));
    return words;
}

bool matches(const std::vector<std::string>& words, const std::vector<std::string>& fields)
{
    if (words.empty())
        return true;
    std::string text;
    for (const std::string& field : fields) {
        if (!text.empty())
            text += ' ';
        text += folded(field);
    }
    return std::all_of(words.begin(), words.end(), [&text](const std::string& word) {
        return text.find(word) != std::string::npos;
    });
}

std::string localPath(const std::string& url)
{
    return urls::isLocalFile(url) ? urls::toLocalFile(url) : std::string();
}

} // namespace

class LibraryView::CoverArt : public View
{
public:
    CoverArt(double size = kCoverSize, double radius = 6)
        : m_size(size)
        , m_radius(radius)
        , m_image(addChild<ImageView>())
        , m_icon(addChild<Icon>(glyph("music-note")))
    {
        m_image->setFillMode(ImageView::FillMode::PreserveAspectCrop);
        m_image->setCornerRadius(radius);
        m_image->setSourceSize({size * 2, size * 2});
        m_image->setSmooth(true);
        m_icon->setColor(ColorId::DisabledText);
    }

    void setCover(const std::string& path)
    {
        if (m_cover == path)
            return;
        m_cover = path;
        m_image->setSource(path);
        m_icon->setVisible(path.empty());
        requestPaint();
    }

    SizeF sizeHint() const override { return {m_size, m_size}; }

protected:
    void layout() override
    {
        m_image->setGeometry(localRect());
        m_icon->setGeometry(localRect());
        m_icon->setSize(localRect().width * 0.58);
    }

    void paint(Painter& painter) override
    {
        painter.fillRoundedRect(localRect(), m_radius, Theme::current().alternateBackground);
    }

private:
    double m_size;
    double m_radius;
    ImageView* m_image;
    Icon* m_icon;
    std::string m_cover;
};

// The fixed column header above the list: titles sort on a click, and the
// resizable columns' leading edges drag to resize, as the file manager's do.
class LibraryView::TableHeader : public View
{
public:
    TableHeader()
    {
        setTouchBehavior(TouchBehavior::HorizontalDrag);
        static const char* keys[] = {"number", "title", "artist", "album", "time", "tracks"};
        for (const char* key : keys) {
            Cell cell;
            cell.key = key;
            cell.title = addChild<Label>();
            cell.title->setElide(Label::Elide::Right);
            cell.title->setFontSize(points(8));
            cell.chevron = addChild<Icon>("chevron-down", 10);
            cell.chevron->setVisible(false);
            m_cells.push_back(cell);
        }
    }

    void setColumns(const TableColumns* columns)
    {
        m_columns = columns;
        requestLayout();
    }

    void setSort(const std::string& key, bool descending)
    {
        if (m_sortKey == key && m_sortDescending == descending)
            return;
        m_sortKey = key;
        m_sortDescending = descending;
        requestLayout();
    }

    std::function<void(const std::string& key)> onSort;
    std::function<void(const std::string& key, double width)> onResize;

    bool acceptsPointer() const override { return true; }
    CursorShape cursorShape() const override
    {
        return handleAt(m_hover) || m_dragging ? CursorShape::ResizeHorizontal : CursorShape::Default;
    }

protected:
    struct Cell
    {
        std::string key;
        Label* title;
        Icon* chevron;
    };

    const TableColumn* findColumn(const std::string& key) const
    {
        if (!m_columns)
            return nullptr;
        for (const TableColumn& column : m_columns->columns) {
            if (column.key == key)
                return &column;
        }
        return nullptr;
    }

    const TableColumn* columnAt(double x) const
    {
        if (!m_columns)
            return nullptr;
        for (const TableColumn& column : m_columns->columns) {
            if (x >= column.x && x < column.x + column.width)
                return &column;
        }
        return nullptr;
    }

    // The resizable column whose leading edge is under a point.
    const TableColumn* handleAt(PointF point) const
    {
        if (!m_columns)
            return nullptr;
        for (const TableColumn& column : m_columns->columns) {
            if (column.resizable && std::abs(point.x - column.x) <= 4.5)
                return &column;
        }
        return nullptr;
    }

    double maxWidth(const TableColumn& column) const
    {
        if (!m_columns)
            return column.width;
        const TableColumn* flexible = nullptr;
        for (const TableColumn& other : m_columns->columns) {
            if (other.flexible)
                flexible = &other;
        }
        if (!flexible)
            return column.width;
        // The flexible column keeps at least kMinTitleWidth.
        return std::max(kMinColumnWidth, column.width + flexible->width - kMinTitleWidth);
    }

    void layout() override
    {
        const Theme& theme = Theme::current();
        const double height = geometry().height;
        for (Cell& cell : m_cells) {
            const TableColumn* column = findColumn(cell.key);
            const bool sorted = column && cell.key == m_sortKey;
            cell.title->setVisible(column != nullptr);
            cell.chevron->setVisible(sorted);
            if (!column)
                continue;
            cell.title->setText(column->title);
            cell.title->setWeight(sorted ? 600 : 500);
            const Color color = sorted ? theme.text : theme.disabledText;
            cell.title->setColor(color);
            cell.chevron->setColor(color);
            cell.chevron->setIconName(m_sortDescending ? "chevron-down" : "chevron-up");

            const double room = std::max(0.0, column->width - 2 * kCellPadding);
            const double chevronWidth = sorted ? 16 : 0;
            const SizeF hint = cell.title->sizeHint();
            const double titleWidth = std::min(hint.width, room - chevronWidth);
            const double groupWidth = titleWidth + chevronWidth;
            const double x = column->right
                    ? column->x + column->width - kCellPadding - groupWidth
                    : column->x + kCellPadding;
            cell.title->setGeometry({x, rounding::centeredStart(height, hint.height), titleWidth, hint.height});
            cell.chevron->setGeometry(
                    {x + titleWidth + 4, rounding::centeredStart(height, 10), 10, 10});
        }
    }

    void paint(Painter& painter) override
    {
        const double height = geometry().height;
        const Window* window = this->window();
        const double hairline = 1 / (window ? window->scale() : 1.0);
        painter.fillRect({0, height - hairline, geometry().width, hairline}, color(ColorId::HeaderSeparator));

        // The resize handles' dividers, one device pixel tall share of the row.
        if (!m_columns)
            return;
        const Color line = Theme::current().text.withAlpha(handleAt(m_hover) || m_dragging ? 0.3 : 0.12);
        const double lineHeight = height * 0.5;
        for (const TableColumn& column : m_columns->columns) {
            if (!column.resizable)
                continue;
            painter.fillRect({column.x - 0.5, rounding::centeredStart(height, lineHeight), 1, lineHeight}, line);
        }
    }

    void hoverMove(const PointerEvent& event) override
    {
        m_hover = event.position;
        requestPaint();
    }

    void pointerLeave() override
    {
        m_hover = {-100, -100};
        requestPaint();
    }

    void pointerMove(const PointerEvent& event) override
    {
        m_hover = event.position;
        if (!m_dragging || !onResize)
            return;
        const TableColumn* column = findColumn(m_dragKey);
        if (!column)
            return;
        const double width = std::clamp(m_dragStartWidth + (m_dragStartX - event.position.x), kMinColumnWidth,
                                        maxWidth(*column));
        onResize(m_dragKey, width);
    }

    void pointerPress(const PointerEvent& event) override
    {
        if (event.button != MouseButton::Left)
            return;
        if (const TableColumn* handle = handleAt(event.position)) {
            if (event.clickCount == 2) {
                if (onResize)
                    onResize(handle->key, handle->defaultWidth);
                return;
            }
            m_dragging = true;
            m_dragKey = handle->key;
            m_dragStartX = event.position.x;
            m_dragStartWidth = handle->width;
            return;
        }
        if (const TableColumn* column = columnAt(event.position.x)) {
            m_pressed = true;
            m_pressKey = column->key;
        }
    }

    void pointerRelease(const PointerEvent& event) override
    {
        if (m_dragging) {
            m_dragging = false;
            if (onResize)
                onResize(m_dragKey, findColumn(m_dragKey) ? findColumn(m_dragKey)->width : m_dragStartWidth);
            return;
        }
        if (!m_pressed)
            return;
        const std::string key = m_pressKey;
        m_pressed = false;
        if (const TableColumn* column = columnAt(event.position.x);
            column && column->key == key && onSort)
            onSort(key);
    }

private:
    std::vector<Cell> m_cells;
    const TableColumns* m_columns = nullptr;
    std::string m_sortKey;
    bool m_sortDescending = false;
    PointF m_hover {-100, -100};
    bool m_pressed = false;
    std::string m_pressKey;
    bool m_dragging = false;
    std::string m_dragKey;
    double m_dragStartX = 0;
    double m_dragStartWidth = 0;
};

// One entry's row in the table: cover and title in the flexible column, the
// rest of the cells aligned to the header's columns.
class LibraryView::EntryRow : public View
{
public:
    explicit EntryRow(LibraryView* owner)
        : m_owner(owner)
        , m_cover(addChild<CoverArt>())
        , m_number(addChild<Label>())
        , m_title(addChild<Label>())
        , m_artist(addChild<Label>())
        , m_album(addChild<Label>())
        , m_time(addChild<Label>())
    {
        for (Label* label : {m_number, m_title, m_artist, m_album, m_time}) {
            label->setElide(Label::Elide::Right);
            label->setFontSize(points(8));
            label->setVerticallyCentered(true);
        }
        m_title->setFontSize(points(9));
        m_number->setTextAlignment(Label::TextAlignment::Right);
        m_time->setTextAlignment(Label::TextAlignment::Right);
        setTabular(m_number);
        setTabular(m_time);
    }

    void bind(int index)
    {
        m_index = index;
        const Entry* entry = m_owner->entryAt(index);
        if (!entry) {
            setVisible(false);
            return;
        }
        setVisible(true);
        const bool track = entry->kind == Entry::Kind::Track;
        m_cover->setCover(entry->cover);
        m_number->setText(track && entry->number > 0
                                  ? (entry->disc > 1 ? std::to_string(entry->disc) + "." + std::to_string(entry->number)
                                                    : std::to_string(entry->number))
                                  : std::string());
        m_title->setText(entry->title);
        m_artist->setText(entry->artist);
        m_album->setText(entry->album);
        const size_t count = entry->kind == Entry::Kind::Playlist ? entry->urls.size() : entry->tracks.size();
        m_time->setText(track && entry->duration > 0
                                ? ::Application::formatTime(entry->duration)
                                : !track && count > 0 ? std::to_string(count) : std::string());
        requestLayout();
        requestPaint();
    }

    bool acceptsPointer() const override { return true; }

protected:
    const TableColumn* column(const char* key) const
    {
        for (const TableColumn& column : m_owner->m_columns.columns) {
            if (column.key == key)
                return &column;
        }
        return nullptr;
    }

    void place(Label* label, const char* key, bool allowed)
    {
        const TableColumn* column = this->column(key);
        const bool show = column && allowed;
        label->setVisible(show);
        if (!show)
            return;
        label->setGeometry({column->x + kCellPadding, 0, std::max(0.0, column->width - 2 * kCellPadding),
                            geometry().height});
    }

    void layout() override
    {
        const double height = geometry().height;
        const Entry* entry = m_owner->entryAt(m_index);
        const bool track = entry && entry->kind == Entry::Kind::Track;
        const bool group = entry && !track;
        const bool current = track && entry->id == m_owner->m_currentUrl;
        m_current = current;

        if (const TableColumn* titleColumn = column("title")) {
            m_cover->setVisible(true);
            m_cover->setGeometry({titleColumn->x + kCellPadding, rounding::centeredStart(height, kCoverSize),
                                  kCoverSize, kCoverSize});
            const double x = titleColumn->x + kCellPadding + kCoverSize + kCoverGap;
            m_title->setGeometry({x, 0, std::max(0.0, titleColumn->x + titleColumn->width - kCellPadding - x), height});
        } else {
            m_cover->setVisible(false);
        }
        place(m_number, "number", track);
        place(m_artist, "artist", true);
        place(m_album, "album", track);
        // Group lists count tracks in a "tracks" column; track lists show
        // the duration in "time". The same label serves both.
        const bool timed = column("time") != nullptr;
        place(m_time, timed ? "time" : "tracks", timed ? track : !track);

        const Theme& theme = Theme::current();
        if (current) {
            m_title->setWeight(600);
            m_title->setColor(theme.highlightedText);
            for (Label* label : {m_number, m_artist, m_album, m_time})
                label->setColor(theme.highlightedText.withAlpha(0.7));
        } else {
            m_title->setWeight(400);
            m_title->setColor(ColorId::Text);
            for (Label* label : {m_number, m_artist, m_album, m_time})
                label->setColor(ColorId::DisabledText);
        }
    }

    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        const RectF rect = localRect();
        if (m_index % 2)
            painter.fillRoundedRect(rect, 6, theme.text.withAlpha(0.02));
        if (m_current)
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
            const Entry* entry = m_owner->entryAt(m_index);
            if (!entry)
                return;
            if (entry->kind == Entry::Kind::Playlist) {
                if (m_owner->onPlaylistMenu)
                    m_owner->onPlaylistMenu(entry->id.substr(9), mapToWindow(event.position));
                return;
            }
            if (entry->kind != Entry::Kind::Track && m_owner->onCollectionMenu) {
                std::vector<std::string> urls;
                urls.reserve(entry->tracks.size());
                for (const TrackInfo* track : entry->tracks)
                    urls.push_back(track->url);
                if (!urls.empty())
                    m_owner->onCollectionMenu(urls, mapToWindow(event.position));
                return;
            }
            // A track the library does not know still has its url as id.
            const std::string url = entry->kind == Entry::Kind::Track && entry->tracks.empty()
                                        ? entry->id
                                        : entry->tracks.empty() ? std::string() : entry->tracks.front()->url;
            if (url.empty())
                return;
            // Inside a playlist's detail the menu can take the track out of
            // it; everywhere else it is the plain track menu.
            if (m_owner->m_detail.starts_with("playlist:") && m_owner->onPlaylistTrackMenu) {
                m_owner->onPlaylistTrackMenu(m_owner->m_detail.substr(9), url, entry->number,
                                             mapToWindow(event.position));
                return;
            }
            if (m_owner->onTrackMenu)
                m_owner->onTrackMenu(url, mapToWindow(event.position));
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
        if (event.button != MouseButton::Left || !localRect().contains(event.position))
            return;
        if (event.clickCount >= 2) {
            m_owner->playEntry(m_index);
        } else {
            m_owner->activateEntry(m_index);
        }
    }

    void enabledChanged() override
    {
        m_pressed = false;
        m_hovered = false;
        requestPaint();
    }

private:
    LibraryView* m_owner;
    int m_index = -1;
    bool m_current = false;
    bool m_pressed = false;
    bool m_hovered = false;
    CoverArt* m_cover;
    Label* m_number;
    Label* m_title;
    Label* m_artist;
    Label* m_album;
    Label* m_time;
};

// One album in the grid: its cover over the title and artist, centred in its
// cell. A press highlights the cell; a double-click plays the album.
class LibraryView::GridCell : public View
{
public:
    explicit GridCell(LibraryView* owner)
        : m_owner(owner)
        , m_cover(addChild<CoverArt>(kGridCover, 8))
        , m_title(addChild<Label>())
        , m_artist(addChild<Label>())
    {
        for (Label* label : {m_title, m_artist}) {
            label->setElide(Label::Elide::Middle);
            label->setTextAlignment(Label::TextAlignment::Center);
            label->setVerticallyCentered(true);
        }
        m_title->setFontSize(points(10));
        m_title->setWeight(500);
        m_artist->setFontSize(points(8));
        m_artist->setColor(ColorId::DisabledText);
    }

    void bind(const Entry& entry, int index)
    {
        m_index = index;
        m_cover->setCover(entry.cover);
        m_title->setText(entry.title);
        // Artists and genres carry no artist line; the track count stands in,
        // as a playlist's does.
        m_artist->setText(entry.artist.empty() && !entry.tracks.empty()
                              ? trn("{n} track", "{n} tracks", entry.tracks.size())
                              : entry.artist);
        requestLayout();
    }

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const double width = geometry().width;
        m_cover->setGeometry({rounding::centeredStart(width, kGridCover), kGridTopPad, kGridCover,
                              kGridCover});
        const double textX = kGridLabelPad;
        const double textWidth = std::max(0.0, width - 2 * kGridLabelPad);
        const double textY = kGridTopPad + kGridCover + kGridLabelGap;
        m_title->setGeometry({textX, textY, textWidth, kGridTitleHeight});
        m_artist->setGeometry({textX, textY + kGridTitleHeight, textWidth, kGridArtistHeight});
    }

    void paint(Painter& painter) override
    {
        if (!m_pressed && !m_hovered)
            return;
        const Theme& theme = Theme::current();
        painter.fillRoundedRect(localRect(), theme.mediumRadius,
                                m_pressed ? color(ColorId::ItemPressed) : theme.text.withAlpha(0.05));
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
            const Entry* entry = m_owner->entryAt(m_index);
            if (!entry)
                return;
            if (entry->kind == Entry::Kind::Playlist) {
                if (m_owner->onPlaylistMenu)
                    m_owner->onPlaylistMenu(entry->id.substr(9), mapToWindow(event.position));
                return;
            }
            if (entry->kind != Entry::Kind::Track && m_owner->onCollectionMenu) {
                std::vector<std::string> urls;
                urls.reserve(entry->tracks.size());
                for (const TrackInfo* track : entry->tracks)
                    urls.push_back(track->url);
                if (!urls.empty())
                    m_owner->onCollectionMenu(urls, mapToWindow(event.position));
                return;
            }
            // A track the library does not know still has its url as id.
            const std::string url = entry->kind == Entry::Kind::Track && entry->tracks.empty()
                                        ? entry->id
                                        : entry->tracks.empty() ? std::string() : entry->tracks.front()->url;
            if (!url.empty() && m_owner->onTrackMenu)
                m_owner->onTrackMenu(url, mapToWindow(event.position));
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
        if (event.button != MouseButton::Left || !localRect().contains(event.position))
            return;
        if (event.clickCount >= 2)
            m_owner->playEntry(m_index);
        else
            m_owner->activateEntry(m_index);
    }

    void enabledChanged() override
    {
        m_pressed = false;
        m_hovered = false;
        requestPaint();
    }

private:
    LibraryView* m_owner;
    int m_index = -1;
    bool m_pressed = false;
    bool m_hovered = false;
    CoverArt* m_cover;
    Label* m_title;
    Label* m_artist;
};

// One row of the album grid: a cell per column, recycled by the ListView like
// the table's rows.
class LibraryView::GridRow : public View
{
public:
    explicit GridRow(LibraryView* owner)
        : m_owner(owner)
    {
    }

    void bind(int row)
    {
        m_row = row;
        const int columns = std::max(1, m_owner->m_gridColumns);
        while (int(m_cells.size()) < columns)
            m_cells.push_back(addChild<GridCell>(m_owner));
        for (int column = 0; column < int(m_cells.size()); ++column) {
            GridCell* cell = m_cells[size_t(column)];
            const int index = row * columns + column;
            const Entry* entry = m_owner->entryAt(index);
            cell->setVisible(column < columns && entry);
            if (entry)
                cell->bind(*entry, index);
        }
        requestLayout();
    }

protected:
    void layout() override
    {
        const int columns = std::max(1, m_owner->m_gridColumns);
        for (int column = 0; column < int(m_cells.size()); ++column) {
            GridCell* cell = m_cells[size_t(column)];
            if (column >= columns) {
                cell->setVisible(false);
                continue;
            }
            const double x = m_owner->m_gridGap + column * (kGridCellWidth + m_owner->m_gridGap);
            cell->setGeometry({x, 0, kGridCellWidth, geometry().height});
        }
    }

private:
    LibraryView* m_owner;
    int m_row = -1;
    std::vector<GridCell*> m_cells;
};

LibraryHeader::LibraryHeader()
{
    m_back = addChild<NavigationButtons>();
    m_back->forward()->setVisible(false);
    m_back->setVisible(false);
    m_back->back()->onClicked = [this] {
        if (onBack)
            onBack();
    };
    m_title = addChild<Label>();
    m_title->setElide(Label::Elide::Right);
    m_title->setFontSize(points(11));
    m_title->setVerticallyCentered(true);
    m_search = addChild<SearchField>(tr("Search"));
    // The calendar header's control tint, resolved with the theme so a
    // light/dark switch repaints it.
    m_search->setFill(ColorRecipe([](const ColorProvider& provider) {
        return provider.theme().darkMode ? Color{255, 255, 255, 15} : Color{0, 0, 0, 10};
    }));
    m_search->setGlyphColor(ColorRecipe(ColorId::DisabledText));
    m_search->onTextChanged = [this] {
        if (onSearchChanged)
            onSearchChanged(m_search->text());
    };
    m_viewMode = addChild<ViewModeButtons>();
    m_viewMode->onModeChanged = [this](bool grid) {
        if (onViewMode)
            onViewMode(grid);
    };
    m_viewMode->setVisible(false);
    // The file manager's magnifier: the field stays hidden until asked for.
    // The playlists place's "+" is its own plate right of the magnifier.
    m_searchButton = addChild<HeaderButtonGroup>();
    HeaderButton* searchButton = m_searchButton->addButton("search");
    searchButton->setName("searchButton");
    searchButton->onClicked = [this] { toggleSearch(); };
    m_playlistButtons = addChild<HeaderButtonGroup>();
    HeaderButton* addButton = m_playlistButtons->addButton(glyph("add"));
    addButton->setName("playlistButton");
    addButton->onClicked = [this] {
        if (onNewPlaylist)
            onNewPlaylist();
    };
    m_playlistButtons->setVisible(false);
    m_search->setVisible(false);
}

void LibraryHeader::setTitle(const std::string& text)
{
    m_title->setText(text);
}

void LibraryHeader::setBackVisible(bool visible)
{
    m_back->setVisible(visible);
    requestLayout();
}

void LibraryHeader::setViewModeVisible(bool visible)
{
    m_viewMode->setVisible(visible);
    requestLayout();
}

void LibraryHeader::setGridMode(bool grid)
{
    m_viewMode->setGridMode(grid);
}

void LibraryHeader::setPlaylistButtonVisible(bool visible)
{
    m_playlistButtons->setVisible(visible);
    requestLayout();
}

void LibraryHeader::toggleSearch()
{
    if (m_search->isVisible())
        closeSearch();
    else
        openSearch();
}

void LibraryHeader::openSearch()
{
    m_search->setVisible(true);
    m_search->setFocus();
    if (m_search->text().empty())
        m_search->selectAll();
    requestLayout();
}

void LibraryHeader::closeSearch()
{
    m_search->setText({});
    m_search->setVisible(false);
    window()->contentView()->setFocus();
    requestLayout();
}

void LibraryHeader::releaseSearch(PointF windowPosition)
{
    if (m_search->hasFocus() && !m_search->localRect().contains(m_search->mapFromWindow(windowPosition)))
        window()->contentView()->setFocus();
}

bool LibraryHeader::keyPress(const KeyEvent& event)
{
    if (!m_search->hasFocus())
        return false;
    if (event.key == key::Escape) {
        if (!m_search->text().empty())
            m_search->setText({});
        else
            closeSearch();
        return true;
    }
    if (onSearchKey)
        return onSearchKey(event);
    return false;
}

void LibraryHeader::layout()
{
    const Theme& theme = Theme::current();
    const double left = m_inset;
    const double width = std::max(0.0, geometry().width - m_inset);

    // The back plate centres on the window buttons' line, as Settings'
    // HeaderBar does, and starts the same gap past the sidebar's edge.
    const SizeF plate = m_back->sizeHint();
    double plateTop = std::max(0.0, (geometry().height - plate.height) / 2);
    if (const WindowHeader* header = static_cast<const WindowHeader*>(parent()))
        plateTop = std::max(0.0, header->buttonsTop() - (plate.height - window_controls::kButton) / 2);
    const double backX = left + plateTop;
    m_back->setGeometry({backX, plateTop, plate.width, plate.height});

    // The file manager's header order: the magnifier on the right edge,
    // the grid/list switch beside it, the playlists "+" beside that, and
    // the field — hidden until the magnifier asks for it — taking the
    // title's span while it shows, as the file manager's path bar becomes
    // its search field.
    double contentRight = left + width - kHeaderPadding;
    const SizeF buttonSize = m_searchButton->sizeHint();
    const double buttonX = contentRight - buttonSize.width;
    const double buttonY = plateTop + plate.height / 2 - buttonSize.height / 2;
    m_searchButton->setGeometry({buttonX, buttonY, buttonSize.width, buttonSize.height});
    contentRight = buttonX - window_controls::kSpacing;
    if (m_viewMode->isVisible()) {
        const SizeF modeSize = m_viewMode->sizeHint();
        const double modeX = contentRight - modeSize.width;
        const double modeY = plateTop + plate.height / 2 - modeSize.height / 2;
        m_viewMode->setGeometry({modeX, modeY, modeSize.width, modeSize.height});
        contentRight = modeX - window_controls::kSpacing;
    }
    if (m_playlistButtons->isVisible()) {
        const SizeF addSize = m_playlistButtons->sizeHint();
        const double addX = contentRight - addSize.width;
        const double addY = plateTop + plate.height / 2 - addSize.height / 2;
        m_playlistButtons->setGeometry({addX, addY, addSize.width, addSize.height});
        contentRight = addX - window_controls::kSpacing;
    }

    const double titleLeft = m_back->isVisible() ? backX + plate.width + theme.smallSpacing
                                               : left + kHeaderPadding;
    const double fieldY = plateTop + plate.height / 2 - kSearchHeight / 2;
    if (m_search->isVisible()) {
        m_title->setVisible(false);
        m_search->setGeometry({titleLeft, fieldY, std::max(0.0, contentRight - titleLeft), kSearchHeight});
    } else {
        m_title->setVisible(true);
        const double titleY = plateTop + plate.height / 2 - 17;
        m_title->setGeometry({titleLeft, titleY, std::max(0.0, contentRight - titleLeft), 34});
    }
}

LibraryView::LibraryView(Library& library, SavedPlaylists& playlists)
    : m_library(library)
    , m_playlists(playlists)
{
    // The lists come first so the column header, added after them, paints
    // above their frosted backdrops.
    m_list = addChild<ListView>();
    m_list->setRowHeight(kRowHeight);
    m_list->createItem = [this] { return std::make_unique<EntryRow>(this); };
    m_list->bindItem = [this](View* item, size_t row) {
        static_cast<EntryRow*>(item)->bind(int(row));
    };
    m_backdropList = m_list->addChild<HeaderBackdrop>(m_list);
    // The column header's own hairline is the separator here.
    m_backdropList->setSeparatorVisible(false);

    // The album grid rides a second ListView: its rows are recycled like the
    // table's, and the two never share an item pool.
    m_grid = addChild<ListView>();
    m_grid->setRowHeight(kGridRowHeight);
    m_grid->setVisible(false);
    m_grid->createItem = [this] { return std::make_unique<GridRow>(this); };
    m_grid->bindItem = [this](View* item, size_t row) {
        static_cast<GridRow*>(item)->bind(int(row));
    };
    m_backdropGrid = m_grid->addChild<HeaderBackdrop>(m_grid);

    m_header = addChild<TableHeader>();
    m_header->setColumns(&m_columns);
    m_header->onSort = [this](const std::string& key) { sortBy(key); };
    m_header->onResize = [this](const std::string& key, double width) { resizeColumn(key, width); };

    m_empty = addChild<Label>();
    m_empty->setColor(ColorId::DisabledText);
    m_empty->setVisible(false);
    rebuild();
}

void LibraryView::setMode(const std::string& id)
{
    if (m_mode == id && m_detail.empty())
        return;
    m_mode = id;
    m_detail.clear();
    m_detailTitle.clear();
    rebuild();
}

void LibraryView::setSearch(const std::string& text)
{
    if (m_search == text)
        return;
    m_search = text;
    rebuild();
}

void LibraryView::setWindowInset(double inset)
{
    if (m_windowInset == inset)
        return;
    m_windowInset = inset;
    requestLayout();
}

void LibraryView::setGridMode(bool grid)
{
    if (m_gridMode == grid)
        return;
    m_gridMode = grid;
    rebuild();
}

void LibraryView::refresh()
{
    rebuild();
}

void LibraryView::setCurrentUrl(const std::string& url)
{
    if (m_currentUrl == url)
        return;
    m_currentUrl = url;
    m_list->reload();
}

void LibraryView::goBack()
{
    if (m_detail.empty())
        return;
    m_detail.clear();
    m_detailTitle.clear();
    rebuild();
}

void LibraryView::showDetail(const std::string& id, const std::string& title)
{
    m_detail = id;
    m_detailTitle = title;
    rebuild();
}

std::string LibraryView::title() const
{
    if (!m_detail.empty())
        return m_detailTitle;
    if (m_mode.starts_with("folder:"))
        return fs::path(m_mode.substr(7)).filename().string();
    if (m_mode == "artists")
        return tr("Artists");
    if (m_mode == "albums")
        return tr("Albums");
    if (m_mode == "genres")
        return tr("Genres");
    if (m_mode == "songs")
        return tr("Songs");
    if (m_mode == "playlists")
        return tr("Playlists");
    return tr("Library");
}

bool LibraryView::trackMatches(const TrackInfo& track) const
{
    const std::vector<std::string> words = queryWords(m_search);
    std::string file = localPath(track.url);
    if (file.empty())
        file = urls::displayString(track.url);
    return matches(words, {track.title, track.artist, track.album, track.genre, fs::path(file).filename().string()});
}

std::vector<const TrackInfo*> LibraryView::filteredTracks() const
{
    std::vector<const TrackInfo*> tracks;
    for (const TrackInfo& track : m_library.tracks()) {
        if (m_mode.starts_with("folder:")) {
            const std::string folder = fs::path(m_mode.substr(7)).lexically_normal().string();
            const std::string path = localPath(track.url);
            if (path.empty() || (!path.starts_with(folder) || (path.size() > folder.size() && path[folder.size()] != '/')))
                continue;
        }
        if (trackMatches(track))
            tracks.push_back(&track);
    }
    return tracks;
}

static LibraryView::Entry trackEntry(const TrackInfo& track)
{
    LibraryView::Entry entry;
    entry.kind = LibraryView::Entry::Kind::Track;
    entry.id = track.url;
    entry.title = track.title;
    entry.artist = track.artist;
    entry.album = track.album;
    entry.cover = track.cover;
    entry.disc = track.discNumber;
    entry.number = track.trackNumber;
    entry.tracks.push_back(&track);
    entry.duration = track.duration;
    return entry;
}

std::vector<LibraryView::Entry> LibraryView::currentEntries() const
{
    const std::vector<const TrackInfo*> tracks = filteredTracks();
    std::vector<Entry> entries;

    if (!m_detail.empty()) {
        const std::string prefix = m_detail.substr(0, m_detail.find(':'));
        const std::string key = m_detail.substr(m_detail.find(':') + 1);
        if (prefix == "playlist") {
            // A saved playlist's own order is the list's: the number is the
            // position in the file, so the default sort keeps it.
            const std::vector<std::string> words = queryWords(m_search);
            int position = 0;
            for (const std::string& url : m_playlists.urls(key)) {
                ++position;
                if (const TrackInfo* track = m_library.track(url)) {
                    if (!trackMatches(*track))
                        continue;
                    Entry entry = trackEntry(*track);
                    entry.disc = 0;
                    entry.number = position;
                    entries.push_back(std::move(entry));
                } else {
                    Entry entry;
                    entry.kind = Entry::Kind::Track;
                    entry.id = url;
                    entry.title = ::Application::displayName(url);
                    entry.number = position;
                    if (!matches(words, {entry.title}))
                        continue;
                    entries.push_back(std::move(entry));
                }
            }
            return entries;
        }
        for (const TrackInfo* track : tracks) {
            bool match = false;
            if (prefix == "artist")
                match = track->artist == key;
            else if (prefix == "genre")
                match = track->genre == key;
            else if (prefix == "album")
                match = track->album == key;
            if (match)
                entries.push_back(trackEntry(*track));
        }
        return entries;
    }

    if (m_mode == "playlists") {
        const std::vector<std::string> words = queryWords(m_search);
        for (const SavedPlaylists::Playlist& playlist : m_playlists.playlists()) {
            if (!matches(words, {playlist.name}))
                continue;
            Entry entry;
            entry.kind = Entry::Kind::Playlist;
            entry.id = "playlist:" + playlist.name;
            entry.title = playlist.name;
            entry.artist = trn("{n} track", "{n} tracks", playlist.urls.size());
            entry.urls = playlist.urls;
            if (!playlist.urls.empty()) {
                if (const TrackInfo* track = m_library.track(playlist.urls.front()))
                    entry.cover = track->cover;
            }
            entries.push_back(std::move(entry));
        }
        return entries;
    }

    if (m_mode == "artists" || m_mode == "albums" || m_mode == "genres") {
        struct Group
        {
            std::string key;
            std::string title;
            std::string cover;
            std::string artist;
            bool variedArtist = false;
            std::vector<const TrackInfo*> tracks;
        };
        std::vector<Group> groups;
        std::unordered_map<std::string, size_t> index;
        for (const TrackInfo* track : tracks) {
            std::string key;
            std::string title;
            std::string artist;
            if (m_mode == "artists") {
                key = "artist:" + track->artist;
                title = track->artist.empty() ? tr("Unknown Artist") : track->artist;
            } else if (m_mode == "albums") {
                // Albums group on the album's name alone, so a release by
                // several artists stays one entry.
                key = "album:" + track->album;
                title = track->album.empty() ? tr("Unknown Album") : track->album;
                artist = track->artist;
            } else {
                key = "genre:" + track->genre;
                title = track->genre.empty() ? tr("Unknown Genre") : track->genre;
            }
            auto found = index.find(key);
            if (found == index.end()) {
                Group group;
                group.key = key;
                group.title = title;
                group.cover = track->cover;
                group.artist = artist;
                group.tracks.push_back(track);
                index.emplace(key, groups.size());
                groups.push_back(std::move(group));
            } else {
                Group& group = groups[found->second];
                if (track->artist != group.artist)
                    group.variedArtist = true;
                group.tracks.push_back(track);
                if (group.cover.empty())
                    group.cover = track->cover;
            }
        }
        base::Collator collator;
        collator.setNumericMode(true);
        collator.setCaseSensitive(false);
        collator.setIgnorePunctuation(true);
        std::sort(groups.begin(), groups.end(), [&collator](const Group& a, const Group& b) {
            return collator.compare(a.title, b.title) < 0;
        });
        for (Group& group : groups) {
            Entry entry;
            entry.kind = m_mode == "artists" ? Entry::Kind::Artist
                           : m_mode == "albums" ? Entry::Kind::Album
                                                : Entry::Kind::Genre;
            entry.id = group.key;
            entry.title = group.title;
            entry.artist = group.variedArtist && m_mode == "albums" ? tr("Various Artists") : group.artist;
            entry.cover = group.cover;
            entry.tracks = std::move(group.tracks);
            entries.push_back(std::move(entry));
        }
        return entries;
    }

    for (const TrackInfo* track : tracks)
        entries.push_back(trackEntry(*track));
    return entries;
}

void LibraryView::sortEntries(std::vector<Entry>& entries) const
{
    if (entries.size() < 2)
        return;
    const auto [column, descending] = currentSort();
    base::Collator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitive(false);
    collator.setIgnorePunctuation(true);
    const auto compare = [&collator, &column](const Entry& a, const Entry& b) -> int {
        if (column == "number") {
            const int disc = orderKey(a.disc) - orderKey(b.disc);
            if (disc != 0)
                return disc < 0 ? -1 : 1;
            const int track = orderKey(a.number) - orderKey(b.number);
            return track < 0 ? -1 : track > 0 ? 1 : 0;
        }
        if (column == "artist")
            return collator.compare(a.artist, b.artist);
        if (column == "album")
            return collator.compare(a.album, b.album);
        if (column == "time") {
            if (a.duration == b.duration)
                return 0;
            return a.duration < b.duration ? -1 : 1;
        }
        if (column == "tracks") {
            const size_t ac = a.kind == Entry::Kind::Playlist ? a.urls.size() : a.tracks.size();
            const size_t bc = b.kind == Entry::Kind::Playlist ? b.urls.size() : b.tracks.size();
            if (ac == bc)
                return 0;
            return ac < bc ? -1 : 1;
        }
        return collator.compare(a.title, b.title);
    };
    std::stable_sort(entries.begin(), entries.end(), [&compare, descending](const Entry& a, const Entry& b) {
        const int order = compare(a, b);
        return descending ? order > 0 : order < 0;
    });
}

void LibraryView::rebuild()
{
    std::vector<Entry> entries = currentEntries();
    sortEntries(entries);
    m_entries = std::move(entries);
    m_trackUrls.clear();
    for (const Entry& entry : m_entries) {
        if (entry.kind == Entry::Kind::Track)
            m_trackUrls.push_back(entry.id);
    }
    const bool grid = gridActive();
    if (grid) {
        resolveGrid();
        const int columns = std::max(1, m_gridColumns);
        m_grid->setRowCount((m_entries.size() + size_t(columns) - 1) / size_t(columns));
        m_grid->reload();
    } else {
        m_list->setRowCount(m_entries.size());
        m_list->reload();
    }
    const auto [sortColumn, sortDescending] = currentSort();
    m_header->setSort(sortColumn, sortDescending);
    m_header->setVisible(!grid);

    updateChrome();
    const bool empty = m_entries.empty();
    m_empty->setVisible(empty);
    m_list->setVisible(!empty && !grid);
    m_grid->setVisible(!empty && grid);
    if (empty) {
        m_empty->setText(m_library.isScanning() ? tr("Scanning…")
                                                : m_library.folders().empty()
                                                      ? tr("Add a music folder in Settings to begin")
                                                      : m_search.empty() ? tr("No songs found")
                                                                         : tr("No matching songs"));
    }
}

void LibraryView::activateEntry(int index)
{
    const Entry* entry = entryAt(index);
    if (!entry)
        return;
    if (entry->kind == Entry::Kind::Track) {
        m_currentUrl = entry->id;
        m_list->reload();
        return;
    }
    m_detail = entry->id;
    m_detailTitle = entry->title;
    rebuild();
}

void LibraryView::playEntry(int index)
{
    const Entry* entry = entryAt(index);
    if (!entry || !onPlayTracks)
        return;
    const bool playable = entry->kind == Entry::Kind::Playlist ? !entry->urls.empty() : !entry->tracks.empty();
    if (!playable)
        return;
    std::vector<std::string> urls;
    int playIndex = 0;
    if (entry->kind == Entry::Kind::Track) {
        urls = m_trackUrls;
        playIndex = int(std::find(urls.begin(), urls.end(), entry->id) - urls.begin());
        if (playIndex >= int(urls.size()))
            playIndex = 0;
    } else if (entry->kind == Entry::Kind::Playlist) {
        urls = entry->urls;
    } else {
        urls.reserve(entry->tracks.size());
        for (const TrackInfo* track : entry->tracks)
            urls.push_back(track->url);
    }
    m_currentUrl = urls.empty() ? std::string() : urls[size_t(std::clamp(playIndex, 0, int(urls.size()) - 1))];
    m_list->reload();
    onPlayTracks(urls, playIndex);
}

void LibraryView::setChrome(LibraryHeader* chrome)
{
    m_chrome = chrome;
    if (!chrome)
        return;
    chrome->onBack = [this] { goBack(); };
    chrome->onViewMode = [this](bool grid) { setGridMode(grid); };
    updateChrome();
}

void LibraryView::updateChrome()
{
    if (!m_chrome)
        return;
    m_chrome->setTitle(title());
    m_chrome->setBackVisible(!m_detail.empty());
    m_chrome->setViewModeVisible(gridEligible());
    m_chrome->setGridMode(m_gridMode);
    m_chrome->setPlaylistButtonVisible(m_mode == "playlists" && m_detail.empty());
}

bool LibraryView::isGroupList() const
{
    return m_detail.empty()
           && (m_mode == "artists" || m_mode == "albums" || m_mode == "genres" || m_mode == "playlists");
}

bool LibraryView::gridEligible() const
{
    return m_detail.empty() && isGroupList();
}

bool LibraryView::gridActive() const
{
    return m_gridMode && gridEligible();
}

void LibraryView::resolveGrid()
{
    // The file manager's GridColumns: fixed cells, as many as fit with the
    // spacing, the leftover width shared as the gap at both ends and between.
    const double width = geometry().width;
    int columns = 1;
    double gap = 0;
    if (width > 0) {
        columns = std::max(1, int(std::floor((width - kGridEndMargin) / (kGridCellWidth + kGridSpacing))));
        gap = std::max(0.0, (width - columns * kGridCellWidth) / (columns + 1));
    }
    if (columns == m_gridColumns && gap == m_gridGap)
        return;
    m_gridColumns = columns;
    m_gridGap = gap;
    const size_t rows = m_entries.empty() ? 0 : (m_entries.size() + size_t(columns) - 1) / size_t(columns);
    m_grid->setRowCount(rows);
    m_grid->reload();
}

std::string LibraryView::sortContext() const
{
    if (!m_detail.empty())
        return m_detail.substr(0, m_detail.find(':'));
    if (m_mode.starts_with("folder:"))
        return "folder";
    return m_mode;
}

std::pair<std::string, bool> LibraryView::currentSort() const
{
    const auto it = m_sorts.find(sortContext());
    if (it != m_sorts.end())
        return it->second;
    const std::string context = sortContext();
    if (context == "album")
        return {"number", false};
    if (context == "playlist")
        return {"number", false};
    if (context == "artist")
        return {"album", false};
    if (context == "genre")
        return {"artist", false};
    return {"title", false};
}

void LibraryView::sortBy(const std::string& key)
{
    const auto [sortColumn, wasDescending] = currentSort();
    const bool descending = sortColumn == key ? !wasDescending : key == "time";
    m_sorts[sortContext()] = {key, descending};
    rebuild();
}

void LibraryView::resizeColumn(const std::string& key, double width)
{
    if (key == "artist")
        m_artistWidth = std::clamp(width, kMinColumnWidth, 2000.0);
    else if (key == "album")
        m_albumWidth = std::clamp(width, kMinColumnWidth, 2000.0);
    else
        return;
    requestLayout();
}

void LibraryView::resolveColumns()
{
    m_columns.columns.clear();
    const double width = geometry().width;
    const double available = std::max(0.0, width - kListInsetLeft - kListInsetRight);
    double x = 0;
    const auto push = [this, &x](const char* key, const char* title, double columnWidth, bool right,
                                 bool resizable, bool flexible, double defaultWidth) {
        TableColumn column;
        column.key = key;
        column.title = tr(title);
        column.x = x;
        column.width = columnWidth;
        column.right = right;
        column.resizable = resizable;
        column.flexible = flexible;
        column.defaultWidth = defaultWidth;
        x += columnWidth;
        m_columns.columns.push_back(std::move(column));
    };

    if (isGroupList()) {
        const bool counted = m_mode == "albums" || m_mode == "playlists";
        const bool showArtist = m_mode == "albums" && available >= kMinTitleWidth + m_artistWidth;
        const double artistWidth = showArtist ? m_artistWidth : 0;
        const double tracksWidth = counted ? kTracksWidth : 0;
        push("title", "Name", std::max(0.0, available - artistWidth - tracksWidth), false, false, true, 0);
        if (showArtist)
            push("artist", "Artist", artistWidth, false, true, false, kDefaultArtistWidth);
        if (counted)
            push("tracks", "Tracks", tracksWidth, true, false, false, 0);
        return;
    }

    // Track numbers show only inside an album or a playlist, where they are
    // the order the songs play in.
    const std::string detailPrefix = m_detail.substr(0, m_detail.find(':'));
    const bool showNumber = !m_detail.empty() && (detailPrefix == "album" || detailPrefix == "playlist");
    const double fixed = (showNumber ? kNumberWidth : 0) + kTimeWidth;
    const bool showArtist = available >= kMinTitleWidth + fixed + m_artistWidth;
    const bool showAlbum = showArtist && available >= kMinTitleWidth + fixed + m_artistWidth + m_albumWidth;
    const double artistWidth = showArtist ? m_artistWidth : 0;
    const double albumWidth = showAlbum ? m_albumWidth : 0;
    const double titleWidth = std::max(0.0, available - fixed - artistWidth - albumWidth);
    if (showNumber)
        push("number", "#", kNumberWidth, true, false, false, 0);
    push("title", "Title", titleWidth, false, false, true, 0);
    if (showArtist)
        push("artist", "Artist", artistWidth, false, true, false, kDefaultArtistWidth);
    if (showAlbum)
        push("album", "Album", albumWidth, false, true, false, kDefaultAlbumWidth);
    push("time", "Time", kTimeWidth, true, false, false, 0);
}

const LibraryView::Entry* LibraryView::entryAt(int index) const
{
    return index >= 0 && index < int(m_entries.size()) ? &m_entries[size_t(index)] : nullptr;
}

void LibraryView::layout()
{
    resolveColumns();
    resolveGrid();
    const double width = geometry().width;
    const double height = geometry().height;
    const bool headerVisible = m_header->isVisible();
    // The column header hangs below the window header; the lists' content
    // starts under both and scrolls back up beneath their frosted
    // backdrops, as the file manager's lists do.
    const double tableTop = m_windowInset + kChromeGap;
    const double contentInset = headerVisible ? tableTop + kHeaderHeight : m_windowInset;
    m_header->setGeometry(
            {kListInsetLeft, tableTop, std::max(0.0, width - kListInsetLeft - kListInsetRight), kHeaderHeight});
    m_header->requestLayout();

    const Theme& theme = Theme::current();
    for (HeaderBackdrop* backdrop : {m_backdropList, m_backdropGrid}) {
        backdrop->setBaseColor(theme.secondBackground);
        backdrop->setGeometry({0, 0, width, backdrop == m_backdropList ? contentInset : m_windowInset});
    }
    m_list->setMargins({kListInsetLeft, contentInset, kListInsetRight, 8});
    m_grid->setMargins({0, m_windowInset, 0, 8});
    m_list->setVerticalBarPadding(contentInset + ScrollBar::inset, 8 + ScrollBar::inset);
    m_grid->setVerticalBarPadding(m_windowInset + ScrollBar::inset, 8 + ScrollBar::inset);
    m_list->setGeometry({0, 0, width, height});
    m_grid->setGeometry({0, 0, width, height});
    const double emptyTop = contentInset;
    const double emptyHeight = std::max(0.0, height - emptyTop);
    const SizeF empty = m_empty->sizeHint();
    m_empty->setGeometry({rounding::centeredStart(width, empty.width),
                          emptyTop + rounding::centeredStart(emptyHeight, empty.height), empty.width,
                          empty.height});
    // The rows' cells follow the columns, which a resize may have changed.
    for (size_t i = 0; i < m_list->rowCount(); ++i) {
        if (View* item = m_list->itemForRow(i))
            item->requestLayout();
    }
    for (size_t i = 0; i < m_grid->rowCount(); ++i) {
        if (View* item = m_grid->itemForRow(i))
            item->requestLayout();
    }
}

void LibraryView::paint(Painter& painter)
{
    painter.fillRect(localRect(), Theme::current().secondBackground);
}
