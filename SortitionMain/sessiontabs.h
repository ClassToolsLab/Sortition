/**
 * @file sessiontabs.h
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
#ifndef SESSIONTABS_H
#define SESSIONTABS_H

#include "SortitionCore/SrtDomain.h"

#include <QStringList>
#include <QWidget>

class QComboBox;
class QTabWidget;
class SessionTabPage;

namespace srt {
class SrtStore;
}

// 会话标签容器（移植自 QRandomPicker 的「每个会话一个标签页」主窗口）。
//   - 顶部工具栏：新建 / 打开 / 复制 / 关闭 / 视图模式 / 编辑名单（小窗·悬浮球见后续步骤）；
//   - 中部 QTabWidget：每个标签承载一个 SessionTabPage；
//   - 右键菜单：置顶、重命名、复制、编辑名单、切换随机/公平、重置记录、历史、关闭/删除；
//   - 会话状态由 SessionTabPage 即时写回 SrtStore（关闭标签不弹保存询问）。
class SessionTabs : public QWidget {
    Q_OBJECT
public:
    explicit SessionTabs(srt::SrtStore *store, QWidget *parent = nullptr);

    QString activeSessionId() const;
    SessionTabPage *activePage() const;
    SessionTabPage *pageById(const QString &sessionId) const;
    [[nodiscard]] QStringList openedSessionIds() const;  // 当前打开的全部会话（用于下次启动恢复）
    srt::SrtViewMode activeViewMode() const;
    [[nodiscard]] int sessionCount() const;
    [[nodiscard]] int activeDrawCount() const;

    // 新建会话的默认参数（来自 WConfig 偏好）
    void setCreateDefaults(const QString &mode, int drawCount);

    void openSession(const QString &sessionId, bool activate = true);
    void openSessionDialog();      // 交互式选择并打开已保存会话
    void createSession();          // 交互式新建
    void createSessionWithRoster(const QString &rosterId, const QString &name);
    void copySession();
    void closeSessionById(const QString &sessionId);
    void closeAllSessions();
    void deleteSession(const QString &sessionId);   // 不可逆删除（含历史）
    void renameSession(const QString &sessionId);
    void togglePinned(const QString &sessionId);
    void setViewModeForActive(srt::SrtViewMode mode);
    void reloadAllPages();
    void refreshAllHistoryViews();  // 总历史被清空后同步各页底部历史/统计

public slots:
    void closeActiveSession();

signals:
    void statusMessage(const QString &msg);
    void activeSessionChanged(const QString &sessionId);
    void sessionCountChanged(int count);
    void requestMiniWindow(const QString &sessionId);
    void requestFloatingBall(const QString &sessionId);
    void editRosterRequested(const QString &rosterId);

private slots:
    void onTabCloseRequested(int index);
    void onCurrentChanged(int index);
    void onTabContextMenu(const QPoint &pos);
    void onViewModeComboChanged(int index);

private:
    // 左键单击「已是当前页」的会话标签时也弹出会话菜单
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showSessionMenu(int index, const QPoint &globalPos);

    void buildToolbar(class QVBoxLayout *outer);
    void addPageForSession(const srt::SrtSession &session, bool activate = true);
    void syncTabTitle(SessionTabPage *page);
    void reorderTabs();
    void updateActiveBindings();
    [[nodiscard]] QString uniqueSessionId() const;

    srt::SrtStore *m_store = nullptr;
    QTabWidget *m_tabs = nullptr;
    QComboBox *m_viewCombo = nullptr;
    QString m_defaultMode = QStringLiteral("random");
    int m_defaultDrawCount = 3;
    bool m_syncing = false;
    bool m_pressOnCurrentTab = false;  // 本次左键按下是否落在当前标签上
};

#endif // SESSIONTABS_H
