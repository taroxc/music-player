// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "application.h"

#include <gtest/gtest.h>

TEST(ApplicationTest, FormatTime)
{
    EXPECT_EQ(Application::formatTime(0), "0:00");
    EXPECT_EQ(Application::formatTime(65), "1:05");
    EXPECT_EQ(Application::formatTime(65.9), "1:05");
    EXPECT_EQ(Application::formatTime(3661), "1:01:01");
    // An hour-long reference keeps shorter times in hours too.
    EXPECT_EQ(Application::formatTime(65, 4000), "0:01:05");
    EXPECT_EQ(Application::formatTime(-3), "0:00");
}

TEST(ApplicationTest, FormatBytes)
{
    EXPECT_FALSE(Application::formatBytes(0).empty());
    EXPECT_FALSE(Application::formatBytes(1024).empty());
}

TEST(ApplicationTest, DisplayName)
{
    EXPECT_EQ(Application::displayName("file:///music/song.mp3"), "song");
    EXPECT_EQ(Application::displayName("https://example.com/x/y.z"), "y");
}

TEST(ApplicationTest, UrlFromInput)
{
    EXPECT_EQ(Application::urlFromInput("https://example.com/x.mp3"), "https://example.com/x.mp3");
    EXPECT_TRUE(Application::urlFromInput("").empty());
    EXPECT_TRUE(Application::urlFromInput("not a url at all").empty());
}

TEST(ApplicationTest, ClipboardUrl)
{
    EXPECT_EQ(Application::clipboardUrl("https://example.com/x.mp3"), "https://example.com/x.mp3");
    EXPECT_TRUE(Application::clipboardUrl("just some text").empty());
}
