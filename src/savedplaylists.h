// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/signal.h"

#include <string>
#include <vector>

// The user's saved playlists: one M3U file per playlist in a directory,
// named after it. A playlist's name is its file's base name.
class SavedPlaylists
{
public:
    struct Playlist
    {
        std::string name;
        std::vector<std::string> urls;
    };

    // The directory holding the .m3u files; created on the first save.
    explicit SavedPlaylists(std::string directory);

    // By name, in the user's collating order.
    std::vector<Playlist> playlists() const;
    // The urls of one playlist; empty when there is none by that name.
    std::vector<std::string> urls(const std::string& name) const;

    // Writes name.m3u, replacing it when it exists. False when the name is
    // not a valid one or the write fails.
    bool save(const std::string& name, const std::vector<std::string>& urls);
    bool remove(const std::string& name);
    // Renames the file; false when either name is invalid or the target is
    // taken.
    bool rename(const std::string& from, const std::string& to);

    // What a playlist may be called: not empty, no characters a file name
    // or a line of text cannot hold, not "." or "..".
    static bool validName(const std::string& name);

    cutefish::base::Signal<> changed;

private:
    static std::string fileName(const std::string& name);
    static std::string read(const std::string& path);
    // One playlist file's contents as urls; entries without a scheme are
    // taken relative to the file's directory.
    std::vector<std::string> parse(const std::string& path, const std::string& text) const;

    std::string m_directory;
};
