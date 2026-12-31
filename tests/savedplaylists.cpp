// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "savedplaylists.h"
#include "urls.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>

namespace fs = std::filesystem;

namespace
{
class SavedPlaylistsTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_dir = fs::temp_directory_path() / "mp-test-playlists";
        fs::remove_all(m_dir);
        fs::create_directories(m_dir);
        m_playlists = std::make_unique<SavedPlaylists>(m_dir.string());
    }

    void TearDown() override
    {
        m_playlists.reset();
        fs::remove_all(m_dir);
    }

    fs::path m_dir;
    std::unique_ptr<SavedPlaylists> m_playlists;

    // Entries are stored as plain names and come back as file urls in the
    // playlist directory.
    std::vector<std::string> files(std::initializer_list<const char*> names)
    {
        std::vector<std::string> urls;
        for (const char* name : names)
            urls.push_back(urls::fromLocalFile((m_dir / name).string()));
        return urls;
    }
};
} // namespace

TEST_F(SavedPlaylistsTest, SaveLoadRoundTrip)
{
    ASSERT_TRUE(m_playlists->save("Mix", {"a.mp3", "b.mp3"}));
    const auto playlists = m_playlists->playlists();
    ASSERT_EQ(playlists.size(), 1u);
    EXPECT_EQ(playlists.front().name, "Mix");
    EXPECT_EQ(m_playlists->urls("Mix"), files({"a.mp3", "b.mp3"}));
}

TEST_F(SavedPlaylistsTest, SaveOverwrites)
{
    m_playlists->save("Mix", {"a"});
    m_playlists->save("Mix", {"b", "c"});
    EXPECT_EQ(m_playlists->urls("Mix"), files({"b", "c"}));
    EXPECT_EQ(m_playlists->playlists().size(), 1u);
}

TEST_F(SavedPlaylistsTest, RemoveAndRename)
{
    m_playlists->save("Old", {"a"});
    ASSERT_TRUE(m_playlists->rename("Old", "New"));
    EXPECT_TRUE(m_playlists->urls("Old").empty());
    EXPECT_EQ(m_playlists->urls("New"), files({"a"}));
    ASSERT_TRUE(m_playlists->remove("New"));
    EXPECT_TRUE(m_playlists->playlists().empty());
}

TEST_F(SavedPlaylistsTest, UnknownNameIsEmpty)
{
    EXPECT_TRUE(m_playlists->urls("Nope").empty());
}

TEST_F(SavedPlaylistsTest, ValidName)
{
    EXPECT_TRUE(SavedPlaylists::validName("My Mix 2024"));
    EXPECT_FALSE(SavedPlaylists::validName(""));
    EXPECT_FALSE(SavedPlaylists::validName("a/b"));
}
