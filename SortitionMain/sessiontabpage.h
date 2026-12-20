/**
 * @file sessiontabpage.h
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
#ifndef SESSIONTABPAGE_H
#define SESSIONTABPAGE_H

#include "SortitionCore/SrtDomain.h"
#include "SortitionCore/SrtEngine.h"
#include "SortitionCore/SrtStorage.h"

#include <QStringList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTextBrowser;

// 单个会话的抽取页面（移植自 QRandomPicker 的 TabPage）。
//   - 左：参与人列表 + 底部计数/模式选择 + 模式参数；
//   - 右：结果区 + 控制条（- -- + ++ / 开始抽取）；
//   - 底（高级模式）：抽取历史（按批次）+ 统计信息；
//   - 每个页面持有私有 SrtEngine，实现会话级公平轮次与动态权重；
//   - 视图模式 简洁/正常/高级 控制面板显隐，并作为会话偏好持久化。
class SessionTabPage : public QWidget {
    Q_OBJECT
public:
    SessionTabPage(const QString &sessionId, srt::SrtStore *store, QWidget *parent = nullptr);

    [[nodiscard]] QString sessionId() const { return m_sessionId; }
    [[nodiscard]] QString sessionName() const { return m_session.name; }
    [[nodiscard]] srt::SrtSession session() const { return m_session; }
    void setSessionName(const QString &name);

    [[nodiscard]] srt::SrtViewMode viewMode() const;
    void setViewMode(srt::SrtViewMode mode);
    [[nodiscard]] bool pinned() const { return m_session.pinned; }

    void reloadFromStore();   // 重新读取会话与名单并刷新界面
    void performDraw();
    void setDrawCount(int count);
    [[nodiscard]] int drawCount() const { return m_drawCount; }
    [[nodiscard]] QStringList lastPicked() const { return m_lastPicked; }
    [[nodiscard]] int entrantCount() const;
    void togglePickMode();    // 随机 <-> 公平
    void resetFairness();
    void clearSessionHistory();
    void refreshHistoryView();  // 刷新底部「抽取历史 / 统计」（总历史清空后同步）

    void syncEngineSnapshotToSession();   // 引擎状态 -> 会话（供持久化）
    void loadEngineSnapshotFromSession(); // 会话 -> 引擎
    void markDirty();                     // 写回 store 并通知容器

signals:
    void viewModeChanged(srt::SrtViewMode mode);
    void sessionDirty(const QString &sessionId);
    void drawPerformed(const QStringList &picked);
    void countChanged(int count);
    void statusMessage(const QString &msg);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void initUI();
    void applyViewMode(srt::SrtViewMode mode);
    void refreshNames();
    void refreshCountLabel();
    void refreshControls();
    void refreshHistoryPanel();
    void refreshStatsPanel();
    void refreshWeightPanel();   // 权重明细：基准权重 / 累计中签 / 动态公平权重 / 最终权重
    void refreshModeStateLabel();// 显示当前实际生效的抽取方式
    void clearDynamicWeights();  // 清空动态加权参数（累计中签次数），恢复为基准权重
    void updateNameListColors();
    void updateModeParams();

    [[nodiscard]] QString rosterKey() const;
    [[nodiscard]] srt::SrtRoster currentRoster() const;
    [[nodiscard]] srt::SrtMode currentMode() const;
    [[nodiscard]] int drawCountCap() const;   // 抽取人数上限（公平模式按本轮剩余）
    [[nodiscard]] int defaultPerGroup() const; // 分组“每组人数”未设置时的默认值
    [[nodiscard]] bool isRoundDedup() const;   // 公平模式即“每人一轮”的去重抽取
    [[nodiscard]] bool weightedEnabled() const; // 「加权」开关是否开启
    [[nodiscard]] bool decayEnabled() const;   // 「动态衰减」开关是否开启（关=固定权重）
    [[nodiscard]] bool groupedEnabled() const;  // 「分组」开关是否开启
    [[nodiscard]] bool replacementEnabled() const; // 「有放回」是否生效（随机/加权）
    [[nodiscard]] QString buildGroupedResultHtml(const QStringList &names) const;
    [[nodiscard]] int batchCount() const;

    [[nodiscard]] QString buildResultHtml(const QStringList &names) const;
    [[nodiscard]] QString buildListResultHtml(const QStringList &names) const;
    [[nodiscard]] bool useListView() const;              // 当前是否以列表形式呈现结果
    [[nodiscard]] QString resultHtml(const QStringList &names) const; // 按当前呈现方式生成结果
    void displayResult(const QStringList &names);
    void displayPlaceholder(const QString &text);

    void onModeChanged();
    void onModeParamsChanged();      // 模式参数变更 -> 写入会话并持久化
    void loadModeParamsFromSession(); // 会话 -> 模式参数控件
    void onPickCountStep(int delta);
    void onRosterChanged(int index);   // 切换会话绑定名单

    QString m_sessionId;
    srt::SrtStore *m_store = nullptr;
    srt::SrtSession m_session;
    srt::SrtEngine m_pageEngine;   // 本会话私有引擎（公平轮次 / 动态权重）

    int m_drawCount = 3;
    QStringList m_lastPicked;

    static constexpr int kFontSize = 22;

    // 左面板
    QComboBox *m_rosterCombo = nullptr;   // 会话绑定的名单（可切换）
    QListWidget *m_nameList = nullptr;
    QLabel *m_countLabel = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QWidget *m_leftPanel = nullptr;

    // 模式参数：随机 / 公平两种模式共用一组开关（分组 / 加权）
    QWidget *m_paramsPanel = nullptr;
    QPushButton *m_weightedCheck = nullptr;    // 加权开关
    QPushButton *m_groupCheck = nullptr;       // 分组开关（仅影响结果呈现）
    QCheckBox *m_dynamicWeightCheck = nullptr; // 动态衰减开关（加权时决定固定/动态权重）
    QWidget *m_perGroupRow = nullptr;          // 「每组人数」整行（仅分组开启时可见）
    QSpinBox *m_perGroupSpin = nullptr;        // 分组：每组人数
    QCheckBox *m_replacementCheck = nullptr;   // 加权：有放回
    QLabel *m_modeStateLabel = nullptr;        // 当前使用模式：随机/公平/固定权重/动态权重

    // 右面板
    QTextBrowser *m_resultBrowser = nullptr;
    QLabel *m_pickCountLabel = nullptr;
    QPushButton *m_btnDec = nullptr;
    QPushButton *m_btnBigDec = nullptr;
    QPushButton *m_btnInc = nullptr;
    QPushButton *m_btnBigInc = nullptr;
    QPushButton *m_btnPick = nullptr;
    QCheckBox *m_listViewCheck = nullptr;   // 列表形式呈现结果（仅高级视图可见）

    // 右侧权重面板（高级模式）：固定宽度、占满竖直
    QWidget *m_weightSide = nullptr;   // 分隔线 + 权重面板的整体容器
    QWidget *m_weightPanel = nullptr;

    // 底部面板（高级模式）
    QWidget *m_bottomPanel = nullptr;
    QListWidget *m_historyList = nullptr;
    QTableWidget *m_weightDetail = nullptr;
    QLabel *m_statNames = nullptr;
    QLabel *m_statPicks = nullptr;
    QLabel *m_statFair = nullptr;
};

#endif // SESSIONTABPAGE_H
