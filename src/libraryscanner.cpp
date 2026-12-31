// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "libraryscanner.h"
#include "library.h"
#include "playlist.h"
#include "urls.h"

#include "base/collator.h"
#include "base/hash.h"
#include "base/paths.h"
#include "base/strings.h"
#include "ui/image.h"

#include <algorithm>
#include <cerrno>
#include <clocale>
#include <cmath>
#include <filesystem>
#include <sys/stat.h>
#include <system_error>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libswscale/swscale.h>
}

using namespace cutefish;
namespace fs = std::filesystem;
namespace strings = base::strings;

namespace {

struct ScopedFormat
{
    AVFormatContext* value = nullptr;
    ~ScopedFormat() { avformat_close_input(&value); }
};

struct ScopedCodec
{
    AVCodecContext* value = nullptr;
    ~ScopedCodec() { avcodec_free_context(&value); }
};

struct ScopedPacket
{
    AVPacket* value = av_packet_alloc();
    ~ScopedPacket() { av_packet_free(&value); }
};

struct ScopedFrame
{
    AVFrame* value = av_frame_alloc();
    ~ScopedFrame() { av_frame_free(&value); }
};

std::string lower(std::string text)
{
    return strings::toAsciiLower(text);
}

// The leading number of a tag such as "3" or "3/12"; 0 when there is none.
int leadingNumber(const std::string& value)
{
    int number = 0;
    bool any = false;
    for (char c : value) {
        if (c < '0' || c > '9')
            break;
        number = number * 10 + (c - '0');
        any = true;
    }
    return any ? number : 0;
}

void addMetadata(const AVDictionary* dictionary, TrackInfo& track)
{
    AVDictionaryEntry* entry = nullptr;
    while ((entry = av_dict_get(dictionary, "", entry, AV_DICT_IGNORE_SUFFIX)) != nullptr) {
        const std::string key = lower(entry->key ? entry->key : "");
        const std::string value(strings::trimmed(entry->value ? entry->value : ""));
        if (value.empty())
            continue;
        const bool isTrack = key == "track" || key == "tracknumber";
        const bool isDisc = key == "disc" || key == "discnumber";
        if ((isTrack || isDisc) && leadingNumber(value) != 0) {
            const int number = leadingNumber(value);
            if (isTrack && track.trackNumber == 0)
                track.trackNumber = number;
            else if (isDisc && track.discNumber == 0)
                track.discNumber = number;
        } else if (track.title.empty() && (key == "title" || key == "track"))
            track.title = value;
        else if (track.artist.empty() && (key == "artist" || key == "album_artist" || key == "albumartist"))
            track.artist = value;
        else if (track.album.empty() && key == "album")
            track.album = value;
        else if (track.genre.empty() && key == "genre")
            track.genre = value;
    }
}

std::vector<std::string> filesBelow(const std::string& folder)
{
    std::vector<std::string> files;
    std::error_code error;
    const fs::path root(folder);
    if (!fs::is_directory(root, error))
        return files;
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, error)) {
        std::error_code entryError;
        const std::string name = entry.path().filename().string();
        if (name.starts_with('.') || !entry.is_regular_file(entryError))
            continue;
        const std::string path = entry.path().string();
        if (Playlist::isMediaFile(path))
            files.push_back(path);
        if (error)
            break;
    }
    base::Collator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitive(false);
    std::sort(files.begin(), files.end(), collator);
    return files;
}

std::string coverPathFor(const fs::path& file, const struct stat& status)
{
    const std::string identity = file.string() + '|' + std::to_string(status.st_mtime) + '|' + std::to_string(status.st_size);
    return (fs::path(base::paths::cacheHome()) / "cutefish" / "cutefish-music-player" / "covers"
            / (base::CryptographicHash::hashHex(identity, base::CryptographicHash::Algorithm::Sha256) + ".png"))
            .string();
}

bool saveScaledCover(const AVFrame* frame, const std::string& path)
{
    const int sourceWidth = frame->width;
    const int sourceHeight = frame->height;
    if (sourceWidth <= 0 || sourceHeight <= 0)
        return false;
    const double scale = std::min(1.0, 256.0 / std::max(sourceWidth, sourceHeight));
    const int width = std::max(1, int(std::lround(sourceWidth * scale)));
    const int height = std::max(1, int(std::lround(sourceHeight * scale)));

    SwsContext* converter = sws_getContext(sourceWidth, sourceHeight, AVPixelFormat(frame->format), width, height,
                                           AV_PIX_FMT_BGRA, SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!converter)
        return false;
    cutefish::ui::Image image(width, height);
    uint8_t* destination[] = {reinterpret_cast<uint8_t*>(image.bits()), nullptr, nullptr, nullptr};
    const int lines[] = {width * 4, 0, 0, 0};
    const int rows = sws_scale(converter, frame->data, frame->linesize, 0, sourceHeight, destination, lines);
    sws_freeContext(converter);
    if (rows != height)
        return false;

    std::error_code error;
    fs::create_directories(fs::path(path).parent_path(), error);
    return image.savePng(path);
}

