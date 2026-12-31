// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "library.h"
#include "savedplaylists.h"
#include "widgets.h"

#include "ui/list_view.h"
#include "ui/view.h"

#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cutefish::ui {
class HeaderBackdrop;
class HeaderButtonGroup;
class KeyEvent;
class NavigationButtons;
class SearchField;
}

class ViewModeButtons;

// The song list's toolbar, hosted in the window header to the right of the
// sidebar: back for drilled-down views, the place's name, the grid/list
// switch and the search field.
class LibraryHeader : public cutefish::ui::View
{
public:
    LibraryHeader();

    // Where the row starts, past the sidebar.
    void setInset(double inset)
    {
        if (m_inset == inset)
            return;
        m_inset = inset;
        requestLayout();
    }
    void setTitle(const std::string& text);
    void setBackVisible(bool visible);
    void releaseSearch(cutefish::ui::PointF windowPosition);
    // The grid/list switch shows only where a grid applies, and reflects the
    // current mode.
    void setViewModeVisible(bool visible);
    void setGridMode(bool grid);
    // The playlists place's "+" button shows only on its group list.
    void setPlaylistButtonVisible(bool visible);

    std::function<void()> onBack;
    std::function<void(bool grid)> onViewMode;
    // The playlists place's "+" button.
    std::function<void()> onNewPlaylist;
    std::function<void(const std::string& text)> onSearchChanged;
    // Up/down/enter while the field has focus, for the sidebar's list.
    std::function<bool(const cutefish::ui::KeyEvent& event)> onSearchKey;

protected:
    void layout() override;
    bool keyPress(const cutefish::ui::KeyEvent& event) override;

private:
    void toggleSearch();
    void openSearch();
    void closeSearch();

    cutefish::ui::NavigationButtons* m_back;
    cutefish::ui::Label* m_title;
    ViewModeButtons* m_viewMode;
    cutefish::ui::HeaderButtonGroup* m_searchButton;
    cutefish::ui::HeaderButtonGroup* m_playlistButtons;
    cutefish::ui::SearchField* m_search;
    double m_inset = 0;
};

// The library's song list and its artist, album, genre and folder groupings.
class LibraryView : public cutefish::ui::View
{
public:
    explicit LibraryView(Library& library, SavedPlaylists& playlists);

    // The header's toolbar, driven by the view's mode and entries.
    void setChrome(LibraryHeader* chrome);

    // A sidebar place: library, artists, albums, genres, songs, playlists or
    // folder:<path>. Artist, album, genre and playlist rows open inside it.
    void setMode(const std::string& id);
    const std::string& mode() const { return m_mode; }
    void setSearch(const std::string& text);
    // The album grid's list/grid choice, kept for the albums place.
    void setGridMode(bool grid);
    bool gridMode() const { return m_gridMode; }
    // The window header's height: the view reaches under it, and the lists'
    // rows scroll beneath the frosted backdrop there.
    void setWindowInset(double inset);
    void refresh();
    void setCurrentUrl(const std::string& url);

    bool isDetail() const { return !m_detail.empty(); }
    void goBack();
    // Opens a group's detail view directly, as a row's click would.
    void showDetail(const std::string& id, const std::string& title);
    std::string title() const;

    // The songs the current view can play, and the one activated.
    const std::vector<std::string>& trackUrls() const { return m_trackUrls; }

    std::function<void(const std::vector<std::string>& urls, int index)> onPlayTracks;
    std::function<void(const std::string& url, cutefish::ui::PointF windowPosition)> onTrackMenu;
    // A right press on a track inside a playlist's detail: the playlist's
    // name, the track's url, its 1-based position in the playlist file and
    // the window position.
    std::function<void(const std::string& playlist, const std::string& url, int position,
                       cutefish::ui::PointF windowPosition)>
            onPlaylistTrackMenu;
    // A right press on a playlist's row, for its menu; the name, not the id.
    std::function<void(const std::string& name, cutefish::ui::PointF windowPosition)> onPlaylistMenu;
    // A right press on an artist, album or genre row: every url the
    // collection holds, in order, and the window position.
    std::function<void(const std::vector<std::string>& urls, cutefish::ui::PointF windowPosition)>
            onCollectionMenu;

    cutefish::ui::SizeF sizeHint() const override { return {0, 0}; }

    struct Entry
    {
        enum class Kind { Track, Artist, Album, Genre, Playlist };
        Kind kind = Kind::Track;
        std::string id;
        std::string title;
        std::string artist;
        std::string album;
        std::string cover;
        int disc = 0;
        int number = 0;
        std::vector<const TrackInfo*> tracks;
        // A playlist entry's urls, in order; tracks holds only the ones the
        // library knows.
        std::vector<std::string> urls;
        double duration = 0;
    };

    // One column of the list's table, resolved for the current width: the
    // header draws them and the rows align their cells to them.
    struct TableColumn
    {
        std::string key;
        std::string title;
        double x = 0;
        double width = 0;
        bool visible = true;
        bool right = false;
        bool flexible = false;
        bool resizable = false;
        double defaultWidth = 0;
    };

    struct TableColumns
    {
        std::vector<TableColumn> columns;
    };

protected:
    void layout() override;
    void paint(cutefish::ui::Painter& painter) override;

private:
    class CoverArt;
    class TableHeader;
    class EntryRow;
    class GridCell;
    class GridRow;

    void rebuild();
    bool trackMatches(const TrackInfo& track) const;
    std::vector<const TrackInfo*> filteredTracks() const;
    std::vector<Entry> currentEntries() const;
    void sortEntries(std::vector<Entry>& entries) const;
    void activateEntry(int index);
    void playEntry(int index);
    void updateChrome();

    // The table's columns for the current mode and width, the sort state of
    // the current list, and the persisted column widths.
    bool isGroupList() const;
    // The grid applies to the group places that show covers: albums and
    // playlists.
    bool gridEligible() const;
    bool gridActive() const;
    // The grid's column count and gap for the current width; a change reflows
    // the row count.
    void resolveGrid();
    std::string sortContext() const;
    void resolveColumns();
    std::pair<std::string, bool> currentSort() const;
    void sortBy(const std::string& key);
    void resizeColumn(const std::string& key, double width);
    const Entry* entryAt(int index) const;

    Library& m_library;
    SavedPlaylists& m_playlists;
    double m_windowInset = 0;
    std::string m_mode = "library";
    std::string m_detail;
    std::string m_detailTitle;
    std::string m_search;
    std::string m_currentUrl;
    std::vector<std::string> m_trackUrls;
    std::vector<Entry> m_entries;
    // The sort each view context was last put in, for this session only.
    std::unordered_map<std::string, std::pair<std::string, bool>> m_sorts;

    double m_artistWidth = 150;
    double m_albumWidth = 170;
    TableColumns m_columns;

    bool m_gridMode = true;
    int m_gridColumns = 1;
    double m_gridGap = 0;

    LibraryHeader* m_chrome = nullptr;
    cutefish::ui::ListView* m_list;
    cutefish::ui::ListView* m_grid;
    cutefish::ui::HeaderBackdrop* m_backdropList;
    cutefish::ui::HeaderBackdrop* m_backdropGrid;
    TableHeader* m_header;
    cutefish::ui::Label* m_empty;
};
