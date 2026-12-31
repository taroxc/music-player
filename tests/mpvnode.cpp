// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "mpvnode.h"

#include <gtest/gtest.h>

#include <mpv/client.h>

TEST(MpvNodeTest, ScalarConversions)
{
    EXPECT_TRUE(MpvNode().isNone());
    EXPECT_TRUE(MpvNode(true).toBool());
    EXPECT_EQ(MpvNode(42).toInt(), 42);
    EXPECT_DOUBLE_EQ(MpvNode(1.5).toDouble(), 1.5);
    EXPECT_EQ(MpvNode("hello").toString(), "hello");
    // Numbers convert into one another.
    EXPECT_DOUBLE_EQ(MpvNode(42).toDouble(), 42.0);
    EXPECT_EQ(MpvNode(4.9).toInt(), 4);
}

TEST(MpvNodeTest, MapLookup)
{
    const MpvNode::Map map{{"a", MpvNode(1)}, {"b", MpvNode("x")}};
    const MpvNode root(map);
    EXPECT_EQ(root["a"].toInt(), 1);
    EXPECT_EQ(root["b"].toString(), "x");
    EXPECT_TRUE(root["missing"].isNone());
}

TEST(MpvNodeTest, FillFromRoundTrip)
{
    const MpvNode::Map original{{"count", MpvNode(3)},
                                {"name", MpvNode("mix")},
                                {"tags", MpvNode(MpvNode::List{MpvNode("a"), MpvNode("b")})}};
    const MpvNode value{MpvNode::Map(original)};

    mpv_node node{};
    value.fill(&node);
    const MpvNode back = MpvNode::from(&node);
    MpvNode::release(&node);

    EXPECT_EQ(back, value);
    EXPECT_EQ(back.map().size(), original.size());
}
