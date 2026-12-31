// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "playerbar.h"

#include "application.h"
#include "base/i18n.h"
#include "ui/cell_layout.h"
#include "ui/color_provider.h"
#include "ui/icon.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>

using namespace cutefish;
using namespace cutefish::ui;
using namespace views;
using cutefish::i18n::tr;

namespace {

constexpr double kSidePadding = 14;
constexpr double kTopPadding = 12;
constexpr double kRowHeight = 48;
constexpr double kTimeRowHeight = 20;
constexpr double kTimeRowGap = 8;
constexpr double kMaximumVolume = 150;
// The 100% mark on the slider's 150 scale: past it the boost is warned.
constexpr int kStandardVolume = 100;
// The volume control: a square mute button, a gap, then the slider whose
// track sits kTrackInset in and kTrackHeight tall; the drag handle is a
// kHandleSize disc centred on the fill's end.
constexpr double kVolumeButton = 36;
constexpr double kVolumeGap = 2;
constexpr double kVolumeSliderWidth = 72;
constexpr double kTrackInset = 6;
constexpr double kTrackHeight = 4;
constexpr double kNotchHeight = 10;
constexpr double kHandleSize = 12;
constexpr int kNotchSnap = 4;
// The transport row: four 36 buttons, the 44 play button and 4 gaps of 6.
constexpr double kTransportWidth = 4 * 36 + 44 + 4 * 6;

} // namespace

class PlayerBar::Artwork : public View
{
public:
    Artwork()
        : m_image(addChild<ImageView>())
        , m_icon(addChild<Icon>(glyph("music-note")))
    {
        m_image->setFillMode(ImageView::FillMode::PreserveAspectCrop);
        m_image->setCornerRadius(8);
        m_image->setSourceSize({96, 96});
        m_image->setSmooth(true);
        m_icon->setColor(ColorId::DisabledText);
        m_icon->setSize(24);
    }

    void setCover(const std::string& path)
    {
        if (m_cover == path)
            return;
        m_cover = path;
        m_image->setSource(path);
        m_icon->setVisible(path.empty());
        requestPaint();
    }

    SizeF sizeHint() const override { return {48, 48}; }

protected:
    void layout() override
    {
        m_image->setGeometry(localRect());
        m_icon->setGeometry(localRect());
    }

    void paint(Painter& painter) override
    {
        painter.fillRoundedRect(localRect(), 8, Theme::current().alternateBackground);
    }

private:
    ImageView* m_image;
    Icon* m_icon;
    std::string m_cover;
};

// The time over the pointer while scrubbing or hovering.
class PlayerBar::SeekBar::Preview : public View
{
public:
    Preview()
        : m_time(addLabel(this, {}, 8))
    {
        setTabular(m_time);
    }

    void set(const std::string& time)
    {
        m_time->setText(time);
        requestLayout();
        requestPaint();
    }

    SizeF size() const { return {m_time->sizeHint().width + 16, m_time->sizeHint().height + 8}; }

protected:
    void layout() override
    {
        m_time->setTextAlignment(Label::TextAlignment::Center);
        m_time->setVerticallyCentered(true);
        m_time->setGeometry(localRect());
    }

    void paint(Painter& painter) override
    {
        const RectF pill = localRect();
        painter.drawRoundedRect(pill, {pill.height / 2, 0, Corners::Circular},
                                Theme::current().text.withAlpha(0.12));
    }

private:
    Label* m_time;
};

PlayerBar::SeekBar::SeekBar()
    : m_preview(addChild<Preview>())
{
    setTouchBehavior(TouchBehavior::Drag);
    setTracksHover(true);
    m_preview->setVisible(false);
    m_trackHeight.onUpdate = [this] { requestPaint(); };
    m_handleScale.onUpdate = [this] { requestPaint(); };
}

void PlayerBar::SeekBar::setDuration(double duration)
{
    if (m_duration == duration)
        return;
    m_duration = duration;
    requestPaint();
    updatePreview();
}

