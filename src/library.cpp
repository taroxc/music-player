// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "library.h"
#include "libraryscanner.h"
#include "playersettings.h"

#include "base/collator.h"
#include "base/strings.h"

#include <algorithm>
#include <filesystem>
#include <limits>

using namespace cutefish;
namespace fs = std::filesystem;
namespace strings = base::strings;

Library::Library(PlayerSettings& settings, LibraryScanner& scanner)
    : m_settings(settings)
    , m_scanner(scanner)
    , m_folders(settings.libraryFolders())
{
    m_subscriptions.push_back(m_scanner.scanned.connect([this](const TrackInfo& track) {
        const auto found = m_index.find(track.url);
        if (found != m_index.end())
            m_tracks[found->second] = track;
        else {
            m_index.emplace(track.url, m_tracks.size());
            m_tracks.push_back(track);
        }
    }));
    m_subscriptions.push_back(m_scanner.finished.connect([this] {
        setScanning(false);
        sortTracks();
        tracksChanged.emit();
    }));
    m_subscriptions.push_back(m_scanner.started.connect([this] { setScanning(true); }));
    // Folders saved from last time are scanned again on startup.
    if (!m_folders.empty())
        rescan();
}

const TrackInfo* Library::track(const std::string& url) const
{
    const auto found = m_index.find(url);
    return found == m_index.end() ? nullptr : &m_tracks[found->second];
}

void Library::addFolder(const std::string& folder)
{
    std::error_code error;
    const fs::path path = fs::absolute(folder, error).lexically_normal();
    if (error || !fs::is_directory(path, error))
        return;
    const std::string normalized = path.string();
    if (std::find(m_folders.begin(), m_folders.end(), normalized) != m_folders.end())
        return;
    m_folders.push_back(normalized);
    m_settings.setLibraryFolders(m_folders);
    rescan();
}

void Library::removeFolder(const std::string& folder)
{
    const auto it = std::find(m_folders.begin(), m_folders.end(), folder);
    if (it == m_folders.end())
        return;
    m_folders.erase(it);
    m_settings.setLibraryFolders(m_folders);
    rescan();
}

void Library::rescan()
{
    m_tracks.clear();
    m_index.clear();
    m_scanner.scan(m_folders);
}

void Library::setTracks(std::vector<TrackInfo> tracks)
{
    m_tracks = std::move(tracks);
    sortTracks();
    tracksChanged.emit();
}

void Library::setScanning(bool scanning)
{
    if (m_scanning == scanning)
        return;
    m_scanning = scanning;
    scanningChanged.emit(scanning);
}

namespace {

// A disc or track position for sorting; unnumbered sorts last.
int orderKey(int number)
{
    return number > 0 ? number : std::numeric_limits<int>::max();
}

} // namespace

void Library::sortTracks()
{
    base::Collator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitive(false);
    collator.setIgnorePunctuation(true);
    std::sort(m_tracks.begin(), m_tracks.end(), [&collator](const TrackInfo& a, const TrackInfo& b) {
        const int artist = collator.compare(a.artist, b.artist);
        if (artist != 0)
            return artist < 0;
        const int album = collator.compare(a.album, b.album);
        if (album != 0)
            return album < 0;
        // Unnumbered tracks sort after the numbered ones of the same album.
        const int disc = orderKey(a.discNumber) - orderKey(b.discNumber);
        if (disc != 0)
            return disc < 0;
        const int track = orderKey(a.trackNumber) - orderKey(b.trackNumber);
        if (track != 0)
            return track < 0;
        const int title = collator.compare(a.title, b.title);
        return title != 0 ? title < 0 : collator.compare(a.url, b.url) < 0;
    });
    m_index.clear();
    for (size_t i = 0; i < m_tracks.size(); ++i)
        m_index.emplace(m_tracks[i].url, i);
}
