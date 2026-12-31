// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "widgets.h"
#include "icons.h"

#include "ui/theme.h"
#include "ui/window.h"

#include <chrono>

using namespace cutefish::ui;
using namespace std::chrono_literals;

namespace views
{

void registerGlyphs()
{
    static bool registered = false;
    if (registered)
        return;
    registered = true;
    for (const auto& [name, svg] : embeddedIcons())
        Icon::registerGlyph(glyph(std::string(name)), std::string(svg));
}

std::string glyph(const std::string& name)
{
    return "mp-" + name;
}

Label* addLabel(View* parent, std::string text, double pointSize, std::optional<ColorRecipe> color, int weight)
{
    auto* label = parent->addChild<Label>(std::move(text));
    if (pointSize > 0)
        label->setFontSize(points(pointSize));
    if (color)
        label->setColor(color);
    if (weight)
        label->setWeight(weight);
    label->setElide(Label::Elide::None);
    return label;
}

void setTabular(Label* label)
{
    label->setFontFeatures({{"tnum", 1}});
}

void Clickable::pointerEnter()
{
    m_hovered = true;
    requestPaint();
    if (onHoverChanged)
        onHoverChanged();
}

void Clickable::pointerLeave()
{
    m_hovered = false;
    requestPaint();
    if (onHoverChanged)
        onHoverChanged();
}

void Clickable::pointerPress(const PointerEvent& event)
{
    if (event.button == MouseButton::Right) {
        if (onRightClicked)
            onRightClicked(mapToWindow(event.position));
        return;
    }
    if (event.button != MouseButton::Left)
        return;
    m_pressed = true;
    requestPaint();
    if (event.clickCount == 2 && onDoubleClicked)
        onDoubleClicked();
}

void Clickable::pointerRelease(const PointerEvent& event)
{
    if (!m_pressed)
        return;
    m_pressed = false;
    requestPaint();
    if (localRect().contains(event.position) && onClicked)
        onClicked();
}

void Clickable::enabledChanged()
{
    m_pressed = false;
    requestPaint();
}

IconButton::IconButton(double size, double iconSize)
    : m_size(size)
    , m_iconSize(iconSize)
{
    m_toolTipTimer.setSingleShot(true);
    m_toolTipTimer.onTimeout = [this] {
        if (!m_hovered || m_pressed || m_toolTip.empty() || !window())
            return;
        window()->pinToolTip(this, localRect(), m_toolTip);
        m_toolTipShown = true;
    };
}

void IconButton::setChecked(bool checked)
{
    if (m_checked == checked)
        return;
    m_checked = checked;
    requestPaint();
}

void IconButton::setToolTipText(std::string text)
{
    m_toolTip = std::move(text);
}

void IconButton::hideToolTip()
{
    m_toolTipTimer.stop();
    if (m_toolTipShown && window())
        window()->unpinToolTip(this);
    m_toolTipShown = false;
}

void IconButton::pointerEnter()
{
    Clickable::pointerEnter();
    if (!m_toolTip.empty())
        m_toolTipTimer.start(800ms);
}

void IconButton::pointerLeave()
{
    Clickable::pointerLeave();
    hideToolTip();
}

void IconButton::pointerPress(const PointerEvent& event)
{
    hideToolTip();
    Clickable::pointerPress(event);
}

void IconButton::setIcon(std::string name)
{
    if (m_iconName == name)
        return;
    m_iconName = std::move(name);
    if (!m_iconView) {
        m_iconView = addChild<Icon>(views::glyph(m_iconName), m_iconSize);
    } else {
        m_iconView->setIconName(views::glyph(m_iconName));
    }
    requestLayout();
}

void IconButton::enabledChanged()
{
    Clickable::enabledChanged();
    if (m_iconView)
        setOpacity(isEnabled() ? 1 : 0.4);
}

void IconButton::layout()
{
    if (!m_iconView)
        return;
    const RectF rect = localRect();
    m_iconView->setGeometry({rounding::centeredStart(rect.width, m_iconSize),
                             rounding::centeredStart(rect.height, m_iconSize), m_iconSize, m_iconSize});
}

void IconButton::paint(Painter& painter)
{
    const RectF rect = localRect();
    const Theme& theme = Theme::current();
    const bool active = m_checked || (m_hovered && !m_pressed);
    if (m_pressed)
        painter.fillRoundedRect(rect, rect.height / 2, theme.text.withAlpha(0.14));
    else if (active)
        painter.fillRoundedRect(rect, rect.height / 2, theme.text.withAlpha(m_checked ? 0.16 : 0.09));
}

void paintSeparator(Painter& painter, double x, double y, double width, Color color)
{
    painter.drawRoundedRect({x, y, width, 1 / painter.scale()}, {0, 0, Corners::Circular}, color);
}

Tween::Tween(double value, std::chrono::milliseconds duration, Animation::Easing easing)
    : m_duration(duration)
    , m_easing(easing)
    , m_value(value)
    , m_from(value)
    , m_to(value)
{
}

Tween::~Tween() = default;

bool Tween::isRunning() const
{
    return m_animation && m_animation->isRunning();
}

void Tween::jumpTo(double value)
{
    if (m_animation)
        m_animation->stop();
    m_from = m_to = m_value = value;
    if (onUpdate)
        onUpdate();
}

void Tween::setTarget(View* owner, double target)
{
    if (target == m_to)
        return;
    Window* window = owner ? owner->window() : nullptr;
    if (!window) {
        jumpTo(target);
        return;
    }
    if (!m_animation || m_window != window) {
        m_animation = std::make_unique<Animation>(window);
        m_window = window;
        m_animation->setDuration(m_duration);
        m_animation->setEasing(m_easing);
        m_animation->onUpdate = [this](double t) {
            m_value = m_from + (m_to - m_from) * t;
            if (onUpdate)
                onUpdate();
        };
    }
    m_animation->stop();
    m_from = m_value;
    m_to = target;
    m_animation->start();
}

} // namespace views