void PlayerBar::SeekBar::setPosition(double position)
{
    m_position = position;
    requestPaint();
}

double PlayerBar::SeekBar::timeAt(double x) const
{
    const double width = geometry().width;
    return width > 0 ? std::clamp(x / width, 0.0, 1.0) * m_duration : 0;
}

void PlayerBar::SeekBar::setHovered(bool hovered)
{
    if (m_hovered == hovered)
        return;
    m_hovered = hovered;
    const bool active = m_hovered || m_dragging;
    m_trackHeight.setTarget(this, active ? 6 : 4);
    m_handleScale.setTarget(this, active ? 1 : 0);
    updatePreview();
}

void PlayerBar::SeekBar::updatePreview()
{
    const bool visible = (m_hovered || m_dragging) && m_duration > 0;
    if (!visible) {
        m_preview->setVisible(false);
        return;
    }
    m_preview->set(Application::formatTime(timeAt(m_mouseX), m_duration));
    const SizeF size = m_preview->size();
    const double width = geometry().width;
    const double x = std::round(std::clamp(m_mouseX - size.width / 2, -8.0, width - size.width + 8));
    // 14 above the 20 px bar, which starts kHitMargin into this view.
    m_preview->setGeometry({x, kHitMargin - size.height - 14, size.width, size.height});
    m_preview->setVisible(true);
}

void PlayerBar::SeekBar::layout()
{
    updatePreview();
}

void PlayerBar::SeekBar::paint(Painter& painter)
{
    const double width = geometry().width;
    const double height = m_trackHeight.value();
    const double top = kHitMargin + rounding::halfAwayFromZero(10) - rounding::halfAwayFromZero(height / 2);
    const RectF track{0, top, width, height};
    painter.drawRoundedRect(track, {height / 2, 0, Corners::Circular}, color(ColorId::SliderTrack));
    if (m_duration <= 0)
        return;
    const double fraction = std::clamp(shownPosition() / m_duration, 0.0, 1.0);
    painter.drawRoundedRect({0, top, std::max(height, width * fraction), height}, {height / 2, 0, Corners::Circular},
                            color(ColorId::SliderTrackFilled));
    const double scale = m_handleScale.value();
    if (scale > 0) {
        const double size = 14 * scale;
        const double centreX = width * fraction;
        const double centreY = kHitMargin + 10;
        painter.drawRoundedRect({centreX - size / 2, centreY - size / 2, size, size},
                                {size / 2, 0, Corners::Circular}, color(ColorId::Text));
    }
}

void PlayerBar::SeekBar::pointerEnter()
{
    setHovered(true);
}

void PlayerBar::SeekBar::pointerLeave()
{
    if (!m_dragging)
        setHovered(false);
}

void PlayerBar::SeekBar::hoverMove(const PointerEvent& event)
{
    if (m_dragging)
        return;
    m_mouseX = event.position.x;
    updatePreview();
}

void PlayerBar::SeekBar::pointerPress(const PointerEvent& event)
{
    if (event.button != MouseButton::Left || m_duration <= 0)
        return;
    m_mouseX = event.position.x;
    m_dragging = true;
    m_dragTime = timeAt(event.position.x);
    if (onScrubbed)
        onScrubbed(m_dragTime);
    requestPaint();
    updatePreview();
}

void PlayerBar::SeekBar::pointerMove(const PointerEvent& event)
{
    m_mouseX = event.position.x;
    if (m_dragging) {
        m_dragTime = timeAt(event.position.x);
        if (onScrubbed)
            onScrubbed(m_dragTime);
        requestPaint();
    }
    updatePreview();
}

void PlayerBar::SeekBar::pointerRelease(const PointerEvent& event)
{
    if (!m_dragging)
        return;
    m_mouseX = event.position.x;
    m_dragTime = timeAt(event.position.x);
    if (onSeek)
        onSeek(m_dragTime);
    m_dragging = false;
    if (!localRect().contains(event.position))
        setHovered(false);
    requestPaint();
    updatePreview();
}

