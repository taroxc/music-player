// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "mainwindow.h"

#include "base/i18n.h"
#include "base/locale.h"
#include "base/paths.h"
#include "ui/application.h"
#include "ui/color_provider.h"
#include "ui/dialog_window.h"
#include "ui/drag.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/sidebar_divider.h"
#include "ui/theme.h"
#include "ui/window.h"
#include "ui/window_header.h"
#include "queueview.h"
#include "urls.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <random>
#include <unordered_set>

using namespace cutefish;
using namespace cutefish::ui;
using namespace std::chrono_literals;
using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace fs = std::filesystem;

static constexpr double kSpeeds[] = {0.5, 0.75, 1, 1.25, 1.5, 2};

// Over the window while files are dragged over it.
class DropOverlay : public View
{
public:
    DropOverlay()
        : m_label(views::addLabel(this, {}, 14, ColorRecipe(ColorId::Highlight), 500))
    {
        retranslate();
    }

    void retranslate() { m_label->setText(tr("Drop to Play")); }

protected:
    void layout() override
    {
        const SizeF size = m_label->sizeHint();
        m_label->setGeometry({rounding::centeredStart(geometry().width, size.width),
                              rounding::centeredStart(geometry().height, size.height), size.width, size.height});
    }

    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        const Corners corners = theme.continuousCorners ? Corners::Continuous : Corners::Circular;
        painter.drawRoundedRect(localRect(), {theme.hugeRadius, 0, corners}, theme.highlight.withAlpha(0.12), 2,
                                theme.highlight);
    }

private:
    Label* m_label;
};

// The window's title, and what the header shows.
class MainWindow::Root : public View
{
public:
    explicit Root(MainWindow& owner)
        : m_owner(owner)
    {
        sidebar = addChild<SidebarView>();
        sidebar->setTopInset(kHeaderHeight);
        library = addChild<LibraryView>(owner.app().library(), owner.app().savedPlaylists());
        library->setWindowInset(kHeaderHeight);
        bar = addChild<PlayerBar>();
        header = addChild<WindowHeader>(kHeaderHeight);
        header->setContentUnderButtons(true);
        chrome = header->setContent<LibraryHeader>();
        chrome->setInset(sidebarWidth);
        library->setChrome(chrome);
        divider = addChild<ui::SidebarDivider>(kMinimumSidebarWidth, kMaximumSidebarWidth, kSidebarWidth);
        divider->onResized = [this](double width) { setSidebarWidth(width); };
        dropOverlay = addChild<DropOverlay>();
        dropOverlay->setVisible(false);
    }

    // The width on screen: the chosen width, but never so wide that the
    // content column drops below its minimum at the current window size.
    double visibleSidebarWidth() const
    {
        const double windowWidth = geometry().width;
        if (windowWidth <= 0)
            return sidebarWidth;
        const double widest = std::max(kMinimumSidebarWidth,
                                       std::min(kMaximumSidebarWidth,
                                                windowWidth - kMinimumContentWidth));
        return std::min(sidebarWidth, widest);
    }

    void setSidebarWidth(double width)
    {
        sidebarWidth = std::clamp(width, kMinimumSidebarWidth, kMaximumSidebarWidth);
        divider->setSidebarWidth(visibleSidebarWidth());
        requestLayout();
    }

    bool acceptsPointer() const override { return true; }

    SidebarView* sidebar;
    LibraryView* library;
    PlayerBar* bar;
    WindowHeader* header;
    LibraryHeader* chrome;
    ui::SidebarDivider* divider;
    DropOverlay* dropOverlay;
    double sidebarWidth = kSidebarWidth;
    std::function<void()> onLayout;

protected:
    void layout() override
    {
        const double width = geometry().width;
        const double height = geometry().height;
        const double bottom = std::min(kPlayerBarHeight, std::max(0.0, height));
        const double left = visibleSidebarWidth();
        chrome->setInset(left);
        header->setGeometry({0, 0, width, kHeaderHeight});
        sidebar->setGeometry({0, 0, left, height});
        // The library reaches under the window header: its rows scroll
        // beneath the frosted backdrop there, as the file manager's do.
        library->setGeometry({left, 0, std::max(0.0, width - left),
                              std::max(0.0, height - bottom)});
        bar->setGeometry({left, height - bottom, std::max(0.0, width - left), bottom});
        divider->setGeometry({left - ui::SidebarDivider::kWidth / 2, 0, ui::SidebarDivider::kWidth,
                              height});
        divider->setSidebarWidth(left);
        dropOverlay->setGeometry(localRect().adjusted(8, 8, -8, -8));
        if (onLayout)
            onLayout();
    }

    bool canDrop(const DropOffer& offer) const override { return offer.hasMimeType("text/uri-list"); }

    void paint(Painter& painter) override
    {
        // The content column is opaque; the sidebar column stays clear so the
        // window's blur shows through the sidebar's own tint.
        const double left = visibleSidebarWidth();
        painter.fillRect({left, 0, std::max(0.0, geometry().width - left), geometry().height},
                         Theme::current().secondBackground);
    }

    void dragEnter(const DragEvent&) override { dropOverlay->setVisible(true); }

    uint32_t dragUpdate(const DragEvent&) override { return CopyAction; }

    void dragLeave() override { dropOverlay->setVisible(false); }

    uint32_t drop(const DragEvent& event) override
    {
        dropOverlay->setVisible(false);
        event.offer->read("text/uri-list", [this, alive = m_owner.aliveToken()](std::string data) {
            if (alive.expired())
                return;
            m_owner.app().openUrls(urls::fromUriList(data));
            m_owner.window().activate();
        });
        return CopyAction;
    }

private:
    MainWindow& m_owner;
};

