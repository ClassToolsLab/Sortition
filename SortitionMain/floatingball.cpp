/**
 * @file floatingball.cpp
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
#include "floatingball.h"

#include "pickpopup.h"
#include "sessiontabpage.h"

#include <QApplication>
#include <QEvent>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

static constexpr int DRAG_THRESHOLD = 5;
static constexpr int PICK_BTN_SIZE = 48;
static constexpr int RET_BTN_W = 48;
static constexpr int RET_BTN_H = 28;
static constexpr int MARGIN = 4;
static constexpr int GAP = 8;

FloatingBall::FloatingBall(SessionTabPage *page, const QPoint &savedPos, QWidget *parent)
    : QWidget(parent), m_page(page) {
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground, true);

    // 会话页可能先于悬浮球被关闭，置空避免后续点击访问悬垂指针
    if (m_page)
        connect(m_page, &QObject::destroyed, this, [this]() { m_page = nullptr; });

    const int totalW = PICK_BTN_SIZE + MARGIN * 2;
    const int totalH = PICK_BTN_SIZE + RET_BTN_H + GAP + MARGIN * 2;
    setFixedSize(totalW, totalH);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(MARGIN, MARGIN, MARGIN, MARGIN);
    layout->setSpacing(GAP);

    m_btnPick = new QPushButton(QStringLiteral("抽取"), this);
    m_btnPick->setFixedSize(PICK_BTN_SIZE, PICK_BTN_SIZE);
    // 真圆外观（border-radius = 尺寸一半）
    m_btnPick->setStyleSheet(QStringLiteral(
        "QPushButton { border-radius:24px; background-color:#0078D4; color:white;"
        "  font-size:13px; font-weight:bold; border:none; }"
        "QPushButton:hover { background-color:#106EBE; }"
        "QPushButton:pressed { background-color:#005A9E; }"));

    m_btnReturn = new QPushButton(QStringLiteral("返回"), this);
    m_btnReturn->setFixedSize(RET_BTN_W, RET_BTN_H);
    m_btnReturn->setStyleSheet(QStringLiteral(
        "QPushButton { border-radius:14px; background-color:#FFFFFF; color:#333333;"
        "  font-size:11px; border:1px solid #D0D0D0; }"
        "QPushButton:hover { background-color:#F5F5F5; }"));

    layout->addWidget(m_btnPick);
    layout->addWidget(m_btnReturn, 0, Qt::AlignHCenter);

    connect(m_btnPick, &QPushButton::clicked, this, &FloatingBall::onPickClicked);
    connect(m_btnReturn, &QPushButton::clicked, this, &FloatingBall::onReturnClicked);

    m_btnPick->installEventFilter(this);
    m_btnReturn->installEventFilter(this);

    loadPosition(savedPos);
}

void FloatingBall::onPickClicked() {
    if (m_moved)
        return;
    if (!m_page)
        return;
    m_page->performDraw();
    const QStringList picked = m_page->lastPicked();
    if (picked.isEmpty())
        return;

    if (m_popup) {
        m_popup->close();
        m_popup.clear();
    }
    auto *popup = new PickPopup(nullptr);
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->showNames(picked);
    m_popup = popup;
}

void FloatingBall::onReturnClicked() {
    if (m_moved)
        return;
    emit returnToMain();
    close();
}

void FloatingBall::clampToScreen(QPoint &pos) const {
    auto *screen = QApplication::primaryScreen();
    if (!screen)
        return;
    const QRect avail = screen->availableGeometry();
    const int w = width();
    const int h = height();
    if (pos.x() < avail.left())
        pos.setX(avail.left());
    if (pos.y() < avail.top())
        pos.setY(avail.top());
    if (pos.x() + w > avail.right() + 1)
        pos.setX(avail.right() + 1 - w);
    if (pos.y() + h > avail.bottom() + 1)
        pos.setY(avail.bottom() + 1 - h);
}

void FloatingBall::loadPosition(const QPoint &savedPos) {
    QPoint pos = savedPos;
    if (pos.x() < 0 || pos.y() < 0) {
        if (auto *screen = QApplication::primaryScreen()) {
            const QRect g = screen->availableGeometry();
            pos = QPoint(g.right() - width() - 10, g.top() + 100);
        }
    }
    clampToScreen(pos);
    move(pos);
}

bool FloatingBall::eventFilter(QObject *obj, QEvent *event) {
    if (obj == m_btnPick || obj == m_btnReturn) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                m_pressWidget = qobject_cast<QWidget *>(obj);
                m_pressGlobalPos = me->globalPosition().toPoint();
                m_dragStart = m_pressGlobalPos - frameGeometry().topLeft();
                m_dragging = true;
                m_moved = false;
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (m_dragging && (me->buttons() & Qt::LeftButton)) {
                const QPoint globalPos = me->globalPosition().toPoint();
                if (!m_moved) {
                    const int dx = globalPos.x() - m_pressGlobalPos.x();
                    const int dy = globalPos.y() - m_pressGlobalPos.y();
                    if (dx * dx + dy * dy > DRAG_THRESHOLD * DRAG_THRESHOLD)
                        m_moved = true;
                }
                if (m_moved) {
                    QPoint newPos = globalPos - m_dragStart;
                    clampToScreen(newPos);
                    move(newPos);
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                if (m_moved && m_pressWidget) {
                    emit positionChanged(pos());
                    m_dragging = false;
                    m_moved = false;
                    m_pressWidget = nullptr;
                    return true;
                }
                m_dragging = false;
                m_moved = false;
                m_pressWidget = nullptr;
            }
        }
    }
    return QWidget::eventFilter(obj, event);
}

void FloatingBall::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_pressGlobalPos = event->globalPosition().toPoint();
        m_dragStart = m_pressGlobalPos - frameGeometry().topLeft();
        m_dragging = true;
        m_moved = false;
    }
    QWidget::mousePressEvent(event);
}

void FloatingBall::mouseMoveEvent(QMouseEvent *event) {
    if (m_dragging && (event->buttons() & Qt::LeftButton)) {
        const QPoint globalPos = event->globalPosition().toPoint();
        if (!m_moved) {
            const int dx = globalPos.x() - m_pressGlobalPos.x();
            const int dy = globalPos.y() - m_pressGlobalPos.y();
            if (dx * dx + dy * dy > DRAG_THRESHOLD * DRAG_THRESHOLD)
                m_moved = true;
        }
        if (m_moved) {
            QPoint newPos = globalPos - m_dragStart;
            clampToScreen(newPos);
            move(newPos);
        }
    }
    QWidget::mouseMoveEvent(event);
}

void FloatingBall::mouseReleaseEvent(QMouseEvent *event) {
    if (m_moved)
        emit positionChanged(pos());
    m_dragging = false;
    m_moved = false;
    QWidget::mouseReleaseEvent(event);
}

void FloatingBall::closeEvent(QCloseEvent *event) {
    emit positionChanged(pos());
    if (m_popup) {
        m_popup->close();
        m_popup.clear();
    }
    QWidget::closeEvent(event);
}