bool PlayerBar::SeekBar::keyPress(const KeyEvent& event)
{
    if (m_duration <= 0)
        return false;
    double target = -1;
    switch (event.key) {
    case key::Left:
    case key::Down:
        target = shownPosition() - 5;
        break;
    case key::Right:
    case key::Up:
        target = shownPosition() + 5;
        break;
    case key::Home:
        target = 0;
        break;
    case key::End:
        target = m_duration;
        break;
    default:
        return false;
    }
    target = std::clamp(target, 0.0, m_duration);
    m_position = target;
    requestPaint();
    if (onSeek)
        onSeek(target);
    return true;
}

PlayerBar::VolumeControl::VolumeControl()
    : m_mute(addChild<IconButton>(kVolumeButton, 20))
{
    // The SVG from the start: update() may never run at the default state.
    m_mute->setIcon("volume-high");
    setTouchBehavior(TouchBehavior::Drag);
    m_mute->onClicked = [this] {
        if (onToggleMute)
            onToggleMute();
    };
}

void PlayerBar::VolumeControl::update(int volume, bool muted)
{
    if (m_volume == volume && m_muted == muted)
        return;
    m_volume = volume;
    m_muted = muted;
    m_mute->setIcon(muted || volume == 0   ? "volume-muted"
                    : volume < 34          ? "volume-low"
                    : volume < 67          ? "volume-medium"
                                           : "volume-high");
    retranslate();
    requestPaint();
}

void PlayerBar::VolumeControl::retranslate()
{
    m_mute->setToolTipText(m_muted ? tr("Unmute") : tr("Mute"));
}

RectF PlayerBar::VolumeControl::trackRect() const
{
    return {kVolumeButton + kVolumeGap + kTrackInset,
            rounding::centeredStart(kVolumeButton, kTrackHeight), kVolumeSliderWidth - 2 * kTrackInset,
            kTrackHeight};
}

void PlayerBar::VolumeControl::layout()
{
    m_mute->setGeometry({0, 0, kVolumeButton, kVolumeButton});
}

void PlayerBar::VolumeControl::paint(Painter& painter)
{
    const RectF track = trackRect();
    const double shown = m_muted ? 0 : m_volume / kMaximumVolume;
    const double notch = kStandardVolume / kMaximumVolume;
    painter.drawRoundedRect(track, {2, 0, Corners::Circular}, color(ColorId::SliderTrack));
    if (shown > 0)
        painter.drawRoundedRect({track.x, track.y, std::max(track.height, track.width * std::min(shown, notch)),
                                 track.height},
                                {2, 0, Corners::Circular}, color(ColorId::SliderTrackFilled));
    // The boost above 100% is drawn in a warning colour.
    if (shown > notch)
        painter.drawRoundedRect({track.x + track.width * notch, track.y, track.width * (shown - notch), track.height},
                                {2, 0, Corners::Circular}, accent::orange);
    painter.drawRoundedRect({track.x + std::round(track.width * notch) - 1,
                             track.y + rounding::centeredStart(track.height, kNotchHeight), 2, kNotchHeight},
                            {1, 0, Corners::Circular}, color(ColorId::Text).withAlpha(0.6));
    if (m_hovered || m_dragging)
        painter.drawRoundedRect(
                {track.x + track.width * shown - kHandleSize / 2,
                 track.y + rounding::centeredStart(track.height, kHandleSize), kHandleSize, kHandleSize},
                {kHandleSize / 2, 0, Corners::Circular}, color(ColorId::Text));
}

void PlayerBar::VolumeControl::apply(double x)
{
    const RectF track = trackRect();
    int value = int(std::lround(std::clamp((x - track.x) / track.width, 0.0, 1.0) * kMaximumVolume));
    // The notch holds a little, so 100% is easy to hit.
    if (std::abs(value - kStandardVolume) <= kNotchSnap)
        value = kStandardVolume;
    if (onVolume)
        onVolume(value);
}

