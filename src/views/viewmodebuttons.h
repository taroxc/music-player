// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "ui/view.h"

#include <functional>

namespace cutefish::ui {
class HeaderButton;
}

// The header's grid/list switch, the file manager's segmented pair.
class ViewModeButtons : public cutefish::ui::View
{
public:
    ViewModeButtons();

    void setGridMode(bool grid);
    bool gridMode() const { return m_grid; }
    std::function<void(bool grid)> onModeChanged;

    cutefish::ui::SizeF sizeHint() const override;
    cutefish::ui::RectF visualRect() const override;

protected:
    void layout() override;
    void paint(cutefish::ui::Painter& painter) override;

private:
    cutefish::ui::HeaderButton* m_grid;
    cutefish::ui::HeaderButton* m_list;
    bool m_gridMode = true;
};