MainWindow::MainWindow(::Application& application)
    : m_app(application)
{
    m_window.setTitle(tr("Music Player"));
    m_window.resize({980, 640});
    m_window.setMinimumSize({kMinimumWidth, kMinimumHeight});
    m_window.setRestoresSize("Main");
    m_window.setResizeAroundCenter(true);

    auto root = std::make_unique<Root>(*this);
    m_root = root.get();
    m_sidebar = m_root->sidebar;
    m_library = m_root->library;
    m_bar = m_root->bar;
    m_window.setContentView(std::move(root));

    m_bar->onTogglePlay = [this] { togglePause(); };
    m_bar->onPrevious = [this] { playPrevious(); };
    m_bar->onNext = [this] { playNext(false); };
    m_bar->onSeek = [this](double seconds) { seekTo(seconds); };
    m_bar->onVolume = [this](int volume) { setVolume(volume); };
    m_bar->onToggleMute = [this] { toggleMute(); };
    m_bar->onToggleShuffle = [this] { setShuffle(!m_app.settings().shuffle()); };
    m_bar->onCycleRepeat = [this] { cycleRepeat(); };

    m_sidebar->onActivated = [this](const std::string& id) {
        m_mode = id;
        m_library->setMode(id);
        m_sidebar->setCurrent(id);
    };
    m_root->chrome->onNewPlaylist = [this] { newPlaylist(); };
    m_root->chrome->onSearchChanged = [this](const std::string& text) { m_library->setSearch(text); };
    m_root->chrome->onSearchKey = [this](const KeyEvent& event) { return m_sidebar->navigateKey(event); };
    m_library->onPlayTracks = [this](const std::vector<std::string>& urls, int index) { playUrls(urls, index); };
    m_library->onTrackMenu = [this](const std::string& url, PointF position) {
        showTrackMenu(url, position, false);
    };
    m_library->onPlaylistTrackMenu = [this](const std::string& playlist, const std::string& url, int index,
                                             PointF windowPosition) {
        showPlaylistTrackMenu(playlist, url, index, windowPosition);
    };
    m_library->onPlaylistMenu = [this](const std::string& name, PointF position) {
        showPlaylistMenu(name, position);
    };
    m_library->onCollectionMenu = [this](const std::vector<std::string>& urls, PointF position) {
        showCollectionMenu(urls, position);
    };

    // The playing queue drops down from the player bar's queue button.
    m_queuePopup = std::make_unique<DropDownPopup>();
    m_queueView = m_queuePopup->setContent<QueueView>(m_app.playlist(), m_app.library());
    m_queuePopup->onClosed = [this] { m_bar->queueButton()->setChecked(false); };
    m_queueView->onCleared = [this] { m_queuePopup->close(); };
    m_queueView->onPlayIndex = [this](int index) { playIndex(index); };
    m_queueView->onTrackMenu = [this](const std::string& url, PointF position) {
        showTrackMenu(url, position, true);
    };
    m_bar->onToggleQueue = [this] { toggleQueuePopup(); };

    m_window.onCloseRequested = [this] { close(); };
    m_window.onPointerPressed = [this](PointF position, MouseButton) { m_root->chrome->releaseSearch(position); };
    m_window.onActiveChanged = [this] {
        updateWindowChrome();
        // Views colour their text by it as they lay out.
        m_window.requestLayout();
        if (m_bar)
            m_bar->requestPaint();
        stateChanged.emit();
    };
    m_root->onLayout = [this] { updateWindowChrome(); };

    m_subscriptions.push_back(m_player.changed.connect([this](Player::Property property) { onPlayerChanged(property); }));
    m_subscriptions.push_back(m_player.fileLoaded.connect([this] {
        if (!m_player.source().empty())
            m_app.settings().addRecentFile(m_player.source());
        updatePlayerBar();
        updateMpris();
    }));
    m_subscriptions.push_back(m_player.playbackFailed.connect([this](const std::string& message) {
        m_errorMessage = message;
        updatePlayerBar();
        updateMpris();
    }));

    Playlist& playlist = m_app.playlist();
    m_subscriptions.push_back(playlist.currentIndexChanged.connect([this] {
        loadCurrent();
        m_queueView->reload();
    }));
    m_subscriptions.push_back(playlist.rowsChanged.connect([this] {
        m_queueView->refresh();
        if (m_queuePopup->isOpen())
            m_queuePopup->updateSize();
        updateNavigation();
        updateMpris();
    }));
    m_subscriptions.push_back(playlist.rowChanged.connect([this](int row) { m_queueView->rowChanged(row); }));
    for (base::Signal<>* signal : {&playlist.repeatModeChanged, &playlist.navigationChanged})
        m_subscriptions.push_back(signal->connect([this] {
            updateNavigation();
            updateMpris();
        }));

    m_subscriptions.push_back(m_app.openRequested.connect([this](const std::vector<std::string>& urls) {
        playUrls(urls, 0);
    }));
    m_subscriptions.push_back(m_app.savedPlaylists().changed.connect(
            [this] { m_library->refresh(); }));
    m_subscriptions.push_back(m_app.mediaProbe().found.connect(
            [this](const std::string& url, const MpvNode::Map& info) {
        if (url != m_probeUrl)
            return;
        m_probeUrl.clear();
        m_dialogs->mediaInfo(info, trackTitle(url));
    }));
    m_subscriptions.push_back(m_app.activationRequested.connect(
            [this](const std::string& token) { m_window.activate(token); }));

    Library& library = m_app.library();
    m_subscriptions.push_back(library.tracksChanged.connect([this] { onLibraryChanged(); }));
    m_subscriptions.push_back(library.scanningChanged.connect([this](bool) { onLibraryChanged(); }));

    PlayerSettings& settings = m_app.settings();
    m_subscriptions.push_back(settings.volumeChanged.connect([this] {
        m_player.setVolume(m_app.settings().volume());
        updatePlayerBar();
    }));
    m_subscriptions.push_back(settings.mutedChanged.connect([this] {
        m_player.setMuted(m_app.settings().muted());
        updatePlayerBar();
    }));
    m_subscriptions.push_back(settings.shuffleChanged.connect([this] {
        applyShuffle();
        updatePlayerBar();
    }));
    m_subscriptions.push_back(settings.libraryFoldersChanged.connect([this] { buildSidebar(); }));
    m_languageChanged = cutefish::ui::Application::instance()->languageChanged.connect([this] { retranslate(); });

    m_player.setVolume(settings.volume());
    m_player.setMuted(settings.muted());

    m_dialogs = std::make_unique<Dialogs>(*this);

    buildSidebar();
    buildMenus();
    bindShortcuts();
    bindMpris();
    updateNavigation();
    updatePlayerBar();
    updateTitle();
    updateWindowChrome();
}

MainWindow::~MainWindow() = default;

void MainWindow::show()
{
    m_window.show();
}

void MainWindow::close()
{
    cutefish::ui::Application::instance()->quit();
}

void MainWindow::retranslate()
{
    m_window.setTitle(tr("Music Player"));
    buildSidebar();
    buildMainMenu();
    if (m_dialogs)
        m_dialogs->retranslate();
    m_library->refresh();
    m_bar->retranslate();
    m_queueView->retranslate();
    m_app.inhibitor().retranslate();
    updateTitle();
}