void PlayerBar::VolumeControl::pointerEnter()
{
    m_hovered = true;
    requestPaint();
}

void PlayerBar::VolumeControl::pointerLeave()
{
    m_hovered = false;
    requestPaint();
}

void PlayerBar::VolumeControl::pointerPress(const PointerEvent& event)
{
    if (event.button != MouseButton::Left || event.position.x < kVolumeButton + kVolumeGap)
        return;
    m_dragging = true;
    apply(event.position.x);
    requestPaint();
}

void PlayerBar::VolumeControl::pointerMove(const PointerEvent& event)
{
    if (m_dragging)
        apply(event.position.x);
}

void PlayerBar::VolumeControl::pointerRelease(const PointerEvent&)
{
    m_dragging = false;
    requestPaint();
}

bool PlayerBar::VolumeControl::scroll(const ScrollEvent& event)
{
    // angleDelta.y is positive away from the user, the opposite of deltaY.
    const double delta = event.value120Y != 0 ? -event.value120Y : -event.deltaY;
    const int step = delta > 0 ? 5 : delta < 0 ? -5 : 0;
    if (step != 0 && onVolume)
        onVolume(std::clamp(m_volume + step, 0, std::max(100, m_volume)));
    return true;
}

PlayerBar::PlayerBar()
{
    m_artwork = addChild<Artwork>();
    m_title = addLabel(this, {}, 11, ColorId::Text, 500);
    m_title->setElide(Label::Elide::Right);
    m_subtitle = addLabel(this, {}, 9, ColorId::DisabledText);
    m_subtitle->setElide(Label::Elide::Right);

    m_timeCurrent = addLabel(this, "0:00", 8, ColorId::DisabledText);
    m_timeMetrics = addLabel(this, "-0:00", 8, ColorId::DisabledText);
    m_timeMetrics->setVisible(false);
    m_totalClick = addChild<Clickable>();
    m_timeTotal = addLabel(m_totalClick, "0:00", 8, ColorId::DisabledText);
    for (Label* label : {m_timeCurrent, m_timeTotal, m_timeMetrics})
        setTabular(label);
    m_totalClick->onClicked = [this] {
        m_showRemaining = !m_showRemaining;
        refreshTimes();
    };

    m_seekBar = addChild<SeekBar>();
    m_seekBar->onScrubbed = [this](double seconds) {
        m_timeCurrent->setText(Application::formatTime(seconds, m_duration));
    };
    m_seekBar->onSeek = [this](double seconds) {
        if (onSeek && m_duration > 0)
            onSeek(seconds);
    };

    m_shuffle = addChild<IconButton>(36, 18);
    m_shuffle->setIcon("shuffle");
    m_shuffle->setToolTipText(tr("Shuffle"));
    m_shuffle->onClicked = [this] {
        if (onToggleShuffle)
            onToggleShuffle();
    };
    m_previous = addChild<IconButton>(36, 20);
    m_previous->setIcon("skip-back");
    m_previous->setToolTipText(tr("Previous"));
    m_previous->onClicked = [this] {
        if (onPrevious)
            onPrevious();
    };
    m_play = addChild<IconButton>(44, 24);
    m_play->setIcon("play");
    m_play->setToolTipText(tr("Play"));
    m_play->onClicked = [this] {
        if (onTogglePlay)
            onTogglePlay();
    };
    m_next = addChild<IconButton>(36, 20);
    m_next->setIcon("skip-forward");
    m_next->setToolTipText(tr("Next"));
    m_next->onClicked = [this] {
        if (onNext)
            onNext();
    };
    m_repeat = addChild<IconButton>(36, 18);
    m_repeat->setIcon("repeat");
    m_repeat->setToolTipText(tr("Repeat"));
    m_repeat->onClicked = [this] {
        if (onCycleRepeat)
            onCycleRepeat();
    };
    m_queue = addChild<IconButton>(36, 18);
    m_queue->setIcon("sidebar");
    m_queue->setToolTipText(tr("Queue"));
    m_queue->onClicked = [this] {
        if (onToggleQueue)
            onToggleQueue();
    };

    m_volume = addChild<VolumeControl>();
    m_volume->onVolume = [this](int volume) {
        if (onVolume)
            onVolume(volume);
    };
    m_volume->onToggleMute = [this] {
        if (onToggleMute)
            onToggleMute();
    };

    updatePlayGlyph();
    updateRepeatGlyph();
}

