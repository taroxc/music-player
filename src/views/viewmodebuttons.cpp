// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "viewmodebuttons.h"

#include "base/i18n.h"
#include "ui/header_button.h"
#include "ui/header_button_group.h"
#include "ui/painter.h"
#include "ui/path.h"
#include "ui/theme.h"
#include "ui/window.h"
#include "ui/window_controls.h"

#include <algorithm>
#include <cmath>

using namespace cutefish;
using namespace cutefish::ui;
using cutefish::i18n::tr;

namespace {

constexpr double kHeight = HeaderButtonGroup::kSegment;
constexpr double kInset = 3;
constexpr double kItemWidth = 28;
constexpr double kGap = 4;
constexpr double kEndPadding = kInset - kGap / 2;

class ViewModeButton : public HeaderButton
{
public:
    enum class Mode { Grid, List };

    explicit ViewModeButton(Mode mode)
        : HeaderButton({}, kHeight)
        , m_mode(mode)
    {
        setTracksHover(true);
        if (mode == Mode::List) {
            for (double y : {-4.0, 0.0, 4.0}) {
                m_dots.addEllipse({-6, y - 0.8, 1.6, 1.6});
                m_outline.moveTo(-2.5, y);
                m_outline.lineTo(5.5, y);
            }
        }
    }

protected:
    void paint(Painter& painter) override
    {
        const RectF plate = localRect().shrunk({kGap / 2, kInset, kGap / 2, kInset});
        painter.save();
        painter.clipRoundedRect(plate, plate.height / 2);
        paintSegment(painter);
        const bool dark = window() ? window()->headerDarkMode() : Theme::current().darkMode;
        const bool active = window() && window()->isActive();
        const Color ink = window_controls::inkColor(dark, active || isHovered());
        const Rect bounds = painter.snappedRect(plate);
        painter.multiplyOpacity(isEnabled() ? 0.76 : 0.27);
        if (m_mode == Mode::Grid) {
            paintGrid(painter, bounds, ink);
        } else {
            painter.translate({(bounds.x + bounds.width / 2.0) / painter.scale() - painter.offset().x,
                               (bounds.y + bounds.height / 2.0) / painter.scale() - painter.offset().y});
            painter.strokePath(m_outline, ink, 0.9);
            painter.fillPath(m_dots, ink);
        }
        painter.restore();
    }

private:
    static void paintGrid(Painter& painter, Rect bounds, Color ink)
    {
        const double scale = painter.scale();
        const int size = int(std::round(12 * scale));
        const int tile = int(std::round(5 * scale));
        const int left = bounds.x + (bounds.width - size) / 2;
        const int top = bounds.y + (bounds.height - size) / 2;
        const int stroke = painter.borderWidth(0.9);
        // Keep the same ink coverage when the border rounds up to whole device pixels.
        painter.multiplyOpacity(std::min(1.0, 0.9 * scale / stroke));
        for (int y : {top, top + size - tile}) {
            for (int x : {left, left + size - tile}) {
                const RectF box {x / scale - painter.offset().x, y / scale - painter.offset().y,
                                 tile / scale, tile / scale};
                painter.strokeRoundedRect(box, 1.5, ink, stroke, Corners::Circular);
            }
        }
    }

    Mode m_mode;
    Path m_outline;
    Path m_dots;
};

} // namespace

ViewModeButtons::ViewModeButtons()
{
    setMovesWindow(true);
    m_grid = addChild<ViewModeButton>(ViewModeButton::Mode::Grid);
    m_grid->setName("gridButton");
    m_grid->setToolTip(tr("Grid"));
    m_list = addChild<ViewModeButton>(ViewModeButton::Mode::List);
    m_list->setName("listButton");
    m_list->setToolTip(tr("List"));
    m_grid->onClicked = [this] {
        if (!m_grid->isChecked())
            setGridMode(true);
    };
    m_list->onClicked = [this] {
        if (!m_list->isChecked())
            setGridMode(false);
    };
    m_grid->setChecked(true);
    m_list->setChecked(false);
}

void ViewModeButtons::setGridMode(bool grid)
{
    if (m_gridMode == grid)
        return;
    m_gridMode = grid;
    m_grid->setChecked(grid);
    m_list->setChecked(!grid);
    if (onModeChanged)
        onModeChanged(grid);
}

ui::SizeF ViewModeButtons::sizeHint() const
{
    return {2 * kItemWidth + 2 * kEndPadding, kHeight};
}

ui::RectF ViewModeButtons::visualRect() const
{
    return ui::window_controls::visualRect(localRect(), {});
}

void ViewModeButtons::layout()
{
    m_grid->setGeometry({kEndPadding, 0, kItemWidth, kHeight});
    m_list->setGeometry({kEndPadding + kItemWidth, 0, kItemWidth, kHeight});
}

void ViewModeButtons::paint(ui::Painter& painter)
{
    const bool dark = window() ? window()->headerDarkMode() : ui::Theme::current().darkMode;
    ui::window_controls::paintGroupPlate(painter, localRect(), dark);
}
