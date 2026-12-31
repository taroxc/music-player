// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "mediainfo.h"

#include <mpv/client.h>

#include <algorithm>
#include <string>

// An attached picture — album art — is a video track to mpv; the dialog's
// Video section is only for real video. Without a readable track list the
// codec's presence decides, as before.
static bool hasRealVideo(mpv_handle* mpv)
{
    mpv_node node;
    if (mpv_get_property(mpv, "track-list", MPV_FORMAT_NODE, &node) < 0)
        return true;
    const MpvNode tracks = MpvNode::from(&node);
    mpv_free_node_contents(&node);
    if (!tracks.isList())
        return true;
    for (const MpvNode& track : tracks.list()) {
        if (track["type"].toString() != "video")
            continue;
        if (!track["albumart"].toBool())
            return true;
    }
    return false;
}

MpvNode::Map mediaInfoProperties(mpv_handle* mpv)
{
    MpvNode::Map info;
    static const char* const names[] = {
        "path", "file-format", "file-size", "duration", "width", "height", "container-fps",
        "video-codec", "video-bitrate", "audio-codec-name", "audio-bitrate",
        "audio-params/samplerate", "audio-params/channel-count",
    };
    for (const char* name : names) {
        mpv_node node;
        if (mpv_get_property(mpv, name, MPV_FORMAT_NODE, &node) < 0)
            continue;
        info.emplace_back(name, MpvNode::from(&node));
        mpv_free_node_contents(&node);
    }
    const bool hasVideo = std::any_of(info.begin(), info.end(), [](const auto& entry) {
        return entry.first == "video-codec";
    });
    if (hasVideo && !hasRealVideo(mpv)) {
        static const char* const videoKeys[] = {"width", "height", "container-fps",
                                                "video-codec", "video-bitrate"};
        info.erase(std::remove_if(info.begin(), info.end(), [](const auto& entry) {
                       return std::find(std::begin(videoKeys), std::end(videoKeys), entry.first)
                              != std::end(videoKeys);
                   }),
                   info.end());
    }
    return info;
}