void PlayerBar::setTrack(const std::string& title, const std::string& subtitle, const std::string& cover,
                         double duration)
{
    m_title->setText(title);
    m_subtitle->setText(subtitle);
    m_artwork->setCover(cover);
    m_duration = duration;
    m_seekBar->setDuration(duration);
    m_seekBar->setPosition(0);
    refreshTimes();
    requestLayout();
}

void PlayerBar::clearTrack()
{
    m_title->setText(tr("Not Playing"));
    m_subtitle->setText({});
    m_artwork->setCover({});
    m_duration = 0;
    m_seekBar->setDuration(0);
    m_seekBar->setPosition(0);
    m_showRemaining = false;
    refreshTimes();
}

void PlayerBar::setPosition(double seconds)
{
    if (m_seekBar->isDragging())
        return;
    m_seekBar->setPosition(seconds);
    refreshTimes();
}

void PlayerBar::setPlaying(bool playing)
{
    if (m_playing == playing)
        return;
    m_playing = playing;
    updatePlayGlyph();
}

void PlayerBar::setNavigation(bool canPrevious, bool canNext)
{
    m_previous->setEnabled(canPrevious);
    m_next->setEnabled(canNext);
}

void PlayerBar::setVolumeState(int volume, bool muted)
{
    m_volume->update(volume, muted);
}

void PlayerBar::setShuffle(bool shuffle)
{
    m_shuffle->setChecked(shuffle);
}

void PlayerBar::setRepeatMode(int mode)
{
    m_repeatMode = mode;
    updateRepeatGlyph();
}

void PlayerBar::retranslate()
{
    m_shuffle->setToolTipText(tr("Shuffle"));
    m_previous->setToolTipText(tr("Previous"));
    m_next->setToolTipText(tr("Next"));
    m_queue->setToolTipText(tr("Queue"));
    m_volume->retranslate();
    updatePlayGlyph();
    updateRepeatGlyph();
}

void PlayerBar::updatePlayGlyph()
{
    m_play->setIcon(m_playing ? "pause" : "play");
    m_play->setToolTipText(m_playing ? tr("Pause") : tr("Play"));
}

void PlayerBar::updateRepeatGlyph()
{
    // Off and all share the repeat glyph; the checked plate tells them apart,
    // as the video player's repeat button does.
    m_repeat->setIcon(m_repeatMode == 1 ? "repeat-one" : "repeat");
    m_repeat->setChecked(m_repeatMode != 0);
    m_repeat->setToolTipText(m_repeatMode == 1 ? tr("Repeat One") : m_repeatMode == 2 ? tr("Repeat All") : tr("Repeat Off"));
}

void PlayerBar::refreshTimes()
{
    const double shown = m_seekBar->shownPosition();
    m_timeCurrent->setText(Application::formatTime(shown, m_duration));
    m_timeTotal->setText(m_duration > 0
                             ? (m_showRemaining ? "-" + Application::formatTime(std::max(0.0, m_duration - shown),
                                                                                  m_duration)
                                                : Application::formatTime(m_duration, m_duration))
                             : "0:00");
    const std::string metrics =
        "-" + (m_duration > 0 ? Application::formatTime(m_duration, m_duration) : "0:00");
    if (m_timeMetrics->text() != metrics) {
        m_timeMetrics->setText(metrics);
        requestLayout();
    } else {
        layout();
    }
}

