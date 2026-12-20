/**
 * @file sortitionmainwindow.h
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
#ifndef SORTITIONMAINWINDOW_H
#define SORTITIONMAINWINDOW_H

#include "SortitionCore/SrtEngine.h"
#include "SortitionCore/SrtStorage.h"

#include "WECore/metadata/wmetadocument.h"

#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include <QStringList>

class QAction;
class QActionGroup;
class QComboBox;
class QCloseEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QDoubleSpinBox;
class QSpinBox;
class QStackedWidget;
class QTableWidget;
class QTableWidgetItem;
class QTextBrowser;
class QUrl;
class NavSideBar;
class SessionTabs;
class MiniWindow;
class FloatingBall;

namespace we::config {
class WConfig;
class WConfigTemplate;
class WConfigWidget;
}

namespace srt {
class ISortitionKernel;
}

// Sortition 主窗口（主插件提供的界面）。
//   - 导航：72px 侧边栏 + QStackedWidget 内容区；
//   - 抽取页沿用 QRandomPicker 的 TabPage 布局（左名单 / 右结果与控制 / 底部历史与统计）；
//   - 设置入口改为 WECore 的 WConfig 设置对话框，并把本插件配置作为子配置挂载进去。
class SortitionMainWindow : public QMainWindow {
    Q_OBJECT
public:
    // dataDir：本插件数据目录（统一存储根 <模块目录>/data/<local-uuid>/data/），所有数据文件都放在其中
    explicit SortitionMainWindow(srt::ISortitionKernel *kernel,
                                 const QString &dataDir, bool standalone,
                                 QWidget *parent = nullptr);
    ~SortitionMainWindow() override;

    void refreshStatus();
    void refreshRosterCombo();

    // 由框架选举结果决定：只有被选为主控件时才允许显示/进入小窗或悬浮球
    void setMainWidget(bool value);



    // URL 快捷方式入口：sortition（主窗口）/ sortition?mode=mini（小窗）/
    // sortition?mode=ball（悬浮球）。
    void showFromUrl(const QUrl &url);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onSelectRoster(int index);
    void onRosterHeaderDoubleClicked(int column);  // 双击表头：整列变成批量编辑框
    void onSaveRoster();
    void onNewRoster();
    void onDeleteRoster();
    void onImportSharedRoster();
    void onExportSharedRoster();
    void onDrawPrizes();
    void onAddPrizeRow();
    void onDeletePrizeRow();
    void onResetPrizeStock();
    void onSetStockAsTemplate();   // 以当前“本次剩余”为初始库存，新建一份模板库清单
    void onPrizeTableItemChanged(QTableWidgetItem *item);
    void onSelectPrizeList(int index);
    void onNewPrizeList();
    void onDeletePrizeList();
    void onRunPortionDemo();
    void onClearHistory();
    void onSidebarItemActivated(int index);
    void onRequestMiniWindow(const QString &sessionId);
    void onRequestFloatingBall(const QString &sessionId);
    void updatePortionControls();   // 分份参数随模式/名单联动

private:
    srt::ISortitionKernel *m_kernel;
    // 是否被框架选举为主控件；非主控件时不显示任何窗口（避免多个主界面并存）
    bool m_isMainWidget = true;
    bool m_standalone = false;
    srt::SrtEngine m_engine;
    srt::SrtStore m_store;
    srt::SrtRoster m_currentRoster;
    // 名单页“未保存修改”标记：表格编辑后置位，切换档案、新建、删除、保存前据此提示
    bool m_rosterTableDirty = false;

    void populateRosterTable();
    void syncRosterFromTable();                     // 表格 -> 当前名单（姓名 / 分组 / 权重）
    void markRosterClean();                         // 保存或载入后清除“未保存修改”标记
    bool hasUnappliedRosterEdits() const;           // 表格是否有未保存的改动
    bool confirmDiscardRosterEdits(const QString &action); // 有改动时先确认，返回 false 表示取消
    // 双击表头后的整列批量编辑框：提交 = 写回该列，取消 = 丢弃
    void finishRosterColumnEdit(bool commit);
    void refreshHistoryList();
    void refreshAuxRosterCombos();  // 奖品页 / 分份页的名单下拉
    void saveFloatingBallPos(const QPoint &pos);  // 悬浮球位置持久化（WMetaDocument 只支持 JSON 原生类型）
    QPoint floatingBallPos() const;               // 读取上次悬浮球位置（未保存过返回 (-1,-1)）

    // 奖品清单（全局“模板库”，抽取不改动它）
    void initPrizeLists();                       // 启动时：无清单则播种，并载入当前清单
    void refreshPrizeListCombo();
    void loadPrizeListIntoTable(const QString &id);
    void commitPrizeTable();                     // 把表格写回当前清单（模板库）并保存
    QList<srt::SrtPrize> prizesFromTable() const;
    void writePrizesToTable(const QList<srt::SrtPrize> &prizes);
    // “本次库存”副本：抽取只扣减它，模板库保持不变；副本仅本次运行有效
    void resetPrizeRuntimeStock();               // 从当前模板库的初始库存重置副本
    void refreshPrizeStockColumn();              // 刷新表格中的“本次剩余”列
    int runtimeStock(const QString &prizeId) const;
    bool prizeStockDirty() const;                // “本次剩余”是否已偏离模板库初始库存

    void scheduleStartupMode(); // 延后到 show() 之后应用启动界面/窗口模式
    void applyStartupMode();
    void showMainWindow();   // 从小窗/悬浮球返回时恢复主界面

    // 分层页面构建（侧边栏 5 个内容页）
    QWidget *buildRosterPage();
    QWidget *buildDrawPage();
    QWidget *buildPrizePage();
    QWidget *buildPortionPage();
    QWidget *buildHistoryPage();

    // 设置页（内嵌到内容区，不再新开窗口）
    QWidget *buildSettingsPage();
    void registerSettingsGroups();  // 在 Sortition 子配置的根视图上注册合并分组

    // WECore WConfig 设置（config/config.json + Sortition 子配置）
    void initSortitionConfig();
    void applyPreferences();
    void savePreferences();
    void persistWindowGeometry();
    void restoreWindowGeometry();
    bool selectSessionById(const QString &id);
    // 插件数据目录下的文件绝对路径；目录不可用时回退到 AppDataLocation
    QString dataFilePath(const QString &fileName) const;
    QString metaFilePath() const;

    QString m_dataDir;                                 // 插件数据目录（统一存储根下的 data/）
    we::WMetaDocument m_meta;                          // 窗口几何 / 上次会话（非用户可见设置）
    we::config::WConfig *m_config = nullptr;           // 宿主配置：框架全局 WConfig（config/config.json）
    we::config::WConfig *m_sortitionConfig = nullptr;  // 本插件子配置：data/config.json（挂载以共享设置界面）
    we::config::WConfigTemplate *m_sortitionTemplate = nullptr;

    QLabel *m_statusLabel = nullptr;

    // 导航
    NavSideBar *m_sidebar = nullptr;
    QStackedWidget *m_stack = nullptr;

    // 会话管理
    // （会话切换由「抽取人员」页的会话标签承担；名单页只管名单）

    // 名单与权重页
    QComboBox *m_rosterCombo = nullptr;
    QLineEdit *m_rosterNameEdit = nullptr;
    QTableWidget *m_weightTable = nullptr;
    QPlainTextEdit *m_columnEditor = nullptr;   // 表头双击产生的整列编辑框
    int m_columnEditIndex = -1;                 // 正在批量编辑的列

    // 抽取页：会话标签容器（每个会话一个 SessionTabPage）
    SessionTabs *m_sessionTabs = nullptr;
    QPointer<MiniWindow> m_miniWindow;      // 小窗模式（常驻置顶浮窗）
    QPointer<FloatingBall> m_floatingBall;  // 悬浮球模式

    // 奖品抽取页
    QComboBox *m_prizeListCombo = nullptr;    // 奖品模板库（多份档案，可切换）
    QComboBox *m_prizeRosterCombo = nullptr;  // 中奖者来源名单（可切换）
    QString m_currentPrizeListId;             // 当前正在编辑的奖品模板库 id
    QTableWidget *m_prizeTable = nullptr;
    QSpinBox *m_prizeCountSpin = nullptr;
    QTextBrowser *m_prizeResult = nullptr;
    QHash<QString, int> m_prizeRuntimeStock;  // 奖品 id -> 本次剩余库存（不落盘）

    // 分份页
    QComboBox *m_portionModeCombo = nullptr;    // 0=平均 1=随机
    QComboBox *m_portionRosterCombo = nullptr;  // 绑定名单（份数=名单人数），可空
    QDoubleSpinBox *m_totalSpin = nullptr;
    QSpinBox *m_portionCountSpin = nullptr;
    QDoubleSpinBox *m_minPartSpin = nullptr;    // 随机：每份最小
    QDoubleSpinBox *m_maxPartSpin = nullptr;    // 随机：每份最大
    QDoubleSpinBox *m_unitSpin = nullptr;
    QLabel *m_portionHint = nullptr;
    QTextBrowser *m_resultList = nullptr;

    // 历史页
    QTextBrowser *m_historyList = nullptr;

    // 设置页（内嵌）
    we::config::WConfigWidget *m_settingsWidget = nullptr;
};

#endif // SORTITIONMAINWINDOW_H