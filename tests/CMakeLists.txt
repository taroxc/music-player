# SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
# SPDX-License-Identifier: BSD-3-Clause

find_package(GTest REQUIRED)

add_executable(player-tests
    application.cpp
    mpvnode.cpp
    playlist.cpp
    playersettings.cpp
    savedplaylists.cpp
    urls.cpp)
target_link_libraries(player-tests PRIVATE player-backend GTest::gtest_main)

add_test(NAME player-tests COMMAND player-tests)
