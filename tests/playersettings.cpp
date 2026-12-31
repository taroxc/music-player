// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "playersettings.h"
#include "urls.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace
{
std::string tempFile(const char* name)
{
    return (fs::temp_directory_path() / name).string();
}
} // namespace

TEST(PlayerSettingsTest, Defaults)
{
    PlayerSettings settings(tempFile("mp-test-settings-defaults.conf"));
    EXPECT_EQ(settings.volume(), 100);
    EXPECT_FALSE(settings.muted());
    EXPECT_EQ(settings.repeatMode(), 0);
    EXPECT_FALSE(settings.shuffle());
    EXPECT_TRUE(settings.libraryFolders().empty());
    EXPECT_TRUE(settings.recentFiles().empty());
}

TEST(PlayerSettingsTest, ValuesPersistAcrossInstances)
{
    const std::string file = tempFile("mp-test-settings-persist.conf");
    fs::remove(file);
    {
        PlayerSettings settings(file);
        settings.setVolume(42);
        settings.setMuted(true);
        settings.setRepeatMode(2);
        settings.setShuffle(true);
        settings.setLastFolder("/music");
        settings.setLibraryFolders({"/music/a", "/music/b"});
    }
    PlayerSettings settings(file);
    // Volume is session-only: it deliberately starts at 100% every launch.
    EXPECT_EQ(settings.volume(), 100);
    EXPECT_TRUE(settings.muted());
    EXPECT_EQ(settings.repeatMode(), 2);
    EXPECT_TRUE(settings.shuffle());
    EXPECT_EQ(settings.lastFolder(), "/music");
    EXPECT_EQ(settings.libraryFolders(), (std::vector<std::string>{"/music/a", "/music/b"}));
    fs::remove(file);
}

TEST(PlayerSettingsTest, VolumeClamps)
{
    PlayerSettings settings(tempFile("mp-test-settings-clamp.conf"));
    settings.setVolume(-10);
    EXPECT_EQ(settings.volume(), 0);
    settings.setVolume(500);
    EXPECT_EQ(settings.volume(), 150);
}

TEST(PlayerSettingsTest, RecentFilesSkipMissing)
{
    const std::string file = tempFile("mp-test-settings-recent.conf");
    fs::remove(file);
    const fs::path real = fs::temp_directory_path() / "mp-test-recent-real.mp3";
    std::ofstream(real.string());
    {
        PlayerSettings settings(file);
        settings.addRecentFile(urls::fromLocalFile(real.string()));
        settings.addRecentFile("file:///does/not/exist.mp3");
    }
    PlayerSettings settings(file);
    const auto recent = settings.recentFiles();
    ASSERT_EQ(recent.size(), 1u);
    EXPECT_EQ(recent.front().name, "mp-test-recent-real.mp3");
    fs::remove(file);
    fs::remove(real);
}
