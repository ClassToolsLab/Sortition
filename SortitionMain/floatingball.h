/**
 * @file floatingball.h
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
#ifndef FLOATINGBALL_H
#define FLOATINGBALL_H

#include <QPoint>
#include <QPointer>
#include <QWidget>

class QPushButton;
class PickPopup;
class SessionTabPage;

// 悬浮球（移植自 QRandomPicker，去动画、去定时器）。
//   - 无边框置顶工具栏窗口，圆形"抽取"钮 + "返回"钮；
//   - 拖动阈值 5px，越屏钳制；拖动结束后 emit positionChanged（供外部持久化）；
//   - 抽取经 m_page->performDraw()，结果以 PickPopup 展示（点击关闭）。
class FloatingBall : public QWidget {
    Q_OBJECT
public:
    explicit FloatingBall(SessionTabPage *page, const QPoint &savedPos = QPoint(-1, -1),
                          QWidget *parent = nullptr);

signals:
    void returnToMain();
    void positionChanged(const QPoint &pos);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void onPickClicked();
    void onReturnClicked();
    void clampToScreen(QPoint &pos) const;
    void loadPosition(const QPoint &savedPos);

    SessionTabPage *m_page = nullptr;
    QPushButton *m_btnPick = nullptr;
    QPushButton *m_btnReturn = nullptr;
    QPointer<PickPopup> m_popup;

    QPoint m_dragStart;
    bool m_dragging = false;
    bool m_moved = false;
    QPoint m_pressGlobalPos;
    QWidget *m_pressWidget = nullptr;
};

#endif // FLOATINGBALL_H
