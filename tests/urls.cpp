// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "urls.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

TEST(UrlsTest, LocalFileRoundTrip)
{
    const std::string url = urls::fromLocalFile("/music/a b/song.mp3");
    EXPECT_TRUE(urls::isLocalFile(url));
    EXPECT_EQ(urls::toLocalFile(url), "/music/a b/song.mp3");
}

TEST(UrlsTest, RemoteIsNotLocal)
{
    EXPECT_FALSE(urls::isLocalFile("https://example.com/song.mp3"));
    EXPECT_EQ(urls::scheme("https://example.com/x"), "https");
    EXPECT_EQ(urls::host("https://example.com/x"), "example.com");
    EXPECT_EQ(urls::path("https://example.com/x/y.mp3"), "/x/y.mp3");
}

TEST(UrlsTest, FileNameAndDisplayString)
{
    EXPECT_EQ(urls::fileName("https://example.com/x/y.mp3?x=1"), "y.mp3");
    EXPECT_FALSE(urls::displayString("https://example.com/x").empty());
}

TEST(UrlsTest, FromUriList)
{
    const auto urls = urls::fromUriList("file:///a.mp3\nfile:///b.mp3\n\nhttps://example.com/c\n");
    EXPECT_EQ(urls.size(), 3u);
    EXPECT_EQ(urls[0], "file:///a.mp3");
}

TEST(UrlsTest, FromUserInputExistingFile)
{
    const fs::path dir = fs::temp_directory_path() / "mp-test-urls";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "song.mp3");

    // A name that exists under the working directory becomes its file url.
    const std::string file = urls::fromUserInput("song.mp3", dir.string());
    EXPECT_TRUE(urls::isLocalFile(file));
    EXPECT_EQ(urls::toLocalFile(file), (dir / "song.mp3").lexically_normal().string());

    const std::string remote = urls::fromUserInput("https://example.com/x.mp3", dir.string());
    EXPECT_EQ(remote, "https://example.com/x.mp3");

    fs::remove_all(dir);
}
