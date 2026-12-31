// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/event_loop.h"
#include "base/signal.h"
#include "base/weak_ptr.h"
#include "mpvnode.h"

#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

struct mpv_handle;

// Reads one file's media info with a silent mpv on a thread of its own,
// stopping the file as soon as it has loaded. One request at a time: a new
// probe replaces one still waiting.
class MediaProbe
{
public:
    MediaProbe();
    ~MediaProbe();

    MediaProbe(const MediaProbe&) = delete;
    MediaProbe& operator=(const MediaProbe&) = delete;

    void probe(const std::string& url);

    // The info may be partial or empty when the file could not be opened.
    cutefish::base::Signal<const std::string&, const MpvNode::Map&> found;

private:
    void run();

    cutefish::base::LoopHandle m_loop;
    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    // Guarded by m_mutex.
    bool m_stopping = false;
    // mpv could not start; the thread is not started again.
    bool m_failed = false;
    bool m_pending = false;
    std::string m_url;
    mpv_handle* m_activeMpv = nullptr;

    cutefish::base::WeakPtr<MediaProbe> m_weak;
    cutefish::base::WeakPtrFactory<MediaProbe> m_weakFactory{this};
};
