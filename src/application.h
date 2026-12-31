// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "durationprobe.h"
#include "library.h"
#include "libraryscanner.h"
#include "mediaprobe.h"
#include "playersettings.h"
#include "playlist.h"
#include "savedplaylists.h"
#include "sleepinhibitor.h"

#include "base/dbus.h"
#include "base/signal.h"

#include <memory>
#include <string>
#include <vector>

// What the window works with, and the D-Bus face of the running player
// (org.cutefish.MusicPlayer at /MusicPlayer): a second launch hands its files
// over through open().
class Application
{
public:
    static constexpr const char* kService = "org.cutefish.MusicPlayer";
    static constexpr const char* kPath = "/MusicPlayer";

    explicit Application(const std::string& settingsFile);

    Playlist& playlist() { return m_playlist; }
    PlayerSettings& settings() { return m_settings; }
    SleepInhibitor& inhibitor() { return *m_inhibitor; }
    LibraryScanner& scanner() { return m_scanner; }
    Library& library() { return m_library; }
    SavedPlaylists& savedPlaylists() { return m_savedPlaylists; }
    MediaProbe& mediaProbe() { return m_mediaProbe; }

    // Publishes the D-Bus object; done before the name is taken, so a second
    // launch that finds the name always finds someone to hand its files to.
    bool publish(cutefish::base::dbus::Connection* bus);

    // 1:05 or 1:02:05; hours are shown whenever reference reaches an hour,
    // so elapsed and total times keep the same shape.
    static std::string formatTime(double seconds, double reference = 0);
    static std::string formatBytes(int64_t bytes);
    // The name to show for a file: its title without the extension.
    static std::string displayName(const std::string& url);
    // A URL typed or pasted by the user, or empty if it is not one.
    static std::string urlFromInput(const std::string& text);
    // The clipboard's text when it is a URL to play, else empty.
    static std::string clipboardUrl(const std::string& clipboardText);
    void showInFolder(const std::string& url) const;

    // Local folders join the library; audio files and streams ask the window
    // to open them.
    void openUrls(const std::vector<std::string>& urls);
    // D-Bus: files, folders and URLs from another launch, as given on its
    // command line, with the activation token that launch was started with.
    void open(const std::vector<std::string>& arguments, const std::string& activationToken = {});
    void activateWindow();

    cutefish::base::Signal<const std::vector<std::string>&> openRequested;
    // The window comes forward, with an activation token from another
    // launch or an empty one.
    cutefish::base::Signal<const std::string&> activationRequested;

private:
    Playlist m_playlist;
    PlayerSettings m_settings;
    std::unique_ptr<SleepInhibitor> m_inhibitor;
    LibraryScanner m_scanner;
    Library m_library;
    SavedPlaylists m_savedPlaylists;
    DurationProbe m_durationProbe;
    MediaProbe m_mediaProbe;
    std::unique_ptr<cutefish::base::dbus::Object> m_object;
    cutefish::base::dbus::Connection* m_bus = nullptr;
    std::vector<cutefish::base::Subscription> m_subscriptions;
};
