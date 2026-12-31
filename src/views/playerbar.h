// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "widgets.h"

#include "ui/image_view.h"
#include "ui/label.h"
#include "ui/view.h"

#include <functional>
#include <string>

// The player's bottom bar on the dark plate, laid out like the video
// player's control bar: the track and transport on the top row, the
// timeline with its times below.
class PlayerBar : public cutefish::ui::View
{
public:
    static constexpr double kHeight = 100;

    PlayerBar();

    // The current track; an empty cover shows the music note.
    void setTrack(const std::string& title, const std::string& subtitle, const std::string& cover,
                  double duration);
    void clearTrack();
    // Playback position; ignored for the seek bar while it is dragged.
    void setPosition(double seconds);
    void setPlaying(bool playing);
    void setNavigation(bool canPrevious, bool canNext);
    void setVolumeState(int volume, bool muted);
    void setShuffle(bool shuffle);
    void setRepeatMode(int mode);
    void retranslate();

    // The queue button the playing-queue popup drops from.
    views::IconButton* queueButton() const { return m_queue; }

    cutefish::ui::SizeF sizeHint() const override { return {0, kHeight}; }

    std::function<void()> onTogglePlay;
    std::function<void()> onPrevious;
    std::function<void()> onNext;
    std::function<void(double seconds)> onSeek;
    std::function<void(int volume)> onVolume;
    std::function<void()> onToggleMute;
    std::function<void()> onToggleShuffle;
    std::function<void()> onCycleRepeat;
    std::function<void()> onToggleQueue;

protected:
    void layout() override;
    void paint(cutefish::ui::Painter& painter) override;

private:
    class Artwork;

    // The thin timeline: a press jumps there, a drag scrubs and lands
    // exactly on release; hovering shows the time over the pointer.
    class SeekBar : public cutefish::ui::View
    {
    public:
        SeekBar();

        // The bar is 20 tall; its view is 6 taller above and below for the
        // hit area.
        static constexpr double kHitMargin = 6;

        void setDuration(double duration);
        void setPosition(double position);
        // What the bar shows: the drag while scrubbing, else the player.
        double shownPosition() const { return m_dragging ? m_dragTime : m_position; }
        bool isDragging() const { return m_dragging; }
        cutefish::ui::SizeF sizeHint() const override { return {0, 20 + 2 * kHitMargin}; }
        bool acceptsPointer() const override { return m_duration > 0; }
        bool acceptsFocus() const override { return true; }

        // While the pointer drags, for the time label.
        std::function<void(double seconds)> onScrubbed;
        // When the drag lands.
        std::function<void(double seconds)> onSeek;

    protected:
        void layout() override;
        void paint(cutefish::ui::Painter& painter) override;
        void pointerEnter() override;
        void pointerLeave() override;
        void pointerPress(const cutefish::ui::PointerEvent& event) override;
        void pointerMove(const cutefish::ui::PointerEvent& event) override;
        void pointerRelease(const cutefish::ui::PointerEvent& event) override;
        void hoverMove(const cutefish::ui::PointerEvent& event) override;
        bool keyPress(const cutefish::ui::KeyEvent& event) override;

    private:
        class Preview;

        double timeAt(double x) const;
        void setHovered(bool hovered);
        void updatePreview();

        double m_duration = 0;
        double m_position = 0;
        bool m_hovered = false;
        bool m_dragging = false;
        double m_dragTime = 0;
        double m_mouseX = 0;
        views::Tween m_trackHeight{4, std::chrono::milliseconds(120),
                                   cutefish::ui::Animation::Easing::OutCubic};
        views::Tween m_handleScale{0, std::chrono::milliseconds(120),
                                   cutefish::ui::Animation::Easing::OutCubic};
        Preview* m_preview;
    };

    // The speaker mutes; its wheel and the slider set the
    // volume, which boosts past the notch at 100% up to 150%.
    class VolumeControl : public cutefish::ui::View
    {
    public:
        VolumeControl();

        void update(int volume, bool muted);
        void retranslate();
        bool isDragging() const { return m_dragging; }
        cutefish::ui::SizeF sizeHint() const override { return {36 + 2 + 72, 36}; }
        bool acceptsPointer() const override { return true; }

        std::function<void(int volume)> onVolume;
        std::function<void()> onToggleMute;

    protected:
        void layout() override;
        void paint(cutefish::ui::Painter& painter) override;
        void pointerEnter() override;
        void pointerLeave() override;
        void pointerPress(const cutefish::ui::PointerEvent& event) override;
        void pointerMove(const cutefish::ui::PointerEvent& event) override;
        void pointerRelease(const cutefish::ui::PointerEvent& event) override;
        bool scroll(const cutefish::ui::ScrollEvent& event) override;

    private:
        cutefish::ui::RectF trackRect() const;
        void apply(double x);

        views::IconButton* m_mute;
        int m_volume = 100;
        bool m_muted = false;
        bool m_hovered = false;
        bool m_dragging = false;
    };

    void updatePlayGlyph();
    void updateRepeatGlyph();
    void refreshTimes();

    Artwork* m_artwork;
    cutefish::ui::Label* m_title;
    cutefish::ui::Label* m_subtitle;
    cutefish::ui::Label* m_timeCurrent;
    cutefish::ui::Label* m_timeTotal;
    cutefish::ui::Label* m_timeMetrics;
    views::Clickable* m_totalClick;
    views::IconButton* m_shuffle;
    views::IconButton* m_previous;
    views::IconButton* m_play;
    views::IconButton* m_next;
    views::IconButton* m_repeat;
    views::IconButton* m_queue;
    SeekBar* m_seekBar;
    VolumeControl* m_volume;
    double m_duration = 0;
    bool m_playing = false;
    int m_repeatMode = 0;
    bool m_showRemaining = false;
};
