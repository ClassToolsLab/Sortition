/**
 * @file pickpopup.h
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
#ifndef PICKPOPUP_H
#define PICKPOPUP_H

#include <QDialog>
#include <QStringList>
#include <QTimer>

class QLabel;

// 抽取结果气泡（移植自 QRandomPicker）。
//   - 无边框置顶 QDialog，自适应尺寸；
//   - 展示后 3 秒自动消失（可点击/按键立即关闭）。
class PickPopup : public QDialog {
    Q_OBJECT
public:
    explicit PickPopup(QWidget *parent = nullptr);

    void showNames(const QStringList &names);

protected:
    void mousePressEvent(QMouseEvent *event) override;

private:
    void buildAndSize(const QStringList &names);

    QLabel *m_label = nullptr;
    QTimer m_autoCloseTimer;
};

#endif // PICKPOPUP_H
