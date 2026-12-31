// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "application.h"
#include "mprisserver.h"
#include "player.h"
#include "views/dialogs.h"
#include "views/libraryview.h"
#include "views/playerbar.h"
#include "views/sidebar.h"

#include "base/signal.h"
#include "base/timer.h"
#include "ui/drop_down_popup.h"
#include "ui/file_chooser.h"
#include "ui/menu.h"
#include "ui/view.h"
#include "ui/window.h"

#include <memory>
#include <string>
#include <vector>

class QueueView;

namespace cutefish::ui {
class ConfirmDialog;
}

// The music player's window and what it does: the library sidebar, the song
// list and the player bar, with mpv doing the playing.
class MainWindow
{
public:
    static constexpr double kHeaderHeight = 40;
    static constexpr double kMinimumWidth = 680;
    static constexpr double kMinimumHeight = 500;
    // The file manager's sidebar metrics: 190 default, 140 to 400 dragged.
    // The minimum still fits the longest place name, "Recently Added".
    static constexpr double kMinimumSidebarWidth = 140;
    static constexpr double kMaximumSidebarWidth = 400;
    static constexpr double kSidebarWidth = 190;
    // The content column keeps the width it has at the window's minimum size.
    static constexpr double kMinimumContentWidth = kMinimumWidth - kSidebarWidth;
    static constexpr double kPlayerBarHeight = PlayerBar::kHeight;

    explicit MainWindow(Application& application);
    ~MainWindow();

    cutefish::ui::Window& window() { return m_window; }
    // Expires with the window, for answers that arrive later.
    std::weak_ptr<bool> aliveToken() const { return m_alive; }
    Application& app() { return m_app; }
    Player& player() { return m_player; }

    void show();
    void close();

    bool hasMedia() const { return !m_player.source().empty(); }
    const std::string& errorMessage() const { return m_errorMessage; }

    // The song list's double click or a file handed over.
    void playUrls(const std::vector<std::string>& urls, int index);
    void openFiles();
    void playIndex(int index);
    void playNext(bool automatic);
    void playPrevious();
    void togglePause();
    void seekTo(double seconds);
    void setVolume(int value);
    void toggleMute();
    void setShuffle(bool shuffle);
    void cycleRepeat();
    // fromQueue: the press came from the queue popup, whose window the
    // position is in; queue-management items show only then. playlist and
    // playlistIndex: the detail being viewed and the track's 1-based place
    // in it, for "Remove from Playlist"; empty/0 elsewhere.
    void showTrackMenu(const std::string& url, cutefish::ui::PointF windowPosition, bool fromQueue,
                       const std::string& playlist = {}, int playlistIndex = 0);
    // A track inside a playlist's detail gets the track menu plus
    // "Remove from Playlist".
    void showPlaylistTrackMenu(const std::string& playlist, const std::string& url, int position,
                               cutefish::ui::PointF windowPosition);
    void showPlaylistMenu(const std::string& name, cutefish::ui::PointF windowPosition);
    // An artist, album or genre row's menu acts on every url it holds.
    void showCollectionMenu(const std::vector<std::string>& urls, cutefish::ui::PointF windowPosition);
    void showMediaInfo();
    // Media Info for any track: live properties when it is the one playing,
    // a probe of the file otherwise.
    void showTrackInfo(const std::string& url);
    void toggleQueuePopup();

    cutefish::base::Signal<> stateChanged;

private:
    class Root;
    friend class Root;

    void retranslate();
    void buildSidebar();
    void buildMenus();
    void buildMainMenu();
    void fillAudioMenu(cutefish::ui::Menu& audio);
    void fillSpeedMenu(cutefish::ui::Menu& speed);
    void saveQueueAsPlaylist();
    void addToPlaylist(const std::vector<std::string>& urls, const std::string& name);
    void newPlaylistFor(const std::vector<std::string>& urls);
    void newPlaylist();
    void fillAddToPlaylistMenu(cutefish::ui::Menu& menu, const std::vector<std::string>& urls);
    void renamePlaylist(const std::string& name);
    void deletePlaylist(const std::string& name);
    void bindShortcuts();
    static std::string speedText(double speed);
    void bindMpris();
    void onPlayerChanged(Player::Property property);
    void onLibraryChanged();
    void loadCurrent();
    void fileEnded();
    void updatePlayerBar();
    void updateNavigation();
    void updateInhibitor();
    void updateMpris();
    void updateTitle();
    void updateWindowChrome();
    void applyShuffle();
    void rebuildQueue(const std::vector<std::string>& ordered);
    std::string trackTitle(const std::string& url) const;
    std::string trackSubtitle(const std::string& url) const;
    std::string trackCover(const std::string& url) const;
    double trackDuration(const std::string& url) const;

    Application& m_app;
    Player m_player;
    cutefish::ui::Window m_window;
    Root* m_root = nullptr;
    SidebarView* m_sidebar = nullptr;
    LibraryView* m_library = nullptr;
    PlayerBar* m_bar = nullptr;
    std::unique_ptr<MprisServer> m_mpris;
    std::unique_ptr<Dialogs> m_dialogs;
    std::unique_ptr<cutefish::ui::Menu> m_mainMenu;

    std::string m_errorMessage;
    std::string m_barUrl;
    double m_barDuration = -1;
    std::string m_barError;
    std::string m_mode = "library";
    // The queue before a shuffle, and whether that copy is still the one in
    // use; empty while the queue is in its plain order.
    std::vector<std::string> m_unshuffled;
    bool m_shuffleCaptured = false;

    cutefish::ui::Menu m_trackMenu;
    cutefish::ui::Menu m_playlistMenu;
    cutefish::ui::Menu m_collectionMenu;
    std::vector<std::string> m_menuUrls;
    std::string m_playlistMenuName;
    std::unique_ptr<cutefish::ui::ConfirmDialog> m_playlistConfirm;
    std::string m_menuUrl;
    // The url a MediaProbe request is reading info for.
    std::string m_probeUrl;
    std::string m_menuPlaylist;
    int m_menuPlaylistIndex = 0;
    bool m_menuFromQueue = false;
    int m_menuIndex = -1;
    std::unique_ptr<cutefish::ui::FileChooser> m_fileChooser;
    std::unique_ptr<cutefish::ui::DropDownPopup> m_queuePopup;
    QueueView* m_queueView = nullptr;

    std::vector<cutefish::base::Subscription> m_subscriptions;
    cutefish::base::Subscription m_languageChanged;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};