void MainWindow::buildSidebar()
{
    std::vector<SidebarView::Entry> entries;
    const auto add = [&entries](const char* id, const char* title, const char* icon) {
        entries.push_back({id, tr(title), icon});
    };
    add("library", "Library", "library");
    add("artists", "Artists", "artists");
    add("albums", "Albums", "albums");
    add("genres", "Genres", "genres");
    add("playlists", "Playlists", "playlist");
    m_sidebar->setEntries(std::move(entries));
    m_sidebar->setCurrent(m_mode);
}

void MainWindow::onLibraryChanged()
{
    m_library->refresh();
    if (m_app.library().isScanning())
        return;
    // A rescan may have changed the metadata the queue's rows show.
    m_queueView->refresh();
}

void MainWindow::playUrls(const std::vector<std::string>& urls, int index)
{
    if (urls.empty())
        return;
    Playlist& playlist = m_app.playlist();
    // A fresh queue drops the old shuffle snapshot; applyShuffle below takes
    // a new one when shuffle is on.
    m_unshuffled.clear();
    m_shuffleCaptured = false;
    playlist.open(urls, false);
    if (index > 0 && index < playlist.count())
        playlist.setCurrentIndex(index);
    else if (index < 0)
        playlist.setCurrentIndex(playlist.count() - 1);
    if (m_app.settings().shuffle())
        applyShuffle();
    m_library->setCurrentUrl(playlist.currentUrl());
}

void MainWindow::playIndex(int index)
{
    if (index == m_app.playlist().currentIndex()) {
        m_player.seek(0, true);
        m_player.setPaused(false);
    } else {
        m_app.playlist().setCurrentIndex(index);
    }
}

void MainWindow::playNext(bool automatic)
{
    if (!m_app.playlist().next(automatic)) {
        m_player.setPaused(true);
        updatePlayerBar();
    }
}

void MainWindow::playPrevious()
{
    // Like a CD player: back to the start first, unless it just began.
    if (m_player.position() > 3 || !m_app.playlist().hasPrevious()) {
        seekTo(0);
        return;
    }
    m_app.playlist().previous();
}

void MainWindow::togglePause()
{
    if (!hasMedia()) {
        openFiles();
        return;
    }
    m_player.setPaused(!(m_player.paused() || m_player.endReached()));
}

void MainWindow::seekTo(double seconds)
{
    if (!m_player.seekable())
        return;
    m_player.seek(seconds, true);
    m_bar->setPosition(seconds);
}

void MainWindow::setVolume(int value)
{
    value = std::clamp(value, 0, 100);
    if (value == m_app.settings().volume())
        return;
    m_app.settings().setVolume(value);
}

void MainWindow::toggleMute()
{
    PlayerSettings& settings = m_app.settings();
    settings.setMuted(!settings.muted());
}

void MainWindow::setShuffle(bool shuffle)
{
    m_app.settings().setShuffle(shuffle);
}

void MainWindow::cycleRepeat()
{
    // Off, then every song, then this one.
    const int current = int(m_app.playlist().repeatMode());
    const int next = current == 0 ? 2 : current == 2 ? 1 : 0;
    m_app.playlist().setRepeatMode(Playlist::RepeatMode(next));
}

void MainWindow::loadCurrent()
{
    const std::string url = m_app.playlist().currentUrl();
    m_errorMessage.clear();
    if (url.empty()) {
        m_player.stop();
        updatePlayerBar();
        updateTitle();
        return;
    }
    if (url == m_player.source() && m_player.loaded() && !m_player.endReached()) {
        // The same file again: from the start, as Repeat One does.
        m_player.seek(0, true);
        m_player.setPaused(false);
        return;
    }
    m_library->setCurrentUrl(url);
    m_player.load(url, {}, false);
    updatePlayerBar();
    updateTitle();
}

void MainWindow::fileEnded()
{
    if (m_player.loopFile())
        return;
    if (!m_app.playlist().next(true))
        m_player.setPaused(true);
    updatePlayerBar();
}

void MainWindow::onPlayerChanged(Player::Property property)
{
    using P = Player::Property;
    switch (property) {
    case P::Position:
        m_bar->setPosition(m_player.position());
        if (m_mpris)
            m_mpris->setPosition(int64_t(std::lround(m_player.position() * 1e6)));
        return;
    case P::Duration:
        if (m_player.loaded() && m_player.duration() > 0)
            m_app.playlist().setDuration(m_player.source(), m_player.duration());
        updatePlayerBar();
        break;
    case P::Paused:
    case P::Loaded:
        updatePlayerBar();
        updateInhibitor();
        break;
    case P::EndReached:
        if (m_player.endReached())
            fileEnded();
        break;
    case P::MediaTitle:
        updatePlayerBar();
        updateTitle();
        break;
    default:
        break;
    }
    updateMpris();
    stateChanged.emit();
}

void MainWindow::updatePlayerBar()
{
    const std::string url = m_player.source();
    if (url.empty()) {
        if (!m_barUrl.empty()) {
            m_bar->clearTrack();
            m_barUrl.clear();
            m_barDuration = -1;
            m_barError.clear();
        }
    } else {
        double duration = m_player.duration();
        if (duration <= 0)
            duration = trackDuration(url);
        if (url != m_barUrl || (duration > 0 && duration != m_barDuration) || m_errorMessage != m_barError) {
            m_bar->setTrack(trackTitle(url), m_errorMessage.empty() ? trackSubtitle(url) : m_errorMessage,
                            trackCover(url), duration);
            m_barUrl = url;
            m_barDuration = duration;
            m_barError = m_errorMessage;
        }
        m_bar->setPosition(m_player.position());
    }
    m_bar->setPlaying(m_player.loaded() && !m_player.paused() && !m_player.endReached());
    m_bar->setNavigation(m_app.playlist().hasPrevious(), m_app.playlist().hasNext());
    m_bar->setVolumeState(m_app.settings().volume(), m_app.settings().muted());
    m_bar->setShuffle(m_app.settings().shuffle());
    m_bar->setRepeatMode(int(m_app.playlist().repeatMode()));
}

void MainWindow::updateNavigation()
{
    m_bar->setNavigation(m_app.playlist().hasPrevious(), m_app.playlist().hasNext());
    m_bar->setRepeatMode(int(m_app.playlist().repeatMode()));
}

void MainWindow::updateInhibitor()
{
    m_app.inhibitor().setMode(m_player.loaded() && !m_player.paused() ? SleepInhibitor::Mode::Suspend
                                                                      : SleepInhibitor::Mode::Off);
}

void MainWindow::updateTitle()
{
    // The playing track's name, as the video player's window shows the file's.
    m_window.setTitle(hasMedia() ? trackTitle(m_player.source()) : tr("Music Player"));
}

void MainWindow::updateWindowChrome()
{
    const bool active = m_window.isActive();
    m_window.setBackgroundColor(
        color(active ? ColorId::TranslucentWindowBackground : ColorId::TranslucentWindowBackgroundInactive));
    const SizeF size = m_window.size();
    const double radius = Theme::current().windowRadius;
    // The blur reaches only past the sidebar, so the content pane stays
    // opaque and the frosted strip is the sidebar alone.
    m_window.setBackgroundBlur(
        {0, 0, std::min(size.width, m_root->visibleSidebarWidth() + radius), size.height}, radius);
    // The queue popup drops above the player bar's queue button: it may grow
    // to the room between the button and the window's top, as the video
    // player's panel fills the height over its bars.
    m_queueView->setMaxHeight(std::max(160.0, size.height - kPlayerBarHeight - 32));
    if (m_queuePopup->isOpen())
        m_queuePopup->updateSize();
}

void MainWindow::updateMpris()
{
    if (!m_mpris)
        return;
    const Playlist& playlist = m_app.playlist();
    m_mpris->setCanPlay(hasMedia());
    m_mpris->setCanPause(hasMedia());
    m_mpris->setCanSeek(m_player.seekable());
    m_mpris->setCanGoNext(playlist.hasNext());
    m_mpris->setCanGoPrevious(playlist.hasPrevious());
    m_mpris->setPlaybackStatus(!m_player.loaded() ? MprisServer::PlaybackStatus::Stopped
                               : m_player.paused() ? MprisServer::PlaybackStatus::Paused
                                                   : MprisServer::PlaybackStatus::Playing);
    m_mpris->setLoopStatus(playlist.repeatMode() == Playlist::RepeatMode::All ? MprisServer::LoopStatus::Playlist
                               : playlist.repeatMode() == Playlist::RepeatMode::One ? MprisServer::LoopStatus::Track
                                                                                : MprisServer::LoopStatus::None);
    m_mpris->setRate(m_player.speed());
    m_mpris->setVolume(m_player.muted() ? 0 : m_player.volume() / 100.0);
    m_mpris->setPosition(int64_t(std::lround(m_player.position() * 1e6)));
    MprisServer::Metadata metadata;
    metadata.trackId = "/org/cutefish/MusicPlayer/Track/" + std::to_string(std::max(0, playlist.currentIndex()));
    metadata.title = hasMedia() ? trackTitle(m_player.source()) : std::string();
    const double duration = m_player.duration() > 0 ? m_player.duration() : trackDuration(m_player.source());
    metadata.length = int64_t(std::lround(duration * 1e6));
    metadata.url = m_player.source();
    const std::string cover = trackCover(m_player.source());
    metadata.artUrl = !cover.empty() && fs::exists(cover) ? urls::fromLocalFile(cover) : std::string();
    m_mpris->setMetadata(metadata);
}

std::string MainWindow::trackTitle(const std::string& url) const
{
    if (const TrackInfo* track = m_app.library().track(url); track && !track->title.empty())
        return track->title;
    if (!m_player.mediaTitle().empty())
        return m_player.mediaTitle();
    return ::Application::displayName(url);
}

std::string MainWindow::trackSubtitle(const std::string& url) const
{
    if (const TrackInfo* track = m_app.library().track(url)) {
        std::string text;
        if (!track->artist.empty())
            text = track->artist;
        if (!track->album.empty())
            text += text.empty() ? track->album : " — " + track->album;
        if (!text.empty())
            return text;
    }
    if (urls::isLocalFile(url)) {
        const fs::path parent = fs::path(urls::toLocalFile(url)).parent_path();
        return parent.filename().string();
    }
    return urls::host(url);
}

std::string MainWindow::trackCover(const std::string& url) const
{
    if (const TrackInfo* track = m_app.library().track(url))
        return track->cover;
    return {};
}

double MainWindow::trackDuration(const std::string& url) const
{
    if (const TrackInfo* track = m_app.library().track(url); track && track->duration > 0)
        return track->duration;
    const Playlist& playlist = m_app.playlist();
    for (int i = 0; i < playlist.count(); ++i) {
        if (playlist.url(i) == url)
            return playlist.duration(i);
    }
    return 0;
}

void MainWindow::applyShuffle()
{
    Playlist& playlist = m_app.playlist();
    const bool shuffle = m_app.settings().shuffle();
    if (!shuffle) {
        if (!m_shuffleCaptured)
            return;
        // Back to the order the queue had before shuffling, the song playing
        // first so the rebuild does not restart it.
        const std::unordered_set<std::string> current(playlist.urls().begin(), playlist.urls().end());
        std::vector<std::string> ordered;
        for (const std::string& url : m_unshuffled) {
            if (current.count(url))
                ordered.push_back(url);
        }
        for (const std::string& url : playlist.urls()) {
            if (std::find(m_unshuffled.begin(), m_unshuffled.end(), url) == m_unshuffled.end())
                ordered.push_back(url);
        }
        m_unshuffled.clear();
        m_shuffleCaptured = false;
        if (!ordered.empty())
            rebuildQueue(ordered);
        return;
    }

    if (!m_shuffleCaptured) {
        m_unshuffled = playlist.urls();
        m_shuffleCaptured = true;
    }
    std::vector<std::string> ordered = playlist.urls();
    std::mt19937 rng(std::random_device{}());
    std::shuffle(ordered.begin(), ordered.end(), rng);
    if (!ordered.empty())
        rebuildQueue(ordered);
}

void MainWindow::rebuildQueue(const std::vector<std::string>& ordered)
{
    Playlist& playlist = m_app.playlist();
    // The playing song stays current without a reload; replace emits
    // currentIndexChanged only when the current URL actually changes.
    playlist.replace(ordered, playlist.currentUrl());
}

void MainWindow::openFiles()
{
    m_fileChooser = std::make_unique<FileChooser>(&m_window);
    m_fileChooser->setMode(FileChooser::Mode::OpenFiles);
    m_fileChooser->setTitle(tr("Open Music"));
    const std::string last = urls::toLocalFile(m_app.settings().lastFolder());
    m_fileChooser->setCurrentFolder(!last.empty() ? last : base::paths::userDirectory(base::paths::UserDirectory::Music));
    m_fileChooser->setFilters({FileChooser::Filter::fromNameFilter(tr("Audio files (*.aac *.aif *.aiff *.ape *.flac *.m4a *.m4b *.mka *.mp3 *.oga *.ogg *.opus *.wav *.wma *.wv)")),
                               // TRANSLATORS: keep the ASCII parentheses and the pattern in them unchanged.
                               FileChooser::Filter::fromNameFilter(tr("All files (*)"))});
    m_fileChooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
        if (paths.empty())
            return;
        m_app.settings().setLastFolder(urls::fromLocalFile(fs::path(paths.front()).parent_path().string()));
        std::vector<std::string> urls;
        for (const std::string& path : paths)
            urls.push_back(urls::fromLocalFile(path));
        playUrls(urls, 0);
    };
    m_fileChooser->open();
}

void MainWindow::toggleQueuePopup()
{
    if (m_queuePopup->isOpen()) {
        m_queuePopup->close();
        return;
    }
    // rowsChanged keeps the view current; nothing to rebuild here.
    // Right-aligned like the video player's side panel, which sits 12px
    // inside the window's right edge: the popup grows rightward from its
    // anchor's left edge, so anchor it popup-width left of that inset.
    views::IconButton* button = m_bar->queueButton();
    const PointF buttonTopLeft = button->mapToWindow({0, 0});
    const double left =
        m_window.size().width - 12 - std::ceil(m_queueView->sizeHint().width);
    const RectF anchor{left - buttonTopLeft.x, 0, 1, button->geometry().height};
    m_queuePopup->popupFor(button, 6, anchor);
    m_queueView->showCurrent();
    m_bar->queueButton()->setChecked(true);
}

void MainWindow::showTrackMenu(const std::string& url, PointF windowPosition, bool fromQueue,
                               const std::string& playlist, int playlistIndex)
{
    m_menuUrl = url;
    m_menuFromQueue = fromQueue;
    m_menuPlaylist = playlist;
    m_menuPlaylistIndex = playlistIndex;
    m_menuIndex = -1;
    if (fromQueue) {
        const auto& urls = m_app.playlist().urls();
        for (size_t i = 0; i < urls.size(); ++i) {
            if (urls[i] == url)
                m_menuIndex = int(i);
        }
    }
    // The queue's rows report positions in the popup's own window.
    Window* parent = fromQueue && m_queuePopup->window() ? m_queuePopup->window() : &m_window;
    m_trackMenu.popup(parent, windowPosition);
}

void MainWindow::showPlaylistTrackMenu(const std::string& playlist, const std::string& url, int position,
                                       PointF windowPosition)
{
    showTrackMenu(url, windowPosition, false, playlist, position);
}

void MainWindow::showPlaylistMenu(const std::string& name, PointF windowPosition)
{
    m_playlistMenuName = name;
    m_playlistMenu.popup(&m_window, windowPosition);
}

void MainWindow::showCollectionMenu(const std::vector<std::string>& urls, PointF windowPosition)
{
    m_menuUrls = urls;
    m_collectionMenu.popup(&m_window, windowPosition);
}

void MainWindow::saveQueueAsPlaylist()
{
    const std::vector<std::string> urls = m_app.playlist().urls();
    if (urls.empty())
        return;
    m_dialogs->playlistName(tr("Save Queue as Playlist"), tr("Save"), {}, [this, urls](const std::string& name) {
        if (!m_app.savedPlaylists().save(name, urls))
            return;
        // The changed signal has already refreshed the view; open the new
        // playlist as the albums place would.
        m_mode = "playlists";
        m_sidebar->setCurrent(m_mode);
        m_library->setMode(m_mode);
        m_library->showDetail("playlist:" + name, name);
    });
}

void MainWindow::addToPlaylist(const std::vector<std::string>& urls, const std::string& name)
{
    std::vector<std::string> all = m_app.savedPlaylists().urls(name);
    const size_t before = all.size();
    for (const std::string& url : urls) {
        if (!url.empty() && std::find(all.begin(), all.end(), url) == all.end())
            all.push_back(url);
    }
    if (all.size() != before)
        m_app.savedPlaylists().save(name, all);
}

void MainWindow::newPlaylistFor(const std::vector<std::string>& urls)
{
    std::vector<std::string> clean;
    for (const std::string& url : urls) {
        if (!url.empty())
            clean.push_back(url);
    }
    if (clean.empty())
        return;
    m_dialogs->playlistName(tr("New Playlist"), tr("Create"), {}, [this, clean](const std::string& name) {
        m_app.savedPlaylists().save(name, clean);
    });
}

void MainWindow::newPlaylist()
{
    m_dialogs->playlistName(tr("New Playlist"), tr("Create"), {}, [this](const std::string& name) {
        const auto playlists = m_app.savedPlaylists().playlists();
        const bool taken = std::any_of(playlists.begin(), playlists.end(),
                                       [&name](const auto& playlist) { return playlist.name == name; });
        if (taken) {
            // save() would overwrite the file; an empty playlist must not
            // wipe an existing one.
            m_playlistConfirm = std::make_unique<ConfirmDialog>(&m_window, tr("Playlist Not Created"),
                                                              format(tr("A playlist named “{name}” already exists."),
                                                                     {{"name", name}}));
            m_playlistConfirm->setCancelVisible(false);
            m_playlistConfirm->setConfirmText(tr("OK"));
            m_playlistConfirm->onAccepted = [] {};
            m_playlistConfirm->show();
            return;
        }
        if (!m_app.savedPlaylists().save(name, {}))
            return;
        // Open the new playlist, as saving the queue does.
        m_mode = "playlists";
        m_sidebar->setCurrent(m_mode);
        m_library->setMode(m_mode);
        m_library->showDetail("playlist:" + name, name);
    });
}

// The "Add to Playlist" submenu's rows: one per playlist, checked and
// disabled where the track already sits, then a way to make a new one.
void MainWindow::fillAddToPlaylistMenu(Menu& menu, const std::vector<std::string>& urls)
{
    menu.clear();
    const auto playlists = m_app.savedPlaylists().playlists();
    for (const auto& playlist : playlists) {
        // Checked when the playlist already holds every url; a partial match
        // still offers the item, which adds only what is missing.
        const bool member = !urls.empty()
                            && std::all_of(urls.begin(), urls.end(), [&playlist](const std::string& url) {
                                   return std::find(playlist.urls.begin(), playlist.urls.end(), url)
                                          != playlist.urls.end();
                               });
        const size_t row = menu.addItem(playlist.name, [this, urls, name = playlist.name] {
            addToPlaylist(urls, name);
        });
        if (member) {
            menu.setItemChecked(row, true);
            menu.setItemEnabled(row, false);
        }
    }
    if (!playlists.empty())
        menu.addSeparator();
    menu.addItem(tr("New Playlist…"), [this, urls] { newPlaylistFor(urls); });
}

void MainWindow::renamePlaylist(const std::string& name)
{
    m_dialogs->playlistName(tr("Rename Playlist"), tr("Rename"), name, [this, name](const std::string& value) {
        if (value == name)
            return;
        if (m_app.savedPlaylists().rename(name, value))
            return;
        // The name is taken: the file could not be renamed onto it.
        m_playlistConfirm = std::make_unique<ConfirmDialog>(&m_window, tr("Playlist Not Renamed"),
                                                          format(tr("A playlist named “{name}” already exists."),
                                                                 {{"name", value}}));
        m_playlistConfirm->setCancelVisible(false);
        m_playlistConfirm->setConfirmText(tr("OK"));
        m_playlistConfirm->onAccepted = [] {};
        m_playlistConfirm->show();
    });
}

void MainWindow::deletePlaylist(const std::string& name)
{
    m_playlistConfirm = std::make_unique<ConfirmDialog>(&m_window, tr("Delete Playlist"),
                                                      format(tr("“{name}” will be deleted."), {{"name", name}}));
    m_playlistConfirm->setDestructive(true);
    m_playlistConfirm->setConfirmText(tr("Delete"));
    m_playlistConfirm->onAccepted = [this, name] { m_app.savedPlaylists().remove(name); };
    m_playlistConfirm->show();
}

void MainWindow::buildMainMenu()
{
    m_window.setMainMenu(nullptr);
    m_mainMenu = std::make_unique<Menu>();
    const uint32_t ctrl = ControlModifier;
    const auto refill = [this](Menu* menu, void (MainWindow::*fill)(Menu&)) {
        menu->onAboutToShow = [this, menu, fill] {
            menu->clear();
            (this->*fill)(*menu);
        };
    };

    Menu* application = m_mainMenu->addSubmenu(tr("Music Player"));
    application->setRole(MenuRole::Application);
    application->addItem(tr("About Music Player"), [this] { m_dialogs->about(); });
    application->addSeparator();
    const size_t settings = application->addItem(tr("Settings…"), [this] { m_dialogs->preferences(); });
    application->setItemKeyEquivalent(settings, ",", ctrl);
    application->addSeparator();
    application->addItem(tr("Hide Music Player"), [this] { m_window.hideApplication(); });
    application->addSeparator();
    const size_t quit = application->addItem(tr("Quit Music Player"), [this] { close(); });
    application->setItemKeyEquivalent(quit, "q", ctrl);

    Menu* file = m_mainMenu->addSubmenu(tr("File"));
    const size_t open = file->addItem(tr("Open File…"), [this] { openFiles(); });
    file->setItemKeyEquivalent(open, "o", ctrl);
    const size_t openUrl = file->addItem(tr("Open URL…"), [this] { m_dialogs->openUrl(); });
    file->setItemKeyEquivalent(openUrl, "l", ctrl);
    const size_t recentRow = openUrl + 1;
    Menu* recent = file->addSubmenu(tr("Open Recent"));
    recent->onAboutToShow = [this, recent] {
        recent->clear();
        for (const auto& recentFile : m_app.settings().recentFiles()) {
            const std::string url = recentFile.url;
            recent->addItem(recentFile.name, [this, url] { m_app.openUrls({url}); });
        }
        recent->addSeparator();
        recent->addItem(tr("Clear Recent"), [this] { m_app.settings().clearRecentFiles(); });
    };
    const size_t rescanRow = file->addItem(tr("Rescan Library"), [this] { m_app.library().rescan(); });
    file->addItem(tr("New Playlist…"), [this] { newPlaylist(); });
    file->addSeparator();
    const size_t show = file->addItem(tr("Show in Files"), [this] {
        if (hasMedia())
            m_app.showInFolder(m_player.source());
    });
    file->addSeparator();
    const size_t closeWindow = file->addItem(tr("Close Window"), [this] { close(); });
    file->setItemKeyEquivalent(closeWindow, "w", ctrl);
    file->onAboutToShow = [this, file, recentRow, rescanRow, show] {
        file->setItemEnabled(recentRow, !m_app.settings().recentFiles().empty());
        file->setItemEnabled(rescanRow, !m_app.library().isScanning());
        file->setItemEnabled(show, hasMedia() && urls::isLocalFile(m_player.source()));
    };

    Menu* playback = m_mainMenu->addSubmenu(tr("Playback"));
    const size_t play = playback->addItem(tr("Play"), [this] {
        if (hasMedia())
            togglePause();
    });
    playback->setItemKeyEquivalent(play, "Space", NoModifier);
    const size_t previous = playback->addItem(tr("Previous"), [this] { playPrevious(); });
    playback->setItemKeyEquivalent(previous, "b", NoModifier);
    const size_t next = playback->addItem(tr("Next"), [this] { playNext(false); });
    playback->setItemKeyEquivalent(next, "n", NoModifier);
    playback->addSeparator();
    const size_t audioRow = next + 2;
    const size_t speedRow = audioRow + 1;
    refill(playback->addSubmenu(tr("Audio")), &MainWindow::fillAudioMenu);
    refill(playback->addSubmenu(tr("Speed")), &MainWindow::fillSpeedMenu);
    playback->addSeparator();
    Menu* repeat = playback->addSubmenu(tr("Repeat"));
    const std::vector<std::pair<Playlist::RepeatMode, const char*>> modes = {
        {Playlist::RepeatMode::Off, "Off"},
        {Playlist::RepeatMode::All, "All"},
        {Playlist::RepeatMode::One, "One"},
    };
    std::vector<size_t> modeRows;
    for (const auto& [mode, name] : modes) {
        modeRows.push_back(repeat->addItem(tr(name), [this, mode] { m_app.playlist().setRepeatMode(mode); }));
    }
    repeat->onAboutToShow = [this, repeat, modeRows, modes] {
        const Playlist::RepeatMode current = m_app.playlist().repeatMode();
        for (size_t i = 0; i < modeRows.size(); ++i)
            repeat->setItemChecked(modeRows[i], modes[i].first == current);
    };
    const size_t shuffle = playback->addItem(tr("Shuffle"), [this] { setShuffle(!m_app.settings().shuffle()); });
    const size_t savePlaylist =
            playback->addItem(tr("Save Queue as Playlist…"), [this] { saveQueueAsPlaylist(); });
    playback->onAboutToShow = [this, playback, play, previous, next, audioRow, speedRow, shuffle, savePlaylist] {
        const bool media = hasMedia();
        playback->setItemText(play, m_player.paused() || m_player.endReached() ? tr("Play") : tr("Pause"));
        playback->setItemEnabled(play, media);
        playback->setItemEnabled(previous, m_app.playlist().hasPrevious() || (media && m_player.position() > 3));
        playback->setItemEnabled(next, m_app.playlist().hasNext());
        for (size_t row = audioRow; row <= speedRow; ++row)
            playback->setItemEnabled(row, m_player.loaded());
        playback->setItemChecked(shuffle, m_app.settings().shuffle());
        playback->setItemEnabled(savePlaylist, m_app.playlist().count() > 0);
    };

    Menu* windowMenu = m_mainMenu->addSubmenu(tr("Window"));
    windowMenu->setRole(MenuRole::Windows);
    windowMenu->addItem(tr("Minimize"), [this] { m_window.minimize(); });
    windowMenu->addItem(tr("Zoom"), [this] { m_window.setMaximized(!m_window.states().maximized); });

    Menu* help = m_mainMenu->addSubmenu(tr("Help"));
    help->setRole(MenuRole::Help);
    const size_t shortcuts = help->addItem(tr("Keyboard Shortcuts"), [this] { m_dialogs->shortcuts(); });
    help->setItemKeyEquivalent(shortcuts, "?", ctrl);

    m_window.setMainMenu(m_mainMenu.get());
}

