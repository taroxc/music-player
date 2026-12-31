// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/event_loop.h"
#include "base/signal.h"
#include "base/weak_ptr.h"

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Reads tags, lengths and embedded covers for local music files on a thread
// of its own, so scanning a library never blocks the window.
class LibraryScanner
{
public:
    // A local directory; files under it are found recursively.
    void scan(const std::vector<std::string>& folders);

    LibraryScanner();
    ~LibraryScanner();

    cutefish::base::Signal<const struct TrackInfo&> scanned;
    cutefish::base::Signal<> started;
    cutefish::base::Signal<> finished;

private:
    void run();
    void emitStarted();
    void emitFinished();

    cutefish::base::LoopHandle m_loop;
    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stopping = false;
    bool m_scanning = false;
    uint64_t m_generation = 0;
    std::vector<std::string> m_folders;
    cutefish::base::WeakPtr<LibraryScanner> m_weak;
    cutefish::base::WeakPtrFactory<LibraryScanner> m_weakFactory{this};
};
