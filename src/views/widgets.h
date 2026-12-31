// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/timer.h"
#include "ui/animation.h"
#include "ui/cell_layout.h"
#include "ui/icon.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/view.h"

#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace views
{

using cutefish::ui::Color;
using cutefish::ui::PointF;
using cutefish::ui::RectF;
using cutefish::ui::SizeF;

// A font size in points, in the toolkit's logical pixels.
inline double points(double pointSize)
{
    return pointSize * 4 / 3;
}

// Where a layout centres an item of the extent.
inline double layoutCenter(double parentExtent, double itemExtent)
{
    return cutefish::ui::rounding::halfAwayFromZero((parentExtent - std::ceil(itemExtent)) / 2);
}

// The application's own glyphs, registered once as "mp-<name>".
void registerGlyphs();
std::string glyph(const std::string& name);

// A label: size in points (0 for the theme's), weight 0 for normal.
cutefish::ui::Label* addLabel(cutefish::ui::View* parent, std::string text, double pointSize = 0,
                              std::optional<cutefish::ui::ColorRecipe> color = std::optional<cutefish::ui::ColorRecipe>{},
                              int weight = 0);
// Tabular figures: the OpenType "tnum" feature.
void setTabular(cutefish::ui::Label* label);

// A view taking a click: pressed, hovered and released inside call onClicked.
class Clickable : public cutefish::ui::View
{
public:
    bool acceptsPointer() const override { return isEnabled(); }
    bool isPressed() const { return m_pressed; }
    bool isHoveredNow() const { return m_hovered; }

    std::function<void()> onClicked;
    std::function<void(PointF windowPosition)> onRightClicked;
    std::function<void()> onDoubleClicked;
    std::function<void()> onHoverChanged;

protected:
    void pointerEnter() override;
    void pointerLeave() override;
    void pointerPress(const cutefish::ui::PointerEvent& event) override;
    void pointerRelease(const cutefish::ui::PointerEvent& event) override;
    void enabledChanged() override;

    bool m_pressed = false;
    bool m_hovered = false;
};

// A one-pixel separator at the given offset.
void paintSeparator(cutefish::ui::Painter& painter, double x, double y, double width, Color color);

// A round button with an SVG glyph.
class IconButton : public Clickable
{
public:
    explicit IconButton(double size = 32, double iconSize = 18);

    void setChecked(bool checked);
    bool isChecked() const { return m_checked; }
    void setIconSize(double size) { m_iconSize = size; requestLayout(); }
    void setToolTipText(std::string text);
    // One of the application's SVG glyphs, "mp-<name>".
    void setIcon(std::string name);
    SizeF sizeHint() const override { return {m_size, m_size}; }

protected:
    void layout() override;
    void paint(cutefish::ui::Painter& painter) override;
    void pointerEnter() override;
    void pointerLeave() override;
    void pointerPress(const cutefish::ui::PointerEvent& event) override;
    void enabledChanged() override;

private:
    void hideToolTip();

    double m_size;
    double m_iconSize;
    bool m_checked = false;
    std::string m_toolTip;
    bool m_toolTipShown = false;
    cutefish::base::Timer m_toolTipTimer;
    cutefish::ui::Icon* m_iconView = nullptr;
    std::string m_iconName;
};

// A number animated towards a target on the window's frame clock: a new
// target starts from where the value is.
class Tween
{
public:
    Tween(double value, std::chrono::milliseconds duration,
          cutefish::ui::Animation::Easing easing = cutefish::ui::Animation::Easing::Linear);
    ~Tween();

    double value() const { return m_value; }
    double target() const { return m_to; }
    bool isRunning() const;
    // Without a window (headless before show) the value jumps.
    void setTarget(cutefish::ui::View* owner, double target);
    void jumpTo(double value);

    std::function<void()> onUpdate;

private:
    std::unique_ptr<cutefish::ui::Animation> m_animation;
    cutefish::ui::Window* m_window = nullptr;
    std::chrono::milliseconds m_duration;
    cutefish::ui::Animation::Easing m_easing;
    double m_value;
    double m_from;
    double m_to;
};

} // namespace views
