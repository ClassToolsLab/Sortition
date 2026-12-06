/**
 * @file miniwindow.h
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
#ifndef MINIWINDOW_H
#define MINIWINDOW_H

#include <QDialog>
#include <QPoint>
#include <QStringList>

class QFrame;
class QLabel;
class QPushButton;
class QTextBrowser;
class SessionTabPage;

// 小窗模式（外观与 Timer 小窗一致：白底扁平、白标题栏 + 浅灰分隔线）。
//   - 无边框 QDialog + 40px 自绘标题栏（返回 / 标题 / 置顶 / 最小化 / 关闭）；
//   - 结果区 16pt + 控制行（- 人数 + / 开始抽取）；
//   - 抽取经 m_page->performDraw()，± 经 m_page->setDrawCount()；
//   - 不隐藏主窗口，仅作受控浮窗。
class MiniWindow : public QDialog {
    Q_OBJECT
public:
    explicit MiniWindow(SessionTabPage *page, QWidget *parent = nullptr);

signals:
    void quitRequested();  // 右侧“关闭程序”按钮

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void initUI();
    void createTitleBar();
    void updateDisplay();
    [[nodiscard]] QString buildResultHtml(const QStringList &names) const;
    void displayResult(const QStringList &names);

    SessionTabPage *m_page = nullptr;
    bool m_alwaysOnTop = false;

    QFrame *m_titleBar = nullptr;
    QLabel *m_lblTitle = nullptr;
    QPushButton *m_btnBack = nullptr;
    QPushButton *m_btnTop = nullptr;
    QPushButton *m_btnMin = nullptr;
    QPushButton *m_btnClose = nullptr;

    QTextBrowser *m_resultBrowser = nullptr;
    QStringList m_lastPicked;
    QPushButton *m_btnPick = nullptr;
    QLabel *m_lblCountValue = nullptr;
    QPushButton *m_btnInc = nullptr;
    QPushButton *m_btnDec = nullptr;

    QPoint m_dragStart;
    bool m_dragging = false;
};

#endif // MINIWINDOW_H
