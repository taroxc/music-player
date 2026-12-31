// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "playlist.h"
#include "urls.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

TEST(PlaylistTest, OpenSetsCurrentToFirst)
{
    Playlist playlist;
    playlist.open({"a.mp3", "b.mp3", "c.mp3"}, false);
    EXPECT_EQ(playlist.count(), 3);
    EXPECT_EQ(playlist.currentIndex(), 0);
    EXPECT_EQ(playlist.currentUrl(), "a.mp3");
}

TEST(PlaylistTest, OpenDeduplicates)
{
    Playlist playlist;
    playlist.open({"a.mp3", "a.mp3", "b.mp3"}, false);
    EXPECT_EQ(playlist.count(), 2);
}

TEST(PlaylistTest, NextAndPreviousFollowRepeatMode)
{
    Playlist playlist;
    playlist.open({"a", "b", "c"}, false);

    EXPECT_FALSE(playlist.previous());
    ASSERT_TRUE(playlist.next());
    EXPECT_EQ(playlist.currentIndex(), 1);
    ASSERT_TRUE(playlist.next());
    EXPECT_EQ(playlist.currentIndex(), 2);
    EXPECT_FALSE(playlist.next());

    playlist.setRepeatMode(Playlist::RepeatMode::All);
    ASSERT_TRUE(playlist.next());
    EXPECT_EQ(playlist.currentIndex(), 0);
    ASSERT_TRUE(playlist.previous());
    EXPECT_EQ(playlist.currentIndex(), 2);
}

TEST(PlaylistTest, RepeatOneReplaysCurrentOnAutomatic)
{
    Playlist playlist;
    playlist.open({"a", "b"}, false);
    playlist.setRepeatMode(Playlist::RepeatMode::One);
    ASSERT_TRUE(playlist.next());
    EXPECT_EQ(playlist.currentIndex(), 1);
    ASSERT_TRUE(playlist.next(true));
    EXPECT_EQ(playlist.currentIndex(), 1);
}

TEST(PlaylistTest, ManualNextIgnoresRepeatOne)
{
    Playlist playlist;
    playlist.open({"a", "b", "c"}, false);
    playlist.setRepeatMode(Playlist::RepeatMode::One);
    ASSERT_TRUE(playlist.next());
    ASSERT_TRUE(playlist.next(false));
    EXPECT_EQ(playlist.currentIndex(), 2);
}

TEST(PlaylistTest, AppendRemoveMoveClear)
{
    Playlist playlist;
    playlist.open({"a", "b", "c"}, false);
    playlist.append({"d", "a"});
    EXPECT_EQ(playlist.count(), 4);
    EXPECT_EQ(playlist.url(3), "d");

    playlist.remove(1);
    EXPECT_EQ(playlist.urls(), (std::vector<std::string>{"a", "c", "d"}));
    EXPECT_EQ(playlist.currentIndex(), 0);

    playlist.move(0, 2);
    EXPECT_EQ(playlist.urls(), (std::vector<std::string>{"c", "d", "a"}));

    playlist.clear();
    EXPECT_EQ(playlist.count(), 0);
    EXPECT_EQ(playlist.currentIndex(), -1);
    EXPECT_TRUE(playlist.currentUrl().empty());
}

TEST(PlaylistTest, CurrentIndexSurvivesReorder)
{
    Playlist playlist;
    playlist.open({"a", "b", "c"}, false);
    playlist.setCurrentIndex(1);
    playlist.move(0, 2);
    // "b" slid from index 1 to 0; the current url must not change.
    EXPECT_EQ(playlist.currentUrl(), "b");
    EXPECT_EQ(playlist.currentIndex(), 0);
}

TEST(PlaylistTest, DurationsArePerUrl)
{
    Playlist playlist;
    playlist.open({"a", "b"}, false);
    EXPECT_EQ(playlist.unprobed().size(), 2u);
    playlist.setDuration("a", 12.5);
    EXPECT_DOUBLE_EQ(playlist.duration(0), 12.5);
    EXPECT_EQ(playlist.duration(1), 0);
    // The map is kept per url across queues.
    playlist.open({"a"}, false);
    EXPECT_DOUBLE_EQ(playlist.duration(0), 12.5);
}

TEST(PlaylistTest, IsMediaFileBySuffix)
{
    EXPECT_TRUE(Playlist::isMediaFile("song.flac"));
    EXPECT_TRUE(Playlist::isMediaFile("song.ogg"));
    EXPECT_TRUE(Playlist::isMediaFile("song.mp3"));
    EXPECT_FALSE(Playlist::isMediaFile("notes.txt"));
    EXPECT_FALSE(Playlist::isMediaFile("cover.png"));
}

TEST(PlaylistTest, TitleForPrefersFileName)
{
    EXPECT_EQ(Playlist::titleFor(urls::fromLocalFile("/music/artist/album/song.mp3")), "song.mp3");
    EXPECT_EQ(Playlist::titleFor("https://example.com/stream"), "stream");
}

TEST(PlaylistTest, FolderMediaListsOnlyMedia)
{
    const fs::path dir = fs::temp_directory_path() / "mp-test-playlist";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "b.mp3");
    std::ofstream(dir / "a.flac");
    std::ofstream(dir / "notes.txt");

    const std::vector<std::string> media = Playlist::folderMedia((dir / "song.mp3").string());
    ASSERT_EQ(media.size(), 2u);
    EXPECT_TRUE(urls::isLocalFile(media[0]));
    EXPECT_TRUE(urls::isLocalFile(media[1]));
    // Sorted by name: a.flac before b.mp3, notes.txt excluded.
    EXPECT_TRUE(urls::toLocalFile(media[0]).ends_with("a.flac"));
    EXPECT_TRUE(urls::toLocalFile(media[1]).ends_with("b.mp3"));

    fs::remove_all(dir);
}
