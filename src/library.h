// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/signal.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

class LibraryScanner;
class PlayerSettings;

struct TrackInfo
{
    // A URL, as the player and playlists use.
    std::string url;
    std::string title;
    std::string artist;
    std::string album;
    std::string genre;
    // Disc and track position; 0 when the file does not say.
    int discNumber = 0;
    int trackNumber = 0;
    // A local PNG path, empty when the file has no usable cover.
    std::string cover;
    // Seconds.
    double duration = 0;
};

// The music library: the folders added to it, and the tracks scanned from
// them. Scanning runs on LibraryScanner's thread; tracksChanged arrives when
// a scan completes.
class Library
{
public:
    Library(PlayerSettings& settings, LibraryScanner& scanner);

    const std::vector<TrackInfo>& tracks() const { return m_tracks; }
    const TrackInfo* track(const std::string& url) const;
    const std::vector<std::string>& folders() const { return m_folders; }
    bool isScanning() const { return m_scanning; }

    // Adds a local folder to the library and scans again.
    void addFolder(const std::string& folder);
    void removeFolder(const std::string& folder);
    void rescan();
    // For tests and restored state.
    void setTracks(std::vector<TrackInfo> tracks);

    cutefish::base::Signal<> tracksChanged;
    cutefish::base::Signal<bool> scanningChanged;

private:
    void sortTracks();
    void setScanning(bool scanning);

    PlayerSettings& m_settings;
    LibraryScanner& m_scanner;
    std::vector<std::string> m_folders;
    std::vector<TrackInfo> m_tracks;
    std::unordered_map<std::string, size_t> m_index;
    bool m_scanning = false;
    std::vector<cutefish::base::Subscription> m_subscriptions;
};