bool extractCover(const std::string& file, const std::string& coverPath)
{
    ScopedFormat format;
    format.value = avformat_alloc_context();
    if (!format.value)
        return false;
    format.value->probesize = 2 * 1024 * 1024;
    format.value->max_analyze_duration = AV_TIME_BASE;
    if (avformat_open_input(&format.value, file.c_str(), nullptr, nullptr) < 0
            || avformat_find_stream_info(format.value, nullptr) < 0)
        return false;

    int streamIndex = -1;
    for (unsigned i = 0; i < format.value->nb_streams; ++i) {
        const AVStream* stream = format.value->streams[i];
        if (stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO
                && (stream->disposition & AV_DISPOSITION_ATTACHED_PIC)) {
            streamIndex = int(i);
            break;
        }
    }
    if (streamIndex < 0)
        return false;

    const AVStream* stream = format.value->streams[size_t(streamIndex)];
    const AVCodec* decoder = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!decoder)
        return false;
    ScopedCodec codec;
    codec.value = avcodec_alloc_context3(decoder);
    if (!codec.value || avcodec_parameters_to_context(codec.value, stream->codecpar) < 0
            || avcodec_open2(codec.value, decoder, nullptr) < 0)
        return false;

    ScopedPacket packet;
    ScopedFrame frame;
    for (int reads = 0; reads < 64; ++reads) {
        if (av_read_frame(format.value, packet.value) < 0)
            break;
        if (packet.value->stream_index == streamIndex)
            avcodec_send_packet(codec.value, packet.value);
        av_packet_unref(packet.value);
        while (avcodec_receive_frame(codec.value, frame.value) == 0) {
            if (frame.value->width > 0 && frame.value->height > 0)
                return saveScaledCover(frame.value, coverPath);
        }
    }
    if (avcodec_send_packet(codec.value, nullptr) < 0)
        return false;
    while (avcodec_receive_frame(codec.value, frame.value) == 0) {
        if (frame.value->width > 0 && frame.value->height > 0)
            return saveScaledCover(frame.value, coverPath);
    }
    return false;
}

TrackInfo probeFile(const std::string& file)
{
    TrackInfo track;
    struct stat status {};
    if (::stat(file.c_str(), &status) != 0)
        return track;

    track.url = urls::fromLocalFile(file);

    ScopedFormat format;
    format.value = avformat_alloc_context();
    if (!format.value)
        return track;
    format.value->probesize = 2 * 1024 * 1024;
    format.value->max_analyze_duration = AV_TIME_BASE;
    if (avformat_open_input(&format.value, file.c_str(), nullptr, nullptr) < 0
            || avformat_find_stream_info(format.value, nullptr) < 0)
        return track;

    addMetadata(format.value->metadata, track);
    for (unsigned i = 0; i < format.value->nb_streams; ++i)
        addMetadata(format.value->streams[i]->metadata, track);

    if (format.value->duration > 0)
        track.duration = double(format.value->duration) / AV_TIME_BASE;
    else {
        for (unsigned i = 0; i < format.value->nb_streams; ++i) {
            const AVStream* stream = format.value->streams[i];
            if (stream->duration > 0) {
                track.duration = double(av_rescale_q(stream->duration, stream->time_base, AV_TIME_BASE_Q)) / AV_TIME_BASE;
                break;
            }
        }
    }

    const fs::path name = fs::path(file).filename();
    track.title = track.title.empty() ? name.stem().string() : track.title;

    const std::string coverPath = coverPathFor(file, status);
    std::error_code error;
    if (fs::exists(coverPath, error)) {
        track.cover = coverPath;
    } else if (extractCover(file, coverPath)) {
        track.cover = coverPath;
    }
    return track;
}

} // namespace

LibraryScanner::LibraryScanner()
{
    if (base::EventLoop* loop = base::EventLoop::current())
        m_loop = loop->handle();
    m_weak = m_weakFactory.getWeakPtr();
}

LibraryScanner::~LibraryScanner()
{
    {
        std::lock_guard lock(m_mutex);
        m_stopping = true;
        ++m_generation;
    }
    m_wake.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

void LibraryScanner::scan(const std::vector<std::string>& folders)
{
    {
        std::lock_guard lock(m_mutex);
        m_folders = folders;
        ++m_generation;
        m_scanning = true;
    }
    m_loop.post([weak = m_weak] {
        if (weak)
            weak->emitStarted();
    });
    m_wake.notify_all();
    if (!m_thread.joinable()) {
        std::setlocale(LC_NUMERIC, "C");
        m_thread = std::thread([this] { run(); });
    }
}

void LibraryScanner::emitStarted()
{
    started.emit();
}

void LibraryScanner::emitFinished()
{
    finished.emit();
}

void LibraryScanner::run()
{
    for (;;) {
        uint64_t generation = 0;
        std::vector<std::string> folders;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [this] { return m_stopping || m_scanning; });
            if (m_stopping)
                break;
            generation = m_generation;
            folders = m_folders;
            m_scanning = false;
        }

        std::vector<std::string> files;
        for (const std::string& folder : folders) {
            std::vector<std::string> below = filesBelow(folder);
            files.insert(files.end(), below.begin(), below.end());
        }
        std::sort(files.begin(), files.end());
        files.erase(std::unique(files.begin(), files.end()), files.end());

        for (const std::string& file : files) {
            {
                std::lock_guard lock(m_mutex);
                if (m_stopping || generation != m_generation)
                    break;
            }
            TrackInfo track = probeFile(file);
            if (track.url.empty())
                continue;
            m_loop.post([weak = m_weak, track = std::move(track)]() mutable {
                if (weak)
                    weak->scanned.emit(track);
            });
        }

        bool complete = false;
        {
            std::lock_guard lock(m_mutex);
            complete = !m_stopping && generation == m_generation;
        }
        if (complete)
            m_loop.post([weak = m_weak] {
                if (weak)
                    weak->emitFinished();
            });
    }
}
