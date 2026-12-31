// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "mediaprobe.h"

#include "mediainfo.h"
#include "mpvwait.h"
#include "urls.h"

#include <mpv/client.h>

#include <chrono>
#include <clocale>

using namespace cutefish;

MediaProbe::MediaProbe()
{
    if (base::EventLoop* loop = base::EventLoop::current())
        m_loop = loop->handle();
    m_weak = m_weakFactory.getWeakPtr();
}

MediaProbe::~MediaProbe()
{
    {
        std::lock_guard lock(m_mutex);
        m_stopping = true;
        if (m_activeMpv)
            mpv_wakeup(m_activeMpv);
    }
    m_wake.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

void MediaProbe::probe(const std::string& url)
{
    bool failed = false;
    {
        std::lock_guard lock(m_mutex);
        m_url = url;
        m_pending = true;
        failed = m_failed;
    }
    m_wake.notify_all();
    if (!m_thread.joinable() && !failed) {
        // mpv needs the C locale for numbers, and the probe may come before
        // the player.
        std::setlocale(LC_NUMERIC, "C");
        m_thread = std::thread([this] { run(); });
    }
}

void MediaProbe::run()
{
    mpv_handle* mpv = mpv_create();
    const auto fail = [this] {
        std::lock_guard lock(m_mutex);
        m_failed = true;
    };
    if (!mpv)
        return fail();
    const auto setOption = [mpv](const char* name, const char* value) {
        mpv_set_option_string(mpv, name, value);
    };
    // The same silent setup as the duration probe: tracks stay selected so
    // the file counts as loaded, and the null outputs skip the decoding.
    setOption("vo", "null");
    setOption("ao", "null");
    setOption("sid", "no");
    setOption("hwdec", "no");
    setOption("vd-lavc-skipframe", "all");
    setOption("vd-lavc-skipidct", "all");
    setOption("pause", "yes");
    setOption("idle", "yes");
    setOption("cache", "no");
    setOption("osd-level", "0");
    setOption("load-scripts", "no");
    setOption("ytdl", "no");
    if (mpv_initialize(mpv) < 0) {
        mpv_terminate_destroy(mpv);
        return fail();
    }
    {
        std::lock_guard lock(m_mutex);
        m_activeMpv = mpv;
    }

    const auto stopping = [this] {
        std::lock_guard lock(m_mutex);
        return m_stopping;
    };

    for (;;) {
        std::string url;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [this] { return m_stopping || m_pending; });
            if (m_stopping)
                break;
            url = std::move(m_url);
            m_pending = false;
        }

        MpvNode::Map info;
        // Streams have no local path; mpv takes their URL as it is.
        const std::string path = urls::isLocalFile(url) ? urls::toLocalFile(url) : url;
        const char* load[] = {"loadfile", path.c_str(), nullptr};
        if (!path.empty() && mpv_command(mpv, load) >= 0) {
            bool ended = false;
            using Clock = std::chrono::steady_clock;
            const Clock::time_point deadline = Clock::now() + std::chrono::seconds(5);
            while (Clock::now() < deadline && !stopping()) {
                const double left = std::chrono::duration<double>(deadline - Clock::now()).count();
                const mpv_event_id event = mpv_wait_event(mpv, left)->event_id;
                if (event == MPV_EVENT_FILE_LOADED) {
                    info = mediaInfoProperties(mpv);
                    break;
                }
                if (event == MPV_EVENT_END_FILE) {
                    ended = true;
                    break;
                }
            }
            // The next loadfile would otherwise see this file's end first.
            const char* stop[] = {"stop", nullptr};
            if (!ended && mpv_command(mpv, stop) >= 0)
                waitForMpvEvent(mpv, MPV_EVENT_END_FILE, 2000, stopping);
        }
        if (stopping())
            break;
        m_loop.post([weak = m_weak, url, info] {
            if (weak)
                weak->found.emit(url, info);
        });
    }

    {
        std::lock_guard lock(m_mutex);
        m_activeMpv = nullptr;
    }
    mpv_terminate_destroy(mpv);
}