void MainWindow::fillAudioMenu(Menu& audio)
{
    if (m_player.audioTracks().empty()) {
        const size_t none = audio.addItem(tr("No Audio Tracks"), nullptr);
        audio.setItemEnabled(none, false);
    }
    for (const auto& track : m_player.audioTracks()) {
        const int id = track.id;
        const size_t item = audio.addItem(track.label, [this, id] { m_player.setAudioTrack(id); });
        audio.setItemChecked(item, m_player.audioTrack() == id);
    }
}

void MainWindow::fillSpeedMenu(Menu& speed)
{
    for (const double value : kSpeeds) {
        // TRANSLATORS: the normal playback speed.
        const size_t item = speed.addItem(value == 1 ? tr("Normal") : speedText(value),
                                           [this, value] { m_player.setSpeed(value); });
        speed.setItemChecked(item, std::abs(m_player.speed() - value) < 0.001);
    }
}

void MainWindow::showMediaInfo()
{
    if (!m_player.loaded())
        return;
    m_dialogs->mediaInfo(m_player.mediaInfo(), trackTitle(m_player.source()));
}

void MainWindow::showTrackInfo(const std::string& url)
{
    if (url.empty())
        return;
    if (url == m_player.source() && m_player.loaded()) {
        showMediaInfo();
        return;
    }
    m_probeUrl = url;
    m_app.mediaProbe().probe(url);
}

std::string MainWindow::speedText(double speed)
{
    const bool tenths = std::fmod(std::round(speed * 100), 10) == 0;
    return base::Locale::system().toString(speed, tenths ? 1 : 2) + "×";
}

void MainWindow::buildMenus()
{
    buildMainMenu();

    m_trackMenu.onAboutToShow = [this] {
        m_trackMenu.clear();
        const size_t play = m_trackMenu.addItem(tr("Play"), [this] {
            if (m_menuIndex >= 0)
                playIndex(m_menuIndex);
            else
                playUrls({m_menuUrl}, 0);
        });
        m_trackMenu.setItemEnabled(play, !m_menuUrl.empty());
        const size_t show = m_trackMenu.addItem(tr("Show in Files"), [this] {
            if (!m_menuUrl.empty())
                m_app.showInFolder(m_menuUrl);
        });
        m_trackMenu.setItemEnabled(show, urls::isLocalFile(m_menuUrl));
        // addSubmenu gives no index; it sits right after Show in Files.
        const size_t addToRow = show + 1;
        Menu* addTo = m_trackMenu.addSubmenu(tr("Add to Playlist"));
        addTo->onAboutToShow = [this, addTo] { fillAddToPlaylistMenu(*addTo, {m_menuUrl}); };
        m_trackMenu.setItemEnabled(addToRow, !m_menuUrl.empty());
        const size_t info = m_trackMenu.addItem(tr("Media Info"), [this] { showTrackInfo(m_menuUrl); });
        m_trackMenu.setItemEnabled(info, !m_menuUrl.empty());
        if (!m_menuPlaylist.empty()) {
            m_trackMenu.addSeparator();
            m_trackMenu.addItem(tr("Remove from Playlist"), [this] {
                // Take out the slot that was clicked; if the file changed
                // since the press, fall back to the first match. Only write
                // when the track was really there: a playlist deleted since
                // the menu opened must not come back.
                std::vector<std::string> urls = m_app.savedPlaylists().urls(m_menuPlaylist);
                auto it = urls.end();
                if (m_menuPlaylistIndex > 0 && size_t(m_menuPlaylistIndex) <= urls.size()
                    && urls[size_t(m_menuPlaylistIndex) - 1] == m_menuUrl)
                    it = urls.begin() + m_menuPlaylistIndex - 1;
                else
                    it = std::find(urls.begin(), urls.end(), m_menuUrl);
                if (it != urls.end()) {
                    urls.erase(it);
                    m_app.savedPlaylists().save(m_menuPlaylist, urls);
                }
            });
        }
        // Queue management lives in the queue popup's menu alone.
        if (m_menuFromQueue) {
            m_trackMenu.addSeparator();
            const size_t remove = m_trackMenu.addItem(tr("Remove from Queue"), [this] {
                if (m_menuIndex >= 0)
                    m_app.playlist().remove(m_menuIndex);
            });
            m_trackMenu.setItemEnabled(remove, m_menuIndex >= 0);
        }
    };
    m_trackMenu.onClosed = [this] { updatePlayerBar(); };

    m_playlistMenu.onAboutToShow = [this] {
        m_playlistMenu.clear();
        const std::string& name = m_playlistMenuName;
        const bool playable = !m_app.savedPlaylists().urls(name).empty();
        const size_t play = m_playlistMenu.addItem(tr("Play"), [this, name] {
            const std::vector<std::string> urls = m_app.savedPlaylists().urls(name);
            if (!urls.empty())
                playUrls(urls, 0);
        });
        m_playlistMenu.setItemEnabled(play, playable);
        m_playlistMenu.addSeparator();
        m_playlistMenu.addItem(tr("Rename…"), [this, name] { renamePlaylist(name); });
        m_playlistMenu.addItem(tr("Delete"), [this, name] { deletePlaylist(name); });
    };

    // A collection's menu works on every url it holds: play them all, queue
    // them, or file them under a playlist in one go.
    m_collectionMenu.onAboutToShow = [this] {
        m_collectionMenu.clear();
        const bool playable = !m_menuUrls.empty();
        const size_t play = m_collectionMenu.addItem(tr("Play"), [this] { playUrls(m_menuUrls, 0); });
        m_collectionMenu.setItemEnabled(play, playable);
        m_collectionMenu.addSeparator();
        const size_t queue = m_collectionMenu.addItem(tr("Add to Queue"),
                                                      [this] { m_app.playlist().append(m_menuUrls); });
        m_collectionMenu.setItemEnabled(queue, playable);
        // addSubmenu gives no index; it sits right after Add to Queue.
        const size_t addToRow = queue + 1;
        Menu* addTo = m_collectionMenu.addSubmenu(tr("Add to Playlist"));
        addTo->onAboutToShow = [this, addTo] { fillAddToPlaylistMenu(*addTo, m_menuUrls); };
        m_collectionMenu.setItemEnabled(addToRow, playable);
    };
    m_collectionMenu.onClosed = [this] { updatePlayerBar(); };
}

