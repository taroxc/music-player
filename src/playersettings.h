// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/signal.h"

#include <string>
#include <vector>

// The music player's preferences and recent files in music-player.conf.
class PlayerSettings
{
public:
    static constexpr int RecentCapacity = 20;

    struct RecentFile
    {
        std::string url;
        std::string name;
        // The folder of a local file, the host of a stream.
        std::string folder;
    };

    explicit PlayerSettings(std::string file);

    int volume() const { return m_volume; }
    void setVolume(int volume);
    bool muted() const { return m_muted; }
    void setMuted(bool muted);
    // A Playlist::RepeatMode.
    int repeatMode() const { return m_repeatMode; }
    void setRepeatMode(int mode);
    bool shuffle() const { return m_shuffle; }
    void setShuffle(bool shuffle);
    const std::vector<std::string>& libraryFolders() const { return m_libraryFolders; }
    void setLibraryFolders(const std::vector<std::string>& folders);
    // A local folder path.
    const std::string& lastFolder() const { return m_lastFolder; }
    void setLastFolder(const std::string& folder);
    // Most recent first; entries that no longer exist on disk are left out.
    std::vector<RecentFile> recentFiles() const;

    void addRecentFile(const std::string& url);
    void removeRecentFile(const std::string& url);
    void clearRecentFiles();

    cutefish::base::Signal<> volumeChanged;
    cutefish::base::Signal<> mutedChanged;
    cutefish::base::Signal<> repeatModeChanged;
    cutefish::base::Signal<> shuffleChanged;
    cutefish::base::Signal<> libraryFoldersChanged;
    cutefish::base::Signal<> lastFolderChanged;
    cutefish::base::Signal<> recentFilesChanged;

private:
    template<typename T>
    void write(const std::string& key, const T& value);

    std::string m_file;
    int m_volume = 100;
    bool m_muted = false;
    int m_repeatMode = 0;
    bool m_shuffle = false;
    std::vector<std::string> m_libraryFolders;
    std::string m_lastFolder;
    std::vector<std::string> m_recent;
};
