/**
 * @file miniwindow.cpp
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
#include "miniwindow.h"

#include "sessiontabpage.h"

#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

#include <algorithm>

static constexpr int MINI_FONT_SIZE = 16;

namespace {

// 与 Timer 小窗保持一致：白色底、浅灰描边、扁平标题栏按钮
const QString kAccentHex = QStringLiteral("#0078D4");
const QString kTitleColor = QStringLiteral("#333333");
const QString kMutedColor = QStringLiteral("#8A8F98");

} // namespace

MiniWindow::MiniWindow(SessionTabPage *page, QWidget *parent)
    : QDialog(parent), m_page(page) {
    // 独立顶层窗口：最小化后有自己的任务栏入口可以还原，也不会被主窗口
    // 的最小化/隐藏连带隐藏。
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint |
                   Qt::CustomizeWindowHint);
    setWindowTitle(QStringLiteral("小窗模式"));
    // 与 Timer 小窗同款外观：白底 + 1px 浅灰描边
    setObjectName(QStringLiteral("sortitionMiniWindow"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral("QDialog#sortitionMiniWindow{background:#FFFFFF;"
                                 "border:1px solid #E3E6EA;}"));
    resize(480, 320);
    setMinimumSize(320, 220);

    initUI();
    updateDisplay();

    if (m_page) {
        // 会话页可能先于本窗口被关闭，置空避免后续点击访问悬垂指针
        connect(m_page, &QObject::destroyed, this, [this]() { m_page = nullptr; });
        connect(m_page, &SessionTabPage::drawPerformed, this,
                [this](const QStringList &picked) { displayResult(picked); });
        connect(m_page, &SessionTabPage::countChanged, this,
                [this](int) { updateDisplay(); });
    }
}

void MiniWindow::initUI() {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    createTitleBar();
    root->addWidget(m_titleBar);

    auto *content = new QWidget(this);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(16, 14, 16, 12);
    contentLayout->setSpacing(12);

    m_resultBrowser = new QTextBrowser(content);
    m_resultBrowser->setOpenExternalLinks(false);
    m_resultBrowser->setReadOnly(true);
    m_resultBrowser->setStyleSheet(
        QStringLiteral("QTextBrowser{background:#FFFFFF;border:none;color:#2B3140;}"));
    {
        QFont f;
        f.setFamily(QStringLiteral("Microsoft YaHei"));
        f.setPointSize(MINI_FONT_SIZE);
        m_resultBrowser->setFont(f);
    }
    m_resultBrowser->setHtml(
        QStringLiteral("<div style='color:%1;text-align:center;margin-top:40px;"
                       "'>等待抽取...</div>")
            .arg(kMutedColor));
    m_resultBrowser->installEventFilter(this);
    contentLayout->addWidget(m_resultBrowser, 1);

    auto *ctrlRow = new QHBoxLayout();
    ctrlRow->setSpacing(12);

    // 人数增减：与 Timer 小窗一致的扁平描边按钮
    const QString stepStyle = QStringLiteral(
        "QPushButton{background:transparent;border:1px solid #E1E4E8;"
        "color:#4B5563;font-size:18px;border-radius:18px;}"
        "QPushButton:hover{color:%1;border-color:%1;}"
        "QPushButton:disabled{color:#C7CBD1;border-color:#EEF0F2;}")
        .arg(kAccentHex);

    m_btnDec = new QPushButton(QStringLiteral("-"), content);
    m_btnDec->setFixedSize(36, 36);
    m_btnDec->setFlat(true);
    m_btnDec->setCursor(Qt::PointingHandCursor);
    m_btnDec->setFocusPolicy(Qt::NoFocus);
    m_btnDec->setStyleSheet(stepStyle);
    ctrlRow->addWidget(m_btnDec);

    m_lblCountValue = new QLabel(QStringLiteral("1"), content);
    m_lblCountValue->setAlignment(Qt::AlignCenter);
    m_lblCountValue->setMinimumWidth(40);
    m_lblCountValue->setStyleSheet(
        QStringLiteral("color:%1;font-size:16px;font-weight:600;").arg(kTitleColor));
    ctrlRow->addWidget(m_lblCountValue);

    m_btnInc = new QPushButton(QStringLiteral("+"), content);
    m_btnInc->setFixedSize(36, 36);
    m_btnInc->setFlat(true);
    m_btnInc->setCursor(Qt::PointingHandCursor);
    m_btnInc->setFocusPolicy(Qt::NoFocus);
    m_btnInc->setStyleSheet(stepStyle);
    ctrlRow->addWidget(m_btnInc);

    ctrlRow->addSpacing(12);
    m_btnPick = new QPushButton(QStringLiteral("开始抽取"), content);
    m_btnPick->setFixedHeight(38);
    m_btnPick->setCursor(Qt::PointingHandCursor);
    m_btnPick->setFocusPolicy(Qt::NoFocus);
    m_btnPick->setStyleSheet(QStringLiteral(
        "QPushButton{background:%1;border:none;border-radius:19px;"
        "color:#FFFFFF;font-size:15px;font-weight:600;}"
        "QPushButton:hover{background:#006CBE;}"
        "QPushButton:pressed{background:#0060A8;}"
        "QPushButton:disabled{background:#E1E4E8;color:#A0A4AA;}")
        .arg(kAccentHex));
    ctrlRow->addWidget(m_btnPick, 1);

    contentLayout->addLayout(ctrlRow);
    root->addWidget(content, 1);

    connect(m_btnPick, &QPushButton::clicked, this, [this]() {
        if (m_page)
            m_page->performDraw();
    });
    connect(m_btnInc, &QPushButton::clicked, this, [this]() {
        if (!m_page)
            return;
        const int c = m_page->drawCount();
        if (c < m_page->entrantCount())
            m_page->setDrawCount(c + 1);
    });
    connect(m_btnDec, &QPushButton::clicked, this, [this]() {
        if (!m_page)
            return;
        const int c = m_page->drawCount();
        if (c > 1)
            m_page->setDrawCount(c - 1);
    });
}

void MiniWindow::createTitleBar() {
    m_titleBar = new QFrame(this);
    m_titleBar->setObjectName(QStringLiteral("miniTitleBar"));
    m_titleBar->setFixedHeight(40);
    // 与 Timer 小窗一致：白底 + 底部浅灰分隔线
    m_titleBar->setStyleSheet(
        QStringLiteral("QFrame#miniTitleBar{background:#FFFFFF;"
                       "border-bottom:1px solid #EEEEEE;}"));

    auto *layout = new QHBoxLayout(m_titleBar);
    layout->setContentsMargins(16, 0, 8, 0);
    layout->setSpacing(2);

    // 左：返回主界面
    m_btnBack = new QPushButton(QStringLiteral("←"), m_titleBar);
    m_btnBack->setToolTip(QStringLiteral("返回主界面"));
    layout->addWidget(m_btnBack);

    m_lblTitle = new QLabel(QStringLiteral("小窗模式"), m_titleBar);
    m_lblTitle->setStyleSheet(
        QStringLiteral("color:%1;font-size:14px;font-weight:600;").arg(kTitleColor));
    layout->addWidget(m_lblTitle);
    layout->addStretch(1);

    m_btnTop = new QPushButton(QStringLiteral("↑"), m_titleBar);
    m_btnTop->setToolTip(QStringLiteral("窗口置顶"));
    m_btnTop->setCheckable(true);
    layout->addWidget(m_btnTop);

    m_btnMin = new QPushButton(QStringLiteral("—"), m_titleBar);
    m_btnMin->setToolTip(QStringLiteral("最小化"));
    layout->addWidget(m_btnMin);

    // 右：关闭程序
    m_btnClose = new QPushButton(QStringLiteral("×"), m_titleBar);
    m_btnClose->setToolTip(QStringLiteral("关闭程序"));
    layout->addWidget(m_btnClose);

    // 标题栏图标按钮：透明扁平、悬停变深、选中用主题蓝（同 Timer）
    const QString headerStyle = QStringLiteral(
        "QPushButton{background:transparent;border:none;"
        "color:%1;font-size:15px;}"
        "QPushButton:hover{color:%2;}"
        "QPushButton:checked{color:%3;}")
        .arg(kMutedColor, kTitleColor, kAccentHex);
    for (QPushButton *b : {m_btnBack, m_btnTop, m_btnMin, m_btnClose}) {
        b->setFixedSize(34, 34);
        b->setFlat(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setStyleSheet(headerStyle);
    }

    // 返回：关闭小窗 → finished → 主窗口恢复显示
    connect(m_btnBack, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_btnTop, &QPushButton::toggled, this, [this](bool checked) {
        m_alwaysOnTop = checked;
        if (m_alwaysOnTop)
            setWindowFlags(windowFlags() | Qt::WindowStaysOnTopHint);
        else
            setWindowFlags(windowFlags() & ~Qt::WindowStaysOnTopHint);
        show();
    });
    connect(m_btnMin, &QPushButton::clicked, this, [this]() { showMinimized(); });
    // 关闭程序：交由主窗口保存配置后退出
    connect(m_btnClose, &QPushButton::clicked, this, [this]() { emit quitRequested(); });
}

void MiniWindow::updateDisplay() {
    if (!m_page)
        return;
    m_lblTitle->setText(m_page->sessionName() + QStringLiteral(" - 小窗"));
    m_lblCountValue->setText(QString::number(m_page->drawCount()));
    const QStringList last = m_page->lastPicked();
    if (last.isEmpty())
        m_resultBrowser->setHtml(
            QStringLiteral("<div style='color:%1;text-align:center;margin-top:40px;"
                           "'>等待抽取...</div>")
                .arg(kMutedColor));
    else
        displayResult(last);

    const int total = m_page->entrantCount();
    m_btnDec->setEnabled(m_page->drawCount() > 1);
    m_btnInc->setEnabled(m_page->drawCount() < total);
    m_btnPick->setEnabled(total > 0);
}

void MiniWindow::mousePressEvent(QMouseEvent *event) {
    // 仅标题栏空白处可拖拽，避免点返回/置顶/最小化/关闭按钮时把窗口拖走。
    if (event->button() == Qt::LeftButton && m_titleBar
        && m_titleBar->isVisible()) {
        QWidget *under = childAt(event->pos());
        if (under == m_titleBar || under == m_lblTitle) {
            m_dragStart =
                event->globalPosition().toPoint() - frameGeometry().topLeft();
            m_dragging = true;
        }
    }
    QDialog::mousePressEvent(event);
}

void MiniWindow::mouseMoveEvent(QMouseEvent *event) {
    if (m_dragging && (event->buttons() & Qt::LeftButton))
        move(event->globalPosition().toPoint() - m_dragStart);
    QDialog::mouseMoveEvent(event);
}

void MiniWindow::mouseReleaseEvent(QMouseEvent *event) {
    m_dragging = false;
    QDialog::mouseReleaseEvent(event);
}

QString MiniWindow::buildResultHtml(const QStringList &names) const {
    if (names.isEmpty())
        return QStringLiteral("<div style='color:%1;text-align:center;margin-top:40px;"
                              "'>等待抽取...</div>")
            .arg(kMutedColor);

    QFont font;
    font.setFamily(QStringLiteral("Microsoft YaHei"));
    font.setPointSize(MINI_FONT_SIZE);
    QFontMetrics fm(font);

    int maxNameWidth = 0;
    for (const QString &name : names)
        maxNameWidth = std::max(maxNameWidth, fm.horizontalAdvance(name));

    const int colWidth = maxNameWidth + 12;
    int browserWidth = m_resultBrowser->viewport()->width();
    if (browserWidth < 100)
        browserWidth = 100;
    const int cols = std::max(1, browserWidth / std::max(1, colWidth));

    QString html = QStringLiteral(
                       "<table width='100%' cellspacing='0' cellpadding='2' "
                       "style='font-size:%1pt; margin:0 auto; border-collapse:collapse;'>")
                       .arg(MINI_FONT_SIZE);
    for (int i = 0; i < names.size(); i += cols) {
        html += QStringLiteral("<tr>");
        for (int j = 0; j < cols; ++j) {
            const int idx = i + j;
            if (idx < names.size())
                html += QStringLiteral("<td align='center' style='padding:2px 4px;'>%1</td>")
                            .arg(names.at(idx).toHtmlEscaped());
            else
                html += QStringLiteral("<td></td>");
        }
        html += QStringLiteral("</tr>");
    }
    html += QStringLiteral("</table>");
    return html;
}

void MiniWindow::displayResult(const QStringList &names) {
    m_lastPicked = names;
    m_resultBrowser->setHtml(buildResultHtml(names));
}

bool MiniWindow::eventFilter(QObject *obj, QEvent *event) {
    if (obj == m_resultBrowser && event->type() == QEvent::Resize) {
        if (!m_lastPicked.isEmpty())
            m_resultBrowser->setHtml(buildResultHtml(m_lastPicked));
    }
    return QDialog::eventFilter(obj, event);
}
