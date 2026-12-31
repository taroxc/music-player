// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "playersettings.h"
#include "urls.h"

#include "base/settings.h"

#include <algorithm>
#include <filesystem>

using namespace cutefish;
namespace fs = std::filesystem;

static const std::string kRecentKey = "Recent/Files";

static std::string playerKey(const char* name)
{
    return std::string("Player/") + name;
}

PlayerSettings::PlayerSettings(std::string file)
    : m_file(std::move(file))
{
    const base::Settings settings(m_file);
    // Volume starts at 100% every launch: the system volume is the user's.
    m_muted = settings.boolValue(playerKey("Muted"), false);
    m_repeatMode = int(std::clamp<int64_t>(settings.intValue(playerKey("RepeatMode"), 0), 0, 2));
    m_shuffle = settings.boolValue(playerKey("Shuffle"), false);
    m_libraryFolders = settings.stringListValue(playerKey("LibraryFolders"));
    m_lastFolder = settings.stringValue(playerKey("LastFolder"));
    m_recent = settings.stringListValue(kRecentKey);
}

template<typename T>
void PlayerSettings::write(const std::string& key, const T& value)
{
    base::Settings settings(m_file);
    settings.setValue(key, value);
}

void PlayerSettings::setVolume(int volume)
{
    volume = std::clamp(volume, 0, 150);
    if (m_volume == volume)
        return;
    m_volume = volume;
    volumeChanged.emit();
}

void PlayerSettings::setMuted(bool muted)
{
    if (m_muted == muted)
        return;
    m_muted = muted;
    write(playerKey("Muted"), muted);
    mutedChanged.emit();
}

void PlayerSettings::setRepeatMode(int mode)
{
    mode = std::clamp(mode, 0, 2);
    if (m_repeatMode == mode)
        return;
    m_repeatMode = mode;
    write(playerKey("RepeatMode"), mode);
    repeatModeChanged.emit();
}

void PlayerSettings::setShuffle(bool shuffle)
{
    if (m_shuffle == shuffle)
        return;
    m_shuffle = shuffle;
    write(playerKey("Shuffle"), shuffle);
    shuffleChanged.emit();
}

void PlayerSettings::setLibraryFolders(const std::vector<std::string>& folders)
{
    if (m_libraryFolders == folders)
        return;
    m_libraryFolders = folders;
    write(playerKey("LibraryFolders"), folders);
    libraryFoldersChanged.emit();
}

void PlayerSettings::setLastFolder(const std::string& folder)
{
    if (m_lastFolder == folder)
        return;
    m_lastFolder = folder;
    write(playerKey("LastFolder"), std::string_view(folder));
    lastFolderChanged.emit();
}

std::vector<PlayerSettings::RecentFile> PlayerSettings::recentFiles() const
{
    std::vector<RecentFile> files;
    for (const std::string& url : m_recent) {
        RecentFile file;
        file.url = url;
        if (urls::isLocalFile(url)) {
            const fs::path path(urls::toLocalFile(url));
            std::error_code error;
            if (!fs::exists(path, error))
                continue;
            file.name = path.filename().string();
            file.folder = path.parent_path().string();
        } else {
            file.name = urls::displayString(url);
            file.folder = urls::host(url);
        }
        files.push_back(std::move(file));
    }
    return files;
}

void PlayerSettings::addRecentFile(const std::string& url)
{
    if (url.empty())
        return;
    if (!m_recent.empty() && m_recent.front() == url)
        return;
    std::erase(m_recent, url);
    m_recent.insert(m_recent.begin(), url);
    if (m_recent.size() > size_t(RecentCapacity))
        m_recent.resize(size_t(RecentCapacity));
    write(kRecentKey, m_recent);
    recentFilesChanged.emit();
}

void PlayerSettings::removeRecentFile(const std::string& url)
{
    if (std::erase(m_recent, url) == 0)
        return;
    write(kRecentKey, m_recent);
    recentFilesChanged.emit();
}

void PlayerSettings::clearRecentFiles()
{
    if (m_recent.empty())
        return;
    m_recent.clear();
    write(kRecentKey, m_recent);
    recentFilesChanged.emit();
}