void PlayerBar::layout()
{
    const double width = geometry().width;
    const double rowTop = kTopPadding;

    // Row one: the track on the left, the transport centred, volume right.
    m_artwork->setGeometry({kSidePadding, rowTop, 48, 48});
    const double textX = kSidePadding + 48 + 12;
    const double transportX = rounding::centeredStart(width, kTransportWidth);
    const double textWidth = std::max(0.0, transportX - textX - 12);
    const double blockTop = rowTop + rounding::centeredStart(kRowHeight, 34);
    m_title->setGeometry({textX, blockTop, textWidth, 18});
    m_subtitle->setGeometry({textX, blockTop + 19, textWidth, 15});

    double x = transportX;
    m_shuffle->setGeometry({x, rowTop + rounding::centeredStart(kRowHeight, 36), 36, 36});
    x += 42;
    m_previous->setGeometry({x, rowTop + rounding::centeredStart(kRowHeight, 36), 36, 36});
    x += 42;
    m_play->setGeometry({x, rowTop + rounding::centeredStart(kRowHeight, 44), 44, 44});
    x += 50;
    m_next->setGeometry({x, rowTop + rounding::centeredStart(kRowHeight, 36), 36, 36});
    x += 42;
    m_repeat->setGeometry({x, rowTop + rounding::centeredStart(kRowHeight, 36), 36, 36});

    const SizeF volume = m_volume->sizeHint();
    const double volumeX = width - kSidePadding - volume.width;
    m_volume->setGeometry({volumeX, rowTop + rounding::centeredStart(kRowHeight, 36), volume.width, 36});
    m_queue->setGeometry({volumeX - 6 - 36, rowTop + rounding::centeredStart(kRowHeight, 36), 36, 36});

    // Row two: the times line up with the outer glyphs above them.
    const double timeTop = rowTop + kRowHeight + kTimeRowGap;
    const double labelWidth = std::max(std::ceil(m_timeCurrent->sizeHint().width),
                                       std::ceil(m_timeMetrics->sizeHint().width));
    const double totalWidth = std::max(std::ceil(m_timeTotal->sizeHint().width),
                                       std::ceil(m_timeMetrics->sizeHint().width));
    const double left = kSidePadding + 8;
    const double end = width - kSidePadding - 8;
    const double labelHeight = m_timeCurrent->sizeHint().height;
    const double labelY = timeTop + layoutCenter(kTimeRowHeight, labelHeight);
    m_timeCurrent->setTextAlignment(Label::TextAlignment::Left);
    m_timeCurrent->setGeometry({left, labelY, labelWidth, labelHeight});
    m_totalClick->setGeometry({end - totalWidth, labelY, totalWidth, labelHeight});
    m_timeTotal->setTextAlignment(Label::TextAlignment::Right);
    m_timeTotal->setGeometry({0, 0, totalWidth, labelHeight});
    const double barX = left + labelWidth + 10;
    const double barWidth = std::max(0.0, end - totalWidth - 10 - barX);
    m_seekBar->setGeometry({barX, timeTop - SeekBar::kHitMargin, barWidth, kTimeRowHeight + 2 * SeekBar::kHitMargin});
}

void PlayerBar::paint(Painter& painter)
{
    painter.fillRect(localRect(), Theme::current().secondBackground);
    // The header backdrop's hairline along the top edge: 0.5 px, below 2x a
    // device pixel with its alpha scaled to the same weight.
    const double scale = painter.scale();
    const double devicePixels = std::max(1.0, std::round(0.5 * scale));
    const double lineWidth = devicePixels / scale;
    const Color separator = color(ColorId::HeaderSeparator);
    painter.drawRoundedRect({0, 0, geometry().width, lineWidth}, {0},
                            separator.withAlpha(separator.a / 255.0 * 0.5 * scale / devicePixels));
}
