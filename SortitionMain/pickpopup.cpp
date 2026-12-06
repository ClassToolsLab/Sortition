/**
 * @file pickpopup.cpp
 *
 * @author ClassToolsLab
 *
 * Copyright 2025-2026 ClassToolsLab
 *
 * This file is part of ClassSuite.
 *
 * ClassSuite is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * ClassSuite is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with ClassSuite. If not, see <https://www.gnu.org/licenses/>.
 */
#include "pickpopup.h"

#include <QApplication>
#include <QFont>
#include <QFontMetrics>
#include <QLabel>
#include <QMouseEvent>
#include <QScreen>
#include <QVBoxLayout>

#include <algorithm>

static constexpr int POPUP_FONT_SIZE = 20;
static constexpr int POPUP_PADDING = 32; // 四边内边距（每边 16）
static constexpr int CELL_HPAD = 12;
static constexpr int CELL_VPAD = 8;
static constexpr int MAX_WIDTH = 800;

PickPopup::PickPopup(QWidget *parent) : QDialog(parent) {
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                   | Qt::Tool);
    setModal(false);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);

    m_label = new QLabel(this);
    QFont font;
    font.setFamily(QStringLiteral("Microsoft YaHei"));
    font.setPointSize(POPUP_FONT_SIZE);
    font.setBold(true);
    m_label->setFont(font);
    m_label->setAlignment(Qt::AlignCenter);
    m_label->setTextFormat(Qt::RichText);
    layout->addWidget(m_label);

    // 展示后自动消失（无动画）
    m_autoCloseTimer.setSingleShot(true);
    m_autoCloseTimer.setInterval(5000);
    connect(&m_autoCloseTimer, &QTimer::timeout, this, &QDialog::accept);
}

void PickPopup::showNames(const QStringList &names) {
    buildAndSize(names);
    m_autoCloseTimer.start();

    if (auto *screen = QApplication::primaryScreen()) {
        const QRect geo = screen->availableGeometry();
        move(geo.center() - rect().center());
    }
    show();
    raise();
    activateWindow();
}

void PickPopup::buildAndSize(const QStringList &names) {
    if (names.isEmpty()) {
        m_label->setText(QStringLiteral("<div style='color:#999;'>无结果</div>"));
        return;
    }

    QFont font;
    font.setFamily(QStringLiteral("Microsoft YaHei"));
    font.setPointSize(POPUP_FONT_SIZE);
    font.setBold(true);
    QFontMetrics fm(font);

    int maxNameWidth = 0;
    for (const QString &name : names)
        maxNameWidth = std::max(maxNameWidth, fm.horizontalAdvance(name));

    const int cellWidth = maxNameWidth + CELL_HPAD * 2;
    const int usableWidth = MAX_WIDTH - POPUP_PADDING;
    int cols = std::max(1, usableWidth / std::max(1, cellWidth));
    if (cols > names.size())
        cols = names.size();

    const int rows = (names.size() + cols - 1) / cols;
    const int totalWidth = cols * cellWidth + POPUP_PADDING;
    const int cellHeight = fm.height() + CELL_VPAD * 2;
    const int totalHeight = rows * cellHeight + POPUP_PADDING;

    QString html = QStringLiteral(
        "<table cellspacing='0' cellpadding='0' style='border-collapse:collapse;'>");
    for (int i = 0; i < names.size(); i += cols) {
        html += QStringLiteral("<tr>");
        for (int j = 0; j < cols; ++j) {
            const int idx = i + j;
            if (idx < names.size())
                html += QStringLiteral(
                            "<td align='center' width='%1' style='padding:%2px %3px;'>%4</td>")
                            .arg(cellWidth)
                            .arg(CELL_VPAD)
                            .arg(CELL_HPAD)
                            .arg(names.at(idx).toHtmlEscaped());
            else
                html += QStringLiteral("<td width='%1'>&nbsp;</td>").arg(cellWidth);
        }
        html += QStringLiteral("</tr>");
    }
    html += QStringLiteral("</table>");
    m_label->setText(html);

    setFixedSize(totalWidth, totalHeight);
}

void PickPopup::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        accept(); // 单击即关闭
        return;
    }
    QDialog::mousePressEvent(event);
}
