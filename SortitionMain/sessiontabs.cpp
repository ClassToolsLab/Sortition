/**
 * @file sessiontabs.cpp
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
#include "sessiontabs.h"

#include "sessiontabpage.h"

#include "SortitionCore/SrtStorage.h"

#include <QAction>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace srt;

namespace {
const QString kPinnedPrefix = QStringLiteral("[置顶] ");
}

SessionTabs::SessionTabs(SrtStore *store, QWidget *parent)
    : QWidget(parent), m_store(store) {
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(6);

    buildToolbar(outer);

    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(false);
    m_tabs->setDocumentMode(true);
    m_tabs->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    outer->addWidget(m_tabs, 1);

    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &SessionTabs::onTabCloseRequested);
    connect(m_tabs, &QTabWidget::currentChanged, this, &SessionTabs::onCurrentChanged);
    connect(m_tabs->tabBar(), &QTabBar::customContextMenuRequested,
            this, &SessionTabs::onTabContextMenu);
    // 左键单击「已是当前页」的标签也弹菜单（见 eventFilter）
    m_tabs->tabBar()->installEventFilter(this);
}

void SessionTabs::buildToolbar(QVBoxLayout *outer) {
    auto *bar = new QWidget(this);
    bar->setFixedHeight(40);
    auto *bl = new QHBoxLayout(bar);
    bl->setContentsMargins(0, 2, 0, 2);
    bl->setSpacing(6);

    auto addButton = [&](const QString &text, const QString &tip) {
        auto *b = new QPushButton(text, bar);
        b->setToolTip(tip);
        bl->addWidget(b);
        return b;
    };

    connect(addButton(QStringLiteral("新建会话"), QStringLiteral("新建会话 (Ctrl+N)")),
            &QPushButton::clicked, this, &SessionTabs::createSession);

    connect(addButton(QStringLiteral("打开会话"), QStringLiteral("打开已保存会话 (Ctrl+O)")),
            &QPushButton::clicked, this, &SessionTabs::openSessionDialog);

    connect(addButton(QStringLiteral("复制"), QStringLiteral("复制当前会话 (Ctrl+Shift+C)")),
            &QPushButton::clicked, this, &SessionTabs::copySession);

    connect(addButton(QStringLiteral("关闭"), QStringLiteral("关闭当前标签 (Ctrl+W)")),
            &QPushButton::clicked, this, &SessionTabs::closeActiveSession);

    // 删除当前会话（连同历史，不可恢复；关闭标签≠删除会话）
    connect(addButton(QStringLiteral("删除"), QStringLiteral("删除当前会话（含历史，不可恢复）")),
            &QPushButton::clicked, this, [this]() {
                const QString id = activeSessionId();
                if (id.isEmpty()) {
                    emit statusMessage(QStringLiteral("请先打开一个会话"));
                    return;
                }
                deleteSession(id);
            });

    bl->addSpacing(8);
    // 小窗 / 悬浮球：为当前会话提供显式入口
    connect(addButton(QStringLiteral("小窗"), QStringLiteral("以紧凑小窗运行当前会话")),
            &QPushButton::clicked, this, [this]() {
                const QString id = activeSessionId();
                if (id.isEmpty()) {
                    emit statusMessage(QStringLiteral("请先打开一个会话"));
                    return;
                }
                emit requestMiniWindow(id);
            });
    connect(addButton(QStringLiteral("悬浮球"), QStringLiteral("以悬浮球运行当前会话")),
            &QPushButton::clicked, this, [this]() {
                const QString id = activeSessionId();
                if (id.isEmpty()) {
                    emit statusMessage(QStringLiteral("请先打开一个会话"));
                    return;
                }
                emit requestFloatingBall(id);
            });

    bl->addSpacing(8);
    bl->addWidget(new QLabel(QStringLiteral("视图："), bar));
    m_viewCombo = new QComboBox(bar);
    m_viewCombo->addItem(QStringLiteral("简洁"));
    m_viewCombo->addItem(QStringLiteral("正常"));
    m_viewCombo->addItem(QStringLiteral("高级"));
    m_viewCombo->setFixedWidth(80);
    bl->addWidget(m_viewCombo);
    connect(m_viewCombo, &QComboBox::currentIndexChanged,
            this, &SessionTabs::onViewModeComboChanged);

    bl->addStretch(1);
    outer->addWidget(bar);
}

// ============================================================
// 页面生命周期
// ============================================================
QString SessionTabs::uniqueSessionId() const {
    const QString base = QStringLiteral("S%1").arg(QDateTime::currentMSecsSinceEpoch());
    if (!m_store)
        return base;
    if (!m_store->sessionById(base))
        return base;
    for (int i = 1; i < 1000; ++i) {
        const QString cand = QStringLiteral("%1-%2").arg(base).arg(i);
        if (!m_store->sessionById(cand))
            return cand;
    }
    return base;
}

void SessionTabs::addPageForSession(const SrtSession &session, bool activate) {
    auto *page = new SessionTabPage(session.id, m_store, this);
    const int idx = m_tabs->addTab(page, session.name);
    syncTabTitle(page);

    connect(page, &SessionTabPage::statusMessage, this, &SessionTabs::statusMessage);
    connect(page, &SessionTabPage::viewModeChanged, this, [this](SrtViewMode) {
        updateActiveBindings();
    });
    connect(page, &SessionTabPage::sessionDirty, this, [this](const QString &id) {
        if (SessionTabPage *p = pageById(id))
            syncTabTitle(p);
    });

    if (activate)
        m_tabs->setCurrentIndex(idx);

    emit sessionCountChanged(m_tabs->count());
}

void SessionTabs::syncTabTitle(SessionTabPage *page) {
    const int idx = m_tabs->indexOf(page);
    if (idx < 0)
        return;
    QString title = page->sessionName();
    if (page->pinned())
        title = kPinnedPrefix + title;
    m_tabs->setTabText(idx, title);
}

void SessionTabs::reorderTabs() {
    if (!m_store)
        return;
    // 置顶会话稳定前置：按 (pinned 降序, 原顺序) 重排
    QList<SessionTabPage *> pages;
    const int n = m_tabs->count();
    for (int i = 0; i < n; ++i)
        pages.append(qobject_cast<SessionTabPage *>(m_tabs->widget(i)));

    const QString activeId = activeSessionId();

    std::stable_sort(pages.begin(), pages.end(),
                     [](SessionTabPage *a, SessionTabPage *b) {
                         return a->pinned() && !b->pinned();
                     });

    for (int i = 0; i < pages.size(); ++i) {
        const int from = m_tabs->indexOf(pages.at(i));
        if (from != i)
            m_tabs->tabBar()->moveTab(from, i);
        syncTabTitle(pages.at(i));
    }

    if (!activeId.isEmpty()) {
        if (SessionTabPage *p = pageById(activeId))
            m_tabs->setCurrentWidget(p);
    }
}

void SessionTabs::openSession(const QString &sessionId, bool activate) {
    if (SessionTabPage *existing = pageById(sessionId)) {
        if (activate)
            m_tabs->setCurrentWidget(existing);
        return;
    }
    if (!m_store)
        return;
    const SrtSession *s = m_store->sessionById(sessionId);
    if (!s) {
        emit statusMessage(QStringLiteral("会话不存在：%1").arg(sessionId));
        return;
    }
    addPageForSession(*s, activate);
}

void SessionTabs::openSessionDialog() {
    if (!m_store)
        return;
    QStringList names;
    QStringList ids;
    for (const SrtSession &s : m_store->sessions()) {
        if (pageById(s.id))
            continue;
        names << s.name;
        ids << s.id;
    }
    if (names.isEmpty()) {
        emit statusMessage(QStringLiteral("没有可打开的会话"));
        return;
    }
    bool ok = false;
    const QString pick = QInputDialog::getItem(
        this, QStringLiteral("打开会话"), QStringLiteral("选择会话："), names, 0, false, &ok);
    if (!ok)
        return;
    openSession(ids.value(names.indexOf(pick)));
}

void SessionTabs::createSession() {
    if (!m_store || m_store->rosters().isEmpty()) {
        emit statusMessage(QStringLiteral("请先在“名单与权重”页创建名单"));
        return;
    }

    // 新建会话需显式选择名单
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("新建会话"));
    auto *form = new QFormLayout(&dlg);
    auto *nameEdit = new QLineEdit(&dlg);
    nameEdit->setPlaceholderText(QStringLiteral("会话名称"));
    form->addRow(QStringLiteral("会话名称："), nameEdit);
    auto *rosterCombo = new QComboBox(&dlg);
    for (const SrtRoster &r : m_store->rosters())
        rosterCombo->addItem(
            QStringLiteral("%1（%2人）").arg(r.name).arg(r.entrants.size()), r.id);
    form->addRow(QStringLiteral("名单："), rosterCombo);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    nameEdit->setFocus();
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QString name = nameEdit->text().trimmed();
    if (name.isEmpty()) {
        emit statusMessage(QStringLiteral("会话名称不能为空"));
        return;
    }
    createSessionWithRoster(rosterCombo->currentData().toString(), name);
}

void SessionTabs::createSessionWithRoster(const QString &rosterId, const QString &name) {
    if (!m_store)
        return;
    SrtSession s;
    s.id = uniqueSessionId();
    s.name = name.isEmpty() ? QStringLiteral("新会话") : name;
    s.mode = m_defaultMode;
    s.drawCount = m_defaultDrawCount;
    s.rosterIds = QStringList{rosterId};
    s.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    m_store->upsertSession(s);
    m_store->save();
    addPageForSession(s, true);
    emit statusMessage(QStringLiteral("已新建会话“%1”").arg(s.name));
}

void SessionTabs::copySession() {
    SessionTabPage *src = activePage();
    if (!src || !m_store)
        return;
    SrtSession s = src->session();
    s.id = uniqueSessionId();
    s.name = src->sessionName() + QStringLiteral(" 副本");
    s.pinned = false;
    s.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    m_store->upsertSession(s);
    m_store->save();
    addPageForSession(s, true);
    emit statusMessage(QStringLiteral("已复制会话“%1”").arg(src->sessionName()));
}

void SessionTabs::closeSessionById(const QString &sessionId) {
    SessionTabPage *p = pageById(sessionId);
    if (!p)
        return;
    const int idx = m_tabs->indexOf(p);
    m_tabs->removeTab(idx);
    p->deleteLater();
    emit sessionCountChanged(m_tabs->count());
    updateActiveBindings();
}

void SessionTabs::closeActiveSession() {
    if (SessionTabPage *p = activePage())
        closeSessionById(p->sessionId());
}

void SessionTabs::closeAllSessions() {
    while (m_tabs->count() > 0) {
        QWidget *w = m_tabs->widget(0);
        m_tabs->removeTab(0);
        if (w)
            w->deleteLater();
    }
    emit sessionCountChanged(0);
    updateActiveBindings();
}

void SessionTabs::deleteSession(const QString &sessionId) {
    if (!m_store)
        return;
    const SrtSession *s = m_store->sessionById(sessionId);
    if (!s)
        return;
    const QString name = s->name;
    const auto ret = QMessageBox::question(
        this, QStringLiteral("删除会话"),
        QStringLiteral("确定删除会话“%1”及其历史记录吗？此操作不可撤销。").arg(name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes)
        return;
    closeSessionById(sessionId);
    m_store->removeSession(sessionId); // 连带清理会话历史
    m_store->save();
    emit statusMessage(QStringLiteral("已删除会话“%1”").arg(name));
}

void SessionTabs::renameSession(const QString &sessionId) {
    SessionTabPage *p = pageById(sessionId);
    if (!p)
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(
        this, QStringLiteral("重命名会话"), QStringLiteral("会话名称："),
        QLineEdit::Normal, p->sessionName(), &ok);
    if (!ok || name.trimmed().isEmpty())
        return;
    p->setSessionName(name.trimmed());
    syncTabTitle(p);
}

void SessionTabs::togglePinned(const QString &sessionId) {
    SessionTabPage *p = pageById(sessionId);
    if (!p)
        return;
    SrtSession s = p->session();
    s.pinned = !s.pinned;
    if (m_store) {
        m_store->upsertSession(s);
        m_store->save();
    }
    // 重新载入页面以反映 pinned（页面持有自己的 session 副本）
    p->reloadFromStore();
    reorderTabs();
    emit statusMessage(s.pinned ? QStringLiteral("已置顶会话“%1”").arg(s.name)
                                : QStringLiteral("已取消置顶“%1”").arg(s.name));
}

void SessionTabs::setViewModeForActive(SrtViewMode mode) {
    if (SessionTabPage *p = activePage())
        p->setViewMode(mode);
}

SrtViewMode SessionTabs::activeViewMode() const {
    if (SessionTabPage *p = activePage())
        return p->viewMode();
    return SrtViewMode::Normal;
}

void SessionTabs::reloadAllPages() {
    const int n = m_tabs->count();
    for (int i = 0; i < n; ++i) {
        if (auto *p = qobject_cast<SessionTabPage *>(m_tabs->widget(i)))
            p->reloadFromStore();
    }
}

void SessionTabs::refreshAllHistoryViews() {
    const int n = m_tabs->count();
    for (int i = 0; i < n; ++i) {
        if (auto *p = qobject_cast<SessionTabPage *>(m_tabs->widget(i)))
            p->refreshHistoryView();
    }
}

void SessionTabs::setCreateDefaults(const QString &mode, int drawCount) {
    if (!mode.isEmpty())
        m_defaultMode = mode;
    if (drawCount > 0)
        m_defaultDrawCount = drawCount;
}

int SessionTabs::sessionCount() const {
    return m_tabs ? m_tabs->count() : 0;
}

int SessionTabs::activeDrawCount() const {
    if (SessionTabPage *p = activePage())
        return p->drawCount();
    return 0;
}

QString SessionTabs::activeSessionId() const {
    if (SessionTabPage *p = activePage())
        return p->sessionId();
    return QString();
}

SessionTabPage *SessionTabs::activePage() const {
    return qobject_cast<SessionTabPage *>(m_tabs ? m_tabs->currentWidget() : nullptr);
}

SessionTabPage *SessionTabs::pageById(const QString &sessionId) const {
    if (!m_tabs)
        return nullptr;
    for (int i = 0; i < m_tabs->count(); ++i) {
        auto *p = qobject_cast<SessionTabPage *>(m_tabs->widget(i));
        if (p && p->sessionId() == sessionId)
            return p;
    }
    return nullptr;
}

QStringList SessionTabs::openedSessionIds() const {
    QStringList ids;
    if (!m_tabs)
        return ids;
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (auto *p = qobject_cast<SessionTabPage *>(m_tabs->widget(i)))
            ids << p->sessionId();
    }
    return ids;
}

// ============================================================
// 交互
// ============================================================
void SessionTabs::updateActiveBindings() {
    if (!m_viewCombo)
        return;
    m_syncing = true;
    m_viewCombo->setCurrentIndex(static_cast<int>(activeViewMode()));
    m_syncing = false;
    emit activeSessionChanged(activeSessionId());
}

void SessionTabs::onCurrentChanged(int index) {
    Q_UNUSED(index);
    updateActiveBindings();
}

void SessionTabs::onViewModeComboChanged(int index) {
    if (m_syncing)
        return;
    setViewModeForActive(static_cast<SrtViewMode>(index));
    emit activeSessionChanged(activeSessionId());
}

void SessionTabs::onTabCloseRequested(int index) {
    if (auto *p = qobject_cast<SessionTabPage *>(m_tabs->widget(index)))
        closeSessionById(p->sessionId());
}

void SessionTabs::onTabContextMenu(const QPoint &pos) {
    showSessionMenu(m_tabs->tabBar()->tabAt(pos), m_tabs->tabBar()->mapToGlobal(pos));
}

// 在 globalPos 弹出会话菜单；index < 0 或该位置不是会话标签页时忽略
void SessionTabs::showSessionMenu(int index, const QPoint &globalPos) {
    if (index < 0)
        return;
    auto *page = qobject_cast<SessionTabPage *>(m_tabs->widget(index));
    if (!page)
        return;
    const QString id = page->sessionId();
    const bool isPinned = page->pinned();

    QMenu menu(this);
    menu.addAction(isPinned ? QStringLiteral("取消置顶") : QStringLiteral("置顶此会话"),
                   this, [this, id]() { togglePinned(id); });
    menu.addAction(QStringLiteral("重命名…"), this, [this, id]() { renameSession(id); });
    menu.addAction(QStringLiteral("复制会话"), this, [this]() { copySession(); });

    menu.addSeparator();
    menu.addAction(QStringLiteral("编辑名单…"), this, [this, page]() {
        emit editRosterRequested(page->session().rosterIds.value(0));
    });
    menu.addAction(QStringLiteral("切换 随机/公平"), this, [page]() { page->togglePickMode(); });
    menu.addAction(QStringLiteral("重置抽取记录"), this, [page]() { page->resetFairness(); });
    menu.addAction(QStringLiteral("历史记录（高级视图）"), this, [page, this]() {
        page->setViewMode(SrtViewMode::Advanced);
        updateActiveBindings();
        emit statusMessage(QStringLiteral("已切换到高级视图查看历史"));
    });

    menu.addSeparator();
    menu.addAction(QStringLiteral("小窗模式"), this, [this, id]() { emit requestMiniWindow(id); });
    menu.addAction(QStringLiteral("悬浮球模式"), this, [this, id]() { emit requestFloatingBall(id); });

    menu.addSeparator();
    menu.addAction(QStringLiteral("关闭此会话"), this, [this, id]() { closeSessionById(id); });
    menu.addAction(QStringLiteral("关闭其他会话"), this, [this, id]() {
        const int n = m_tabs->count();
        QStringList others;
        for (int i = 0; i < n; ++i) {
            if (auto *p = qobject_cast<SessionTabPage *>(m_tabs->widget(i))) {
                if (p->sessionId() != id)
                    others << p->sessionId();
            }
        }
        for (const QString &other : others)
            closeSessionById(other);
    });
    menu.addAction(QStringLiteral("关闭全部会话"), this, [this]() { closeAllSessions(); });

    menu.addSeparator();
    QAction *del = menu.addAction(QStringLiteral("删除会话…"),
                                  this, [this, id]() { deleteSession(id); });

    menu.exec(globalPos);
    Q_UNUSED(del);
}

bool SessionTabs::eventFilter(QObject *watched, QEvent *event) {
    // 左键单击「已经是当前页」的标签时也弹出会话菜单：给右键之外一个显式入口。
    // 按下的瞬间记录，避免点到别的标签时（会立即切换 current）误弹。
    if (watched == m_tabs->tabBar()) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            const int idx = m_tabs->tabBar()->tabAt(me->position().toPoint());
            m_pressOnCurrentTab =
                me->button() == Qt::LeftButton && idx >= 0 && idx == m_tabs->currentIndex();
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto *me = static_cast<QMouseEvent *>(event);
            const bool wasCurrent = m_pressOnCurrentTab;
            m_pressOnCurrentTab = false;
            const QPoint p = me->position().toPoint();
            if (wasCurrent && me->button() == Qt::LeftButton &&
                m_tabs->tabBar()->tabAt(p) == m_tabs->currentIndex())
                showSessionMenu(m_tabs->currentIndex(), m_tabs->tabBar()->mapToGlobal(p));
        }
    }
    return QWidget::eventFilter(watched, event);
}
