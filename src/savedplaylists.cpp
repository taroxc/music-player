// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "savedplaylists.h"

#include "base/collator.h"
#include "base/strings.h"
#include "urls.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;
namespace strings = cutefish::base::strings;

SavedPlaylists::SavedPlaylists(std::string directory)
    : m_directory(std::move(directory))
{
}

std::vector<SavedPlaylists::Playlist> SavedPlaylists::playlists() const
{
    std::vector<Playlist> result;
    std::error_code error;
    if (!fs::is_directory(m_directory, error))
        return result;
    for (const fs::directory_entry& entry : fs::directory_iterator(m_directory, error)) {
        if (!entry.is_regular_file(error))
            continue;
        const std::string name = entry.path().stem().string();
        if (entry.path().extension() != ".m3u" || name.empty())
            continue;
        Playlist playlist;
        playlist.name = name;
        playlist.urls = parse(entry.path().string(), read(entry.path().string()));
        result.push_back(std::move(playlist));
    }
    cutefish::base::Collator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitive(false);
    collator.setIgnorePunctuation(true);
    std::sort(result.begin(), result.end(),
              [&collator](const Playlist& a, const Playlist& b) { return collator.compare(a.name, b.name) < 0; });
    return result;
}

std::vector<std::string> SavedPlaylists::urls(const std::string& name) const
{
    const std::string path = fs::path(m_directory) / fileName(name);
    std::error_code error;
    if (!fs::is_regular_file(path, error))
        return {};
    return parse(path, read(path));
}

bool SavedPlaylists::save(const std::string& name, const std::vector<std::string>& urls)
{
    if (!validName(name))
        return false;
    std::error_code error;
    fs::create_directories(m_directory, error);
    if (error)
        return false;
    const fs::path path = fs::path(m_directory) / fileName(name);
    {
        // The stream must close before changed.emit(): listeners re-read the
        // file, and ios::trunc has already emptied it while the new lines
        // still sit in the buffer.
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out)
            return false;
        out << "#EXTM3U\n";
        for (const std::string& url : urls)
            out << url << '\n';
        if (!out)
            return false;
    }
    changed.emit();
    return true;
}

bool SavedPlaylists::remove(const std::string& name)
{
    if (!validName(name))
        return false;
    std::error_code error;
    const bool removed = fs::remove(fs::path(m_directory) / fileName(name), error);
    if (removed)
        changed.emit();
    return removed && !error;
}

bool SavedPlaylists::rename(const std::string& from, const std::string& to)
{
    if (!validName(from) || !validName(to) || from == to)
        return false;
    const fs::path source = fs::path(m_directory) / fileName(from);
    const fs::path target = fs::path(m_directory) / fileName(to);
    std::error_code error;
    if (!fs::is_regular_file(source, error) || fs::exists(target, error))
        return false;
    fs::rename(source, target, error);
    if (error)
        return false;
    changed.emit();
    return true;
}

bool SavedPlaylists::validName(const std::string& name)
{
    if (name.empty() || name == "." || name == "..")
        return false;
    return std::none_of(name.begin(), name.end(), [](char c) {
        return c == '/' || c == '\\' || c == '\0' || c == '\n' || c == '\r';
    });
}

std::string SavedPlaylists::fileName(const std::string& name)
{
    return name + ".m3u";
}

std::string SavedPlaylists::read(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return {};
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::vector<std::string> SavedPlaylists::parse(const std::string& path, const std::string& text) const
{
    std::vector<std::string> urls;
    std::string line;
    size_t position = 0;
    const std::string directory = fs::path(path).parent_path().string();
    while (position <= text.size()) {
        const size_t end = text.find('\n', position);
        line = text.substr(position, end == std::string::npos ? end : end - position);
        position = end == std::string::npos ? text.size() + 1 : end + 1;
        line = std::string(strings::trimmed(line));
        if (line.empty() || line.front() == '#')
            continue;
        // A line with a scheme is already a URL; anything else is a path,
        // relative to the playlist's own directory when it is not absolute.
        const auto parts = urls::parse(line);
        if (parts && !parts->scheme.empty()) {
            urls.push_back(line);
            continue;
        }
        fs::path local = fs::path(line);
        if (local.is_relative())
            local = fs::path(directory) / local;
        urls.push_back(urls::fromLocalFile(local.lexically_normal().string()));
        if (position > text.size())
            break;
    }
    return urls;
}