void MainWindow::bindShortcuts()
{
    const auto bind = [this](uint32_t modifiers, uint32_t key, std::function<void()> action) {
        m_window.addShortcut(modifiers, key, action);
    };
    const auto letter = [](char c) { return key::letter(c); };

    for (const uint32_t key : {uint32_t(key::Space), letter('k')})
        bind(NoModifier, key, [this] { togglePause(); });
    bind(NoModifier, 0x1008ff31, [this] { m_player.setPaused(true); });
    bind(NoModifier, 0x1008ff15, [this] { m_player.setPaused(true); });
    bind(NoModifier, letter('n'), [this] { playNext(false); });
    bind(NoModifier, letter('b'), [this] { playPrevious(); });
    bind(NoModifier, key::Left, [this] {
        if (m_player.seekable())
            m_player.seekRelative(-5);
    });
    bind(ShiftModifier, key::Left, [this] {
        if (m_player.seekable())
            m_player.seekRelative(-30);
    });
    bind(NoModifier, key::Right, [this] {
        if (m_player.seekable())
            m_player.seekRelative(5);
    });
    bind(ShiftModifier, key::Right, [this] {
        if (m_player.seekable())
            m_player.seekRelative(30);
    });
    bind(NoModifier, key::Home, [this] { seekTo(0); });
    bind(NoModifier, key::Up, [this] { setVolume(m_app.settings().volume() + 5); });
    bind(NoModifier, key::Down, [this] { setVolume(m_app.settings().volume() - 5); });
    bind(NoModifier, letter('m'), [this] { toggleMute(); });
    bind(ControlModifier, letter('o'), [this] { openFiles(); });
    bind(ControlModifier, letter('l'), [this] { m_dialogs->openUrl(); });
    bind(ControlModifier, letter('s'), [this] { saveQueueAsPlaylist(); });
    bind(ControlModifier, letter(','), [this] { m_dialogs->preferences(); });
    bind(ControlModifier, letter('w'), [this] { close(); });
}

void MainWindow::bindMpris()
{
    MprisServer::Description description;
    description.identity = tr("Music Player");
    description.desktopEntry = "cutefish-music-player";
    description.supportedUriSchemes = {"file", "http", "https"};
    description.supportedMimeTypes = {"audio/mpeg", "audio/mp4", "audio/x-wav", "audio/flac", "audio/ogg",
                                      "audio/opus", "audio/aac", "audio/x-ms-wma", "audio/x-ape", "audio/x-wavpack"};
    description.canQuit = true;
    description.canRaise = true;
    description.hasTrackList = false;
    m_mpris = std::make_unique<MprisServer>(base::dbus::Connection::session(), "cutefish-music-player",
                                            description);
    m_mpris->setCanControl(true);
    m_mpris->setMinimumRate(0.5);
    m_mpris->setMaximumRate(2);
    m_subscriptions.push_back(m_mpris->playRequested.connect([this] {
        if (hasMedia() && (m_player.paused() || m_player.endReached()))
            m_player.setPaused(false);
    }));
    m_subscriptions.push_back(m_mpris->pauseRequested.connect([this] { m_player.setPaused(true); }));
    m_subscriptions.push_back(m_mpris->stopRequested.connect([this] { m_player.setPaused(true); }));
    m_subscriptions.push_back(m_mpris->nextRequested.connect([this] { playNext(false); }));
    m_subscriptions.push_back(m_mpris->previousRequested.connect([this] { playPrevious(); }));
    m_subscriptions.push_back(m_mpris->seekRequested.connect([this](int64_t offset) {
        m_player.seekRelative(double(offset) / 1e6);
        m_mpris->seeked(int64_t(std::lround(std::max(0.0, m_player.position() + double(offset) / 1e6) * 1e6)));
    }));
    m_subscriptions.push_back(m_mpris->setPositionRequested.connect([this](const std::string&, int64_t position) {
        m_player.seek(double(position) / 1e6, true);
        m_mpris->seeked(position);
    }));
    m_subscriptions.push_back(m_mpris->volumeRequested.connect(
            [this](double volume) { setVolume(int(std::lround(volume * 100))); }));
    m_subscriptions.push_back(m_mpris->rateRequested.connect([this](double rate) { m_player.setSpeed(rate); }));
    m_subscriptions.push_back(m_mpris->shuffleRequested.connect([this](bool shuffle) { setShuffle(shuffle); }));
    m_subscriptions.push_back(m_mpris->loopStatusRequested.connect([this](MprisServer::LoopStatus status) {
        m_app.playlist().setRepeatMode(status == MprisServer::LoopStatus::Playlist ? Playlist::RepeatMode::All
                                        : status == MprisServer::LoopStatus::Track ? Playlist::RepeatMode::One
                                                                                   : Playlist::RepeatMode::Off);
    }));
    m_subscriptions.push_back(m_mpris->openUriRequested.connect(
            [this](const std::string& uri) { m_app.openUrls({uri}); }));
    m_subscriptions.push_back(m_mpris->raiseRequested.connect([this] { m_app.activateWindow(); }));
    m_subscriptions.push_back(m_mpris->quitRequested.connect([this] { close(); }));
    updateMpris();
}
