/**
 * @file sessiontabpage.cpp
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
#include "sessiontabpage.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QKeySequence>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

#include <algorithm>

using namespace srt;

namespace {

// 左面板固定宽度（QRandomPicker 为 147，这里略宽以容纳模式选择；
// 底栏还要放下“公平剩余 12/30”这样的计数文本，过窄会被裁切）
constexpr int kLeftWidth = 210;
constexpr int kBarHeight = 44;
// 高级模式下右侧「权重明细」面板的固定宽度
constexpr int kWeightWidth = 260;
// 有放回时允许抽取次数超过名单人数（同一人可重复中签），给一个不至于失控的上限
constexpr int kMaxDrawCount = 999;

// 只需「随机」「公平」两种模式：「加权」「分组」已改为参数区里的开关，
// 可分别叠加在两种模式之上。下拉索引与枚举值不再一一对应，转换一律经此完成。
constexpr SrtMode kModeOrder[] = {SrtMode::Random, SrtMode::Fair};
constexpr int kModeCount = int(sizeof(kModeOrder) / sizeof(kModeOrder[0]));

int modeToComboIndex(SrtMode mode) {
    for (int i = 0; i < kModeCount; ++i)
        if (kModeOrder[i] == mode)
            return i;
    return 0;
}

SrtMode modeFromComboIndex(int index) {
    return (index >= 0 && index < kModeCount) ? kModeOrder[index] : SrtMode::Random;
}

// 结果区占位提示
QString placeholderHtml(const QString &text) {
    return QStringLiteral(
               "<div style='color:#999999;text-align:center;margin-top:60px;"
               "font-size:14px;'>%1</div>")
        .arg(text.toHtmlEscaped());
}

// 1px 竖向分隔线
QFrame *makeVDivider(QWidget *parent) {
    auto *line = new QFrame(parent);
    line->setFrameShape(QFrame::NoFrame);
    line->setFixedWidth(1);
    line->setStyleSheet(QStringLiteral("background-color:#CCCCCC;"));
    return line;
}

} // namespace

SessionTabPage::SessionTabPage(const QString &sessionId, SrtStore *store, QWidget *parent)
    : QWidget(parent), m_sessionId(sessionId), m_store(store) {
    const SrtSession *s = m_store ? m_store->sessionById(sessionId) : nullptr;
    if (s)
        m_session = *s;
    m_drawCount = m_session.drawCount > 0 ? m_session.drawCount : 3;

    initUI();
    loadEngineSnapshotFromSession();
    refreshNames();
    applyViewMode(viewMode());
}

// ============================================================
// 界面构建
// ============================================================
void SessionTabPage::initUI() {
    // 最外层：左侧内容区（主区域 + 底部历史/统计）+ 高级模式的右侧权重栏
    auto *contentRow = new QHBoxLayout();
    contentRow->setContentsMargins(0, 0, 0, 0);
    contentRow->setSpacing(0);

    auto *center = new QVBoxLayout();
    center->setContentsMargins(0, 0, 0, 0);
    center->setSpacing(0);
    contentRow->addLayout(center, 1);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addLayout(contentRow, 1);

    auto *mainRow = new QHBoxLayout();
    mainRow->setContentsMargins(0, 0, 0, 0);
    mainRow->setSpacing(0);
    center->addLayout(mainRow, 1);

    // ---------- 左面板 ----------
    m_leftPanel = new QWidget(this);
    m_leftPanel->setMaximumWidth(kLeftWidth);
    auto *leftLayout = new QVBoxLayout(m_leftPanel);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(0);

    // 会话绑定的名单：可见且可切换
    {
        auto *rosterBar = new QWidget(m_leftPanel);
        rosterBar->setFixedHeight(34);
        auto *rl = new QHBoxLayout(rosterBar);
        rl->setContentsMargins(8, 4, 8, 4);
        rl->setSpacing(6);
        rl->addWidget(new QLabel(QStringLiteral("名单"), rosterBar));
        m_rosterCombo = new QComboBox(rosterBar);
        rl->addWidget(m_rosterCombo, 1);
        leftLayout->addWidget(rosterBar);
    }

    m_nameList = new QListWidget(m_leftPanel);
    m_nameList->setFrameShape(QFrame::NoFrame);
    m_nameList->setSelectionMode(QAbstractItemView::NoSelection);
    leftLayout->addWidget(m_nameList, 1);

    // 模式参数：随机 / 公平 共用一组开关——「分组」「加权」可按需叠加在任一模式上
    m_paramsPanel = new QWidget(m_leftPanel);
    // 高度随可见行自适应（分组/加权/公平各开关会增减行），避免固定高度留下大片空白
    m_paramsPanel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    {
        auto *l = new QVBoxLayout(m_paramsPanel);
        l->setContentsMargins(8, 4, 8, 4);
        l->setSpacing(4);

        // 当前实际生效的抽取方式：随机 / 公平 / 固定权重 / 动态权重
        m_modeStateLabel = new QLabel(m_paramsPanel);
        l->addWidget(m_modeStateLabel);

        // 开关按钮工厂：勾选态的强调色由 WSkyStyle 统一提供
        auto makeToggle = [](const QString &text, const QString &tip, QWidget *parent) {
            auto *b = new QPushButton(text, parent);
            b->setCheckable(true);
            b->setToolTip(tip);
            return b;
        };

        // 第一行：两个可选开关
        auto *toggleRow = new QHBoxLayout();
        toggleRow->setSpacing(6);
        m_weightedCheck = makeToggle(
            QStringLiteral("加权"),
            QStringLiteral("按权重抽取（权重 = 基准权重 × 动态公平权重）。\n"
                           "随机：加权随机；公平：在每轮剩余人选中按权重选取"),
            m_paramsPanel);
        m_groupCheck = makeToggle(
            QStringLiteral("分组"),
            QStringLiteral("把本次抽取结果按「每组人数」切成若干组展示；\n"
                           "与公平模式叠加时，分组内的人同样参与轮次去重"),
            m_paramsPanel);
        toggleRow->addWidget(m_weightedCheck, 1);
        toggleRow->addWidget(m_groupCheck, 1);
        l->addLayout(toggleRow);

        // 第二行：动态衰减（仅“加权”开启时出现）+ 有放回（公平模式下隐藏）
        auto *decayRow = new QHBoxLayout();
        decayRow->setSpacing(10);
        m_dynamicWeightCheck = new QCheckBox(QStringLiteral("动态衰减"), m_paramsPanel);
        m_dynamicWeightCheck->setToolTip(QStringLiteral(
            "开启：动态权重 = 基准权重 × 1/(1+累计中签次数)，中签越多权重越低；\n"
            "关闭：固定权重 = 仅用基准权重，不随中签次数变化"));
        decayRow->addWidget(m_dynamicWeightCheck);
        m_replacementCheck = new QCheckBox(QStringLiteral("有放回"), m_paramsPanel);
        m_replacementCheck->setToolTip(QStringLiteral(
            "允许一次抽取里同一人重复中签（抽取次数可超过名单人数）；\n"
            "关闭则批次内不重复，抽取次数上限为名单人数"));
        decayRow->addWidget(m_replacementCheck);
        decayRow->addStretch();
        l->addLayout(decayRow);

        // 第三行：每组人数（仅“分组”开启时出现）
        m_perGroupRow = new QWidget(m_paramsPanel);
        auto *pr = new QHBoxLayout(m_perGroupRow);
        pr->setContentsMargins(0, 0, 0, 0);
        pr->setSpacing(6);
        pr->addWidget(new QLabel(QStringLiteral("每组人数"), m_perGroupRow));
        m_perGroupSpin = new QSpinBox(m_perGroupRow);
        m_perGroupSpin->setRange(1, 999);
        m_perGroupSpin->setValue(1);
        pr->addWidget(m_perGroupSpin, 1);
        l->addWidget(m_perGroupRow);
    }
    leftLayout->addWidget(m_paramsPanel);

    // 左底：计数 + 模式选择
    auto *leftBar = new QWidget(m_leftPanel);
    leftBar->setFixedHeight(kBarHeight);
    auto *leftBarLayout = new QHBoxLayout(leftBar);
    leftBarLayout->setContentsMargins(8, 6, 8, 6);
    leftBarLayout->setSpacing(6);
    m_countLabel = new QLabel(QStringLiteral("0/0"), leftBar);
    leftBarLayout->addWidget(m_countLabel);
    leftBarLayout->addStretch();
    m_modeCombo = new QComboBox(leftBar);
    m_modeCombo->addItem(QStringLiteral("随机"));
    m_modeCombo->addItem(QStringLiteral("公平"));
    m_modeCombo->setFixedWidth(76);
    leftBarLayout->addWidget(m_modeCombo);
    leftLayout->addWidget(leftBar);
    mainRow->addWidget(m_leftPanel);

    // 分隔线
    mainRow->addWidget(makeVDivider(this));

    // ---------- 右面板 ----------
    auto *rightPanel = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(0);

    m_resultBrowser = new QTextBrowser(rightPanel);
    m_resultBrowser->setOpenExternalLinks(false);
    m_resultBrowser->setReadOnly(true);
    m_resultBrowser->setFrameShape(QFrame::NoFrame);
    {
        QFont f = m_resultBrowser->font();
        f.setFamily(QStringLiteral("Microsoft YaHei"));
        f.setPointSize(kFontSize);
        m_resultBrowser->setFont(f);
    }
    m_resultBrowser->setHtml(placeholderHtml(QStringLiteral("等待抽取...")));
    m_resultBrowser->installEventFilter(this);
    rightLayout->addWidget(m_resultBrowser, 1);

    // 控制条：- -- + ++ / 开始抽取
    auto *controlBar = new QWidget(rightPanel);
    controlBar->setFixedHeight(kBarHeight);
    auto *controlLayout = new QHBoxLayout(controlBar);
    controlLayout->setContentsMargins(8, 6, 8, 6);
    controlLayout->setSpacing(6);

    controlLayout->addWidget(new QLabel(QStringLiteral("抽取人数："), controlBar));
    m_btnBigDec = new QPushButton(QStringLiteral("--"), controlBar);
    m_btnDec = new QPushButton(QStringLiteral("-"), controlBar);
    m_pickCountLabel = new QLabel(QStringLiteral("3"), controlBar);
    m_btnInc = new QPushButton(QStringLiteral("+"), controlBar);
    m_btnBigInc = new QPushButton(QStringLiteral("++"), controlBar);
    for (QPushButton *b : {m_btnBigDec, m_btnDec, m_btnInc, m_btnBigInc})
        b->setFixedSize(32, 32);
    m_pickCountLabel->setMinimumWidth(32);
    m_pickCountLabel->setAlignment(Qt::AlignCenter);
    controlLayout->addWidget(m_btnBigDec);
    controlLayout->addWidget(m_btnDec);
    controlLayout->addWidget(m_pickCountLabel);
    controlLayout->addWidget(m_btnInc);
    controlLayout->addWidget(m_btnBigInc);

    // 结果呈现方式：仅高级视图可切换「网格 / 列表」
    controlLayout->addStretch(1);
    m_listViewCheck = new QCheckBox(QStringLiteral("列表显示"), controlBar);
    m_listViewCheck->setToolTip(QStringLiteral(
        "勾选后把抽取结果按列表逐行展示，取消则按网格平铺（仅高级视图可切换）"));
    controlLayout->addWidget(m_listViewCheck);

    m_btnPick = new QPushButton(QStringLiteral("开始抽取"), controlBar);
    m_btnPick->setObjectName(QStringLiteral("primaryButton"));
    m_btnPick->setFixedHeight(32);
    m_btnPick->setShortcut(QKeySequence(QStringLiteral("Ctrl+Return")));
    m_btnPick->setToolTip(QStringLiteral("开始抽取（Ctrl+Enter）"));
    controlLayout->addWidget(m_btnPick, 1);
    rightLayout->addWidget(controlBar);

    mainRow->addWidget(rightPanel, 1);

    // ---------- 右侧权重明细（高级模式）：固定宽度，占满整个内容区高度 ----------
    m_weightSide = new QWidget(this);
    auto *sideLayout = new QHBoxLayout(m_weightSide);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    sideLayout->setSpacing(0);
    sideLayout->addWidget(makeVDivider(m_weightSide));
    m_weightPanel = new QWidget(m_weightSide);
    m_weightPanel->setFixedWidth(kWeightWidth);
    auto *weightLayout = new QVBoxLayout(m_weightPanel);
    weightLayout->setContentsMargins(8, 6, 8, 6);
    weightLayout->setSpacing(4);
    auto *weightHeaderRow = new QHBoxLayout();
    weightHeaderRow->setSpacing(6);
    auto *weightHeader = new QLabel(QStringLiteral("权重明细"), m_weightPanel);
    weightHeader->setToolTip(QStringLiteral(
        "最终权重 = 基准权重 × 动态公平权重；动态公平权重 = 1/(1+累计中签次数)，"
        "中签越多越低（仅“加权”抽取时参与决定抽谁）"));
    weightHeaderRow->addWidget(weightHeader);
    weightHeaderRow->addStretch();
    auto *btnClearWeights = new QPushButton(QStringLiteral("清空"), m_weightPanel);
    btnClearWeights->setToolTip(QStringLiteral(
        "清空所有人的累计中签次数，动态公平权重全部恢复为 1.0（最终权重 = 基准权重）；"
        "不影响公平轮次"));
    weightHeaderRow->addWidget(btnClearWeights);
    weightLayout->addLayout(weightHeaderRow);
    m_weightDetail = new QTableWidget(0, 5, m_weightPanel);
    m_weightDetail->setHorizontalHeaderLabels(
        {QStringLiteral("姓名"), QStringLiteral("基准权重"), QStringLiteral("中签"),
         QStringLiteral("动态权重"), QStringLiteral("最终权重")});
    m_weightDetail->verticalHeader()->setVisible(false);
    m_weightDetail->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_weightDetail->setSelectionMode(QAbstractItemView::NoSelection);
    m_weightDetail->setFrameShape(QFrame::NoFrame);
    // 姓名整体展示，不折行
    m_weightDetail->setWordWrap(false);
    m_weightDetail->setTextElideMode(Qt::ElideNone);
    m_weightDetail->horizontalHeader()->setHighlightSections(false);
    m_weightDetail->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c = 1; c < 5; ++c)
        m_weightDetail->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    weightLayout->addWidget(m_weightDetail, 1);
    sideLayout->addWidget(m_weightPanel);

    // ---------- 底部面板（高级模式）：抽取历史 + 统计 ----------
    m_bottomPanel = new QWidget(this);
    m_bottomPanel->setMaximumHeight(160);
    auto *bottomLayout = new QHBoxLayout(m_bottomPanel);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(0);

    auto *historyWidget = new QWidget(m_bottomPanel);
    auto *historyLayout = new QVBoxLayout(historyWidget);
    historyLayout->setContentsMargins(8, 6, 8, 6);
    historyLayout->setSpacing(4);
    auto *historyHeader = new QHBoxLayout();
    historyHeader->addWidget(new QLabel(QStringLiteral("抽取历史"), historyWidget));
    historyHeader->addStretch();
    auto *btnClear = new QPushButton(QStringLiteral("清空"), historyWidget);
    historyHeader->addWidget(btnClear);
    historyLayout->addLayout(historyHeader);
    m_historyList = new QListWidget(historyWidget);
    historyLayout->addWidget(m_historyList, 1);
    bottomLayout->addWidget(historyWidget, 1);

    auto *statsWidget = new QWidget(m_bottomPanel);
    statsWidget->setMaximumWidth(220);
    auto *statsLayout = new QVBoxLayout(statsWidget);
    statsLayout->setContentsMargins(10, 8, 10, 8);
    statsLayout->setSpacing(4);
    statsLayout->addWidget(new QLabel(QStringLiteral("统计信息"), statsWidget));
    m_statNames = new QLabel(QStringLiteral("总人数：0"), statsWidget);
    m_statPicks = new QLabel(QStringLiteral("累计抽取：0 批"), statsWidget);
    m_statFair = new QLabel(QStringLiteral("公平模式剩余：-"), statsWidget);
    statsLayout->addWidget(m_statNames);
    statsLayout->addWidget(m_statPicks);
    statsLayout->addWidget(m_statFair);
    statsLayout->addStretch();
    bottomLayout->addWidget(statsWidget);

    center->addWidget(m_bottomPanel);
    // 权重栏在内容区右侧，纵向占满（高级模式才显示）
    contentRow->addWidget(m_weightSide);

    // 信号连接
    connect(m_btnPick, &QPushButton::clicked, this, &SessionTabPage::performDraw);
    connect(m_btnDec, &QPushButton::clicked, this, [this]() { onPickCountStep(-1); });
    connect(m_btnBigDec, &QPushButton::clicked, this, [this]() { onPickCountStep(-10); });
    connect(m_btnInc, &QPushButton::clicked, this, [this]() { onPickCountStep(1); });
    connect(m_btnBigInc, &QPushButton::clicked, this, [this]() { onPickCountStep(10); });
    connect(m_modeCombo, &QComboBox::currentIndexChanged, this, [this]() { onModeChanged(); });
    connect(m_rosterCombo, &QComboBox::currentIndexChanged, this, &SessionTabPage::onRosterChanged);
    // 参数变更即随会话持久化，保证重启后“界面显示什么就执行什么”
    connect(m_replacementCheck, &QCheckBox::toggled, this, [this]() {
        onModeParamsChanged();
        refreshControls(); // 有放回会放宽抽取人数上限
    });
    connect(m_perGroupSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this]() { onModeParamsChanged(); });
    // 「分组」开关只影响呈现，但仍要记入会话；「加权」还会影响结果，故一并刷新计数
    connect(m_weightedCheck, &QPushButton::toggled, this, [this]() {
        onModeParamsChanged();
        updateModeParams();
        refreshCountLabel();
        refreshStatsPanel();
    });
    connect(m_groupCheck, &QPushButton::toggled, this, [this]() {
        onModeParamsChanged();
        updateModeParams();
    });
    // 「动态衰减」只切换加权算法，需刷新模式标签与权重明细
    connect(m_dynamicWeightCheck, &QCheckBox::toggled, this, [this]() {
        onModeParamsChanged();
        refreshStatsPanel();
    });
    connect(btnClear, &QPushButton::clicked, this, &SessionTabPage::clearSessionHistory);
    connect(btnClearWeights, &QPushButton::clicked, this, &SessionTabPage::clearDynamicWeights);
    // 网格 / 列表切换：不改抽取结果，只重绘当前结果
    connect(m_listViewCheck, &QCheckBox::toggled, this, [this]() {
        if (!m_lastPicked.isEmpty())
            m_resultBrowser->setHtml(resultHtml(m_lastPicked));
    });
    connect(m_historyList, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (viewMode() != SrtViewMode::Advanced || !item)
            return;
        const QString text = item->text();
        const int colon = text.indexOf(QStringLiteral(": "));
        if (colon >= 0)
            displayResult(text.mid(colon + 2).split(QStringLiteral(", ")));
    });
}

// ============================================================
// 视图模式
// ============================================================
SrtViewMode SessionTabPage::viewMode() const {
    return viewModeFromString(m_session.viewMode);
}

void SessionTabPage::setViewMode(SrtViewMode mode) {
    m_session.viewMode = viewModeToString(mode);
    applyViewMode(mode);
    markDirty();
    emit viewModeChanged(mode);
}

void SessionTabPage::applyViewMode(SrtViewMode mode) {
    const bool showLeft = mode != SrtViewMode::Simple;
    const bool showBottom = mode == SrtViewMode::Advanced;
    m_leftPanel->setVisible(showLeft);
    // 权重明细与底部历史/统计只在高级视图出现；列表切换同样仅高级可用
    m_weightSide->setVisible(showBottom);
    m_listViewCheck->setVisible(showBottom);
    m_bottomPanel->setVisible(showBottom);
    m_paramsPanel->setVisible(showLeft);
    // 离开高级视图后列表切换被隐藏，结果回到网格呈现
    if (!m_lastPicked.isEmpty())
        m_resultBrowser->setHtml(resultHtml(m_lastPicked));
}

// ============================================================
// 数据加载 / 刷新
// ============================================================
void SessionTabPage::reloadFromStore() {
    if (const SrtSession *s = m_store ? m_store->sessionById(m_sessionId) : nullptr)
        m_session = *s;
    m_drawCount = m_session.drawCount > 0 ? m_session.drawCount : m_drawCount;
    loadEngineSnapshotFromSession();
    refreshNames();
    applyViewMode(viewMode());
}

QString SessionTabPage::rosterKey() const {
    return m_session.rosterIds.value(0);
}

SrtRoster SessionTabPage::currentRoster() const {
    if (m_store) {
        if (const SrtRoster *r = m_store->rosterById(rosterKey()))
            return *r;
        // 会话未指定名单时，退回到首个名单
        if (!m_store->rosters().isEmpty())
            return m_store->rosters().first();
    }
    return SrtRoster();
}

SrtMode SessionTabPage::currentMode() const {
    // 以模式下拉为唯一真源：界面显示什么就执行什么。
    // 若改读会话字段，启动时字段与下拉可能短暂不一致，会出现
    // “显示分组却按随机抽取、下一次才恢复”的问题。
    if (m_modeCombo && m_modeCombo->count() > 0)
        return modeFromComboIndex(m_modeCombo->currentIndex());
    // 下拉尚未创建时（构造早期）退回会话字段
    return modeFromString(m_session.mode);
}

int SessionTabPage::batchCount() const {
    return m_drawCount;
}

int SessionTabPage::entrantCount() const {
    return currentRoster().entrants.size();
}

void SessionTabPage::setSessionName(const QString &name) {
    m_session.name = name;
    markDirty();
}

void SessionTabPage::refreshNames() {
    // 名单下拉：会话未指定名单时采用首个名单（与 currentRoster() 的回退保持一致）
    if (m_rosterCombo && m_store) {
        if (rosterKey().isEmpty() && !m_store->rosters().isEmpty())
            m_session.rosterIds = QStringList{m_store->rosters().first().id};
        m_rosterCombo->blockSignals(true);
        m_rosterCombo->clear();
        for (const SrtRoster &r : m_store->rosters())
            m_rosterCombo->addItem(
                QStringLiteral("%1（%2人）").arg(r.name).arg(r.entrants.size()), r.id);
        m_rosterCombo->setCurrentIndex(m_rosterCombo->findData(rosterKey()));
        m_rosterCombo->blockSignals(false);
    }

    m_nameList->clear();
    const SrtRoster roster = currentRoster();
    for (const SrtEntrant &e : roster.entrants)
        m_nameList->addItem(e.name);

    // 用会话里保存的模式播种下拉；此后 currentMode() 一律以该下拉为准
    m_modeCombo->blockSignals(true);
    m_modeCombo->setCurrentIndex(
        modeToComboIndex(modeFromString(m_session.mode)));
    m_modeCombo->blockSignals(false);

    // 先恢复模式参数（含“轮次去重”）：下面的计数 / 名单着色都依赖它
    loadModeParamsFromSession();
    refreshCountLabel();
    refreshControls();
    updateNameListColors();
    updateModeParams();
    refreshHistoryPanel();
    refreshStatsPanel();
}

void SessionTabPage::refreshCountLabel() {
    const int total = m_nameList->count();
    if (isRoundDedup()) {
        const QStringList rem = m_pageEngine.fairRemaining(rosterKey());
        const int remaining = rem.isEmpty() && total > 0 ? total : rem.size();
        m_countLabel->setText(QStringLiteral("公平剩余 %1/%2").arg(remaining).arg(total));
        m_countLabel->setToolTip(QStringLiteral(
            "公平：每人抽中一次后才进入下一轮；\n"
            "本轮已抽中的人不再参与，等到全部抽中后自动开始新一轮。"));
    } else {
        m_countLabel->setText(QStringLiteral("%1/%2").arg(total).arg(total));
        m_countLabel->setToolTip(QString());
    }
}

// 抽取人数上限：公平模式受“本轮尚未抽中人数”约束；随机无放回即名单总人数
int SessionTabPage::drawCountCap() const {
    const int total = m_nameList ? m_nameList->count() : 0;
    if (total <= 0)
        return 0;
    if (currentMode() == SrtMode::Fair) {
        const QStringList rem = m_pageEngine.fairRemaining(rosterKey());
        const int remaining = rem.isEmpty() ? total : rem.size();
        return std::max(1, std::min(total, remaining));
    }
    // 随机（含加权）勾选“有放回”时不再受名单人数限制，否则该选项没有意义
    if (replacementEnabled())
        return std::max(total, kMaxDrawCount);
    return total;
}

// 分组“每组人数”默认值：未设置过时给 3（且不超过名单人数），
// 比旧默认 1（每人自成一组）更符合直觉
int SessionTabPage::defaultPerGroup() const {
    const int total = m_nameList ? m_nameList->count() : 0;
    if (total <= 0)
        return 3;
    return std::min(3, total);
}

// 公平模式本身即“每人抽中一次后才进入下一轮”，故它就是轮次去重；随机模式可重复
bool SessionTabPage::isRoundDedup() const {
    return currentMode() == SrtMode::Fair;
}

bool SessionTabPage::weightedEnabled() const {
    return m_weightedCheck && m_weightedCheck->isChecked();
}

bool SessionTabPage::groupedEnabled() const {
    return m_groupCheck && m_groupCheck->isChecked();
}

// “有放回”对随机（含加权）有效；公平模式天然不重复，引擎会忽略该值
bool SessionTabPage::replacementEnabled() const {
    return !isRoundDedup() && m_replacementCheck && m_replacementCheck->isChecked();
}

void SessionTabPage::refreshControls() {
    const int total = m_nameList->count();
    const int cap = drawCountCap();

    // 名单或公平轮次变化后把人数收敛到上限内，
    // 否则抽取时引擎会直接报“名单人数不足”，用户却看不出哪里不对
    if (cap > 0 && m_drawCount > cap) {
        m_drawCount = cap;
        m_session.drawCount = cap;
        emit countChanged(m_drawCount);
    }

    const int n = m_drawCount;
    m_pickCountLabel->setText(QString::number(n));
    m_btnDec->setDisabled(n <= 1);
    m_btnBigDec->setDisabled(n <= 1);
    m_btnInc->setDisabled(cap <= 1 || n >= cap);
    m_btnBigInc->setDisabled(cap <= 1 || n >= cap);
    m_btnPick->setDisabled(total == 0);
    m_btnPick->setText(QStringLiteral("开始抽取"));
    m_btnPick->setToolTip(
        total == 0
            ? QStringLiteral("名单为空：请先到“名单与权重”页录入并保存名单")
            : QStringLiteral("开始抽取（Ctrl+Enter）"));
}

void SessionTabPage::updateNameListColors() {
    const bool dedup = isRoundDedup();
    if (dedup) {
        const QStringList rem = m_pageEngine.fairRemaining(rosterKey());
        for (int i = 0; i < m_nameList->count(); ++i) {
            const bool stillIn = rem.isEmpty() || rem.contains(
                currentRoster().entrants.value(i).id);
            m_nameList->item(i)->setForeground(
                stillIn ? QColor(QStringLiteral("#333333")) : QColor(QStringLiteral("#0078D4")));
        }
    } else {
        for (int i = 0; i < m_nameList->count(); ++i)
            m_nameList->item(i)->setForeground(QColor(QStringLiteral("#333333")));
    }
    // 说明颜色含义，避免只看颜色不知所以
    m_nameList->setToolTip(dedup
        ? QStringLiteral("蓝色 = 本轮已抽中，深色 = 本轮尚未抽中")
        : QString());
}

void SessionTabPage::updateModeParams() {
    const bool grouped = groupedEnabled();
    const bool fair = currentMode() == SrtMode::Fair;
    if (m_perGroupRow)
        m_perGroupRow->setVisible(grouped);
    // “有放回”对随机（含加权）都有效，公平天然不重复故不显示
    if (m_replacementCheck)
        m_replacementCheck->setVisible(!fair);
    // 「动态衰减」只在“加权”开启时才有意义
    if (m_dynamicWeightCheck)
        m_dynamicWeightCheck->setVisible(weightedEnabled());
    refreshModeStateLabel();
}

void SessionTabPage::refreshHistoryPanel() {
    m_historyList->clear();
    if (!m_store)
        return;
    // 一次抽取只存一条历史，直接展示即可
    const QList<SrtHistoryEntry> entries = m_store->historyForSession(m_sessionId);
    for (const SrtHistoryEntry &e : entries) {
        // 抽奖品批次用伪模式 "prize" 记录，modeFromString 会把它当成随机，需先特判
        const QString modeStr = e.mode == QLatin1String("prize")
                                    ? QStringLiteral("抽奖品")
                                    : modeDisplayName(modeFromString(e.mode));
        m_historyList->addItem(QStringLiteral("[%1] %2 %3人: %4")
                                   .arg(e.when, modeStr)
                                   .arg(e.entrantNames.size())
                                   .arg(e.entrantNames.join(QStringLiteral(", "))));
    }
}

void SessionTabPage::refreshStatsPanel() {
    const int total = m_nameList->count();
    m_statNames->setText(QStringLiteral("总人数：%1").arg(total));

    int batches = 0;
    if (m_store)
        batches = m_store->historyForSession(m_sessionId).size();
    m_statPicks->setText(QStringLiteral("累计抽取：%1 批").arg(batches));

    if (isRoundDedup()) {
        const QStringList rem = m_pageEngine.fairRemaining(rosterKey());
        const int remaining = rem.isEmpty() && total > 0 ? total : rem.size();
        m_statFair->setText(QStringLiteral("公平模式剩余：%1 人").arg(remaining));
    } else {
        m_statFair->setText(QStringLiteral("公平模式剩余：-"));
    }

    refreshWeightPanel();
    refreshModeStateLabel();
}

// 「动态衰减」开关：控件未创建时按开启处理（与 SrtSession 默认一致）
bool SessionTabPage::decayEnabled() const {
    return !m_dynamicWeightCheck || m_dynamicWeightCheck->isChecked();
}

// 当前实际生效的抽取方式：加权时按衰减开关区分固定/动态权重，否则为随机/公平
void SessionTabPage::refreshModeStateLabel() {
    if (!m_modeStateLabel || !m_modeCombo)
        return;
    const bool weighted = weightedEnabled();
    QString state;
    if (weighted)
        state = decayEnabled() ? QStringLiteral("动态权重") : QStringLiteral("固定权重");
    else
        state = isRoundDedup() ? QStringLiteral("公平") : QStringLiteral("随机");
    m_modeStateLabel->setText(QStringLiteral("当前使用：%1").arg(state));
    m_modeStateLabel->setStyleSheet(weighted
        ? QStringLiteral("font-weight:bold;color:#0078D4;")
        : QStringLiteral("color:#5A5A5A;"));
}

// 清空动态加权参数：累计中签次数归零，所有人恢复为基准权重
void SessionTabPage::clearDynamicWeights() {
    m_pageEngine.setDrawCounts({});
    m_session.drawCounts.clear();
    markDirty();
    refreshStatsPanel();   // 内部会刷新权重明细表
    emit statusMessage(QStringLiteral("已清空动态加权参数：动态权重全部恢复为 1.0"));
}

// 权重明细表：把引擎内部的权重参数显式呈现，便于确认加权抽取实际用的数值
void SessionTabPage::refreshWeightPanel() {
    if (!m_weightDetail)
        return;
    const SrtRoster roster = currentRoster();
    QSignalBlocker blocker(m_weightDetail);
    m_weightDetail->setRowCount(roster.entrants.size());
    for (int i = 0; i < roster.entrants.size(); ++i) {
        const SrtEntrant &e = roster.entrants.at(i);
        const int picked = m_pageEngine.drawCount(e.id);
        // 固定权重模式不叠加衰减，动态权重列以“—”表示未启用
        const bool decay = decayEnabled();
        const double dyn = decay ? m_pageEngine.fairnessWeight(picked) : 1.0;
        const QStringList cells{
            e.name,
            QString::number(e.baseWeight, 'g', 4),
            QString::number(picked),
            decay ? QString::number(dyn, 'g', 4) : QStringLiteral("—"),
            QString::number(e.baseWeight * dyn, 'g', 4),
        };
        for (int c = 0; c < cells.size(); ++c) {
            QTableWidgetItem *item = m_weightDetail->item(i, c);
            if (!item) {
                item = new QTableWidgetItem;
                m_weightDetail->setItem(i, c, item);
            }
            item->setText(cells.at(c));
            if (c > 0)
                item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
    }
}

// ============================================================
// 抽取
// ============================================================
void SessionTabPage::performDraw() {
    const SrtMode mode = currentMode();     // 随机 / 公平
    const bool weighted = weightedEnabled();
    const bool grouped = groupedEnabled();

    const SrtRoster roster = currentRoster();
    if (roster.entrants.isEmpty()) {
        displayPlaceholder(QStringLiteral("名单为空，请先编辑名单"));
        emit statusMessage(QStringLiteral("名单为空"));
        return;
    }

    SrtDrawOptions opt;
    opt.mode = mode;
    opt.count = m_drawCount;
    opt.weighted = weighted;
    opt.dynamicWeight = decayEnabled();
    // “有放回”对随机（含加权）有效；公平自身不重复，传 false 以免误导
    opt.withReplacement = replacementEnabled();

    const SrtDrawResult r = m_pageEngine.draw(roster, opt);
    if (!r.ok) {
        displayPlaceholder(r.error);
        emit statusMessage(r.error);
        return;
    }

    // 记录历史（一次抽取一条，参与人合并在同一条记录内）
    if (m_store) {
        SrtHistoryEntry e;
        e.id = QString::number(QDateTime::currentMSecsSinceEpoch());
        e.sessionId = m_sessionId;
        e.rosterId = roster.id;
        e.mode = weighted ? modeToString(SrtMode::Weighted) : modeToString(mode);
        e.when = QDateTime::currentDateTime().toString(QStringLiteral("MM-dd hh:mm:ss"));
        for (const SrtDrawItem &it : r.items) {
            e.entrantIds.append(it.entrantId);
            e.entrantNames.append(it.entrantName);
        }
        m_store->addHistory(e);
    }

    // 结果呈现：分组开关只改变切分方式，抽取本身走的仍是随机 / 公平
    QStringList picked;
    for (const SrtDrawItem &it : r.items)
        picked.append(it.entrantName);

    displayResult(picked);

    m_session.drawCount = m_drawCount;
    // 本次实际使用的参数一并落盘，保证重启后“界面显示什么就执行什么”
    m_session.weighted = weighted;
    m_session.grouped = grouped;
    m_session.perGroup = m_perGroupSpin ? m_perGroupSpin->value() : 0;
    m_session.withReplacement = m_replacementCheck && m_replacementCheck->isChecked();
    m_session.dynamicWeight = decayEnabled();
    syncEngineSnapshotToSession();
    markDirty();

    updateNameListColors();
    refreshCountLabel();
    refreshControls();
    refreshHistoryPanel();
    refreshStatsPanel();

    emit drawPerformed(picked);
    if (grouped) {
        const int perGroup = std::max(1, m_perGroupSpin ? m_perGroupSpin->value() : 1);
        emit statusMessage(QStringLiteral("已抽取 %1 人，共 %2 组")
                               .arg(picked.size())
                               .arg((picked.size() + perGroup - 1) / perGroup));
    } else {
        emit statusMessage(QStringLiteral("已抽取 %1 人").arg(picked.size()));
    }
}

void SessionTabPage::setDrawCount(int count) {
    m_drawCount = std::max(1, count);
    m_session.drawCount = m_drawCount;
    refreshControls();
    markDirty();
    emit countChanged(m_drawCount);
}

void SessionTabPage::togglePickMode() {
    const SrtMode m = currentMode() == SrtMode::Fair ? SrtMode::Random : SrtMode::Fair;
    m_modeCombo->setCurrentIndex(modeToComboIndex(m)); // 触发 onModeChanged
}

void SessionTabPage::resetFairness() {
    // 轮次与累计中签次数都要清：只清会话侧会被下次抽取从引擎回灌，重置等于没做
    m_pageEngine.resetFairness(rosterKey());
    m_pageEngine.setDrawCounts({});
    m_session.fairRemaining.clear();
    m_session.drawCounts.clear();
    updateNameListColors();
    refreshCountLabel();
    refreshStatsPanel();
    markDirty();
    emit statusMessage(QStringLiteral("已重置抽取状态：公平轮次与累计中签次数均已归零"));
}

void SessionTabPage::clearSessionHistory() {
    if (m_store)
        m_store->clearHistoryForSession(m_sessionId);
    refreshHistoryPanel();
    refreshStatsPanel();
    emit statusMessage(QStringLiteral("已清空本会话历史"));
}

// 供容器在「总历史记录」被清空后同步刷新本页底部的历史与统计
void SessionTabPage::refreshHistoryView() {
    refreshHistoryPanel();
    refreshStatsPanel();
}

void SessionTabPage::onModeChanged() {
    const SrtMode m = modeFromComboIndex(m_modeCombo->currentIndex());
    m_session.mode = modeToString(m);
    updateModeParams();
    refreshCountLabel();
    refreshControls();
    updateNameListColors();
    refreshStatsPanel();
    markDirty();
}

// 切换会话绑定名单：需确认是否放弃当前公平轮次，确认后按新名单重新开始
void SessionTabPage::onRosterChanged(int) {
    if (!m_rosterCombo)
        return;
    const QString id = m_rosterCombo->currentData().toString();
    if (id.isEmpty() || id == rosterKey())
        return;

    if (m_session.rosterIds.value(0) != id) {
        const auto answer = QMessageBox::question(
            this, QStringLiteral("切换名单"),
            QStringLiteral("切换会话名单将放弃当前公平轮次与抽取记录，是否继续？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            // 回退下拉到原名单（屏蔽信号避免递归）
            const int back = m_rosterCombo->findData(rosterKey());
            m_rosterCombo->blockSignals(true);
            m_rosterCombo->setCurrentIndex(back);
            m_rosterCombo->blockSignals(false);
            return;
        }
    }

    m_session.rosterIds = QStringList{id};
    // 轮次与累计中签次数都要清：只清会话侧会被下次抽取从引擎回灌，等于没清
    m_pageEngine.resetFairness(id);
    m_pageEngine.setDrawCounts({});
    m_session.fairRemaining.clear();
    m_session.drawCounts.clear();
    refreshNames();
    markDirty();
    emit statusMessage(QStringLiteral("会话名单已切换为：%1")
                           .arg(m_rosterCombo->currentText()));
}

// 参数变更：写入会话并持久化
void SessionTabPage::onModeParamsChanged() {
    if (!m_perGroupSpin)
        return;
    m_session.weighted = weightedEnabled();
    m_session.grouped = groupedEnabled();
    m_session.perGroup = m_perGroupSpin->value();
    m_session.withReplacement = m_replacementCheck && m_replacementCheck->isChecked();
    m_session.dynamicWeight = decayEnabled();
    markDirty();
}

// 会话 -> 参数控件（载入期间屏蔽信号，避免回写递归）
void SessionTabPage::loadModeParamsFromSession() {
    if (!m_perGroupSpin)
        return;
    const QSignalBlocker b1(m_perGroupSpin);
    const QSignalBlocker b2(m_replacementCheck);
    const QSignalBlocker b3(m_weightedCheck);
    const QSignalBlocker b4(m_groupCheck);
    const QSignalBlocker b5(m_dynamicWeightCheck);
    m_weightedCheck->setChecked(m_session.weighted);
    m_groupCheck->setChecked(m_session.grouped);
    m_perGroupSpin->setValue(m_session.perGroup > 0 ? m_session.perGroup
                                                    : defaultPerGroup());
    m_replacementCheck->setChecked(m_session.withReplacement);
    m_dynamicWeightCheck->setChecked(m_session.dynamicWeight);
}

void SessionTabPage::onPickCountStep(int delta) {
    int n = m_drawCount + delta;
    n = std::max(1, n);
    const int cap = drawCountCap();
    if (cap > 0)
        n = std::min(n, cap);
    setDrawCount(n);
}

// ============================================================
// 引擎状态快照
// ============================================================
void SessionTabPage::syncEngineSnapshotToSession() {
    m_session.fairRemaining = m_pageEngine.fairRemaining(rosterKey());
    m_session.drawCounts = m_pageEngine.drawCounts();
    m_session.updatedAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
}

void SessionTabPage::loadEngineSnapshotFromSession() {
    m_pageEngine.setFairRemaining(rosterKey(), m_session.fairRemaining);
    m_pageEngine.setDrawCounts(m_session.drawCounts);
}

void SessionTabPage::markDirty() {
    if (!m_store)
        return;
    if (m_session.createdAt.isEmpty())
        m_session.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    m_store->upsertSession(m_session);
    m_store->save();
    emit sessionDirty(m_sessionId);
}

// ============================================================
// 结果呈现
// ============================================================
QString SessionTabPage::buildResultHtml(const QStringList &names) const {
    if (names.isEmpty())
        return placeholderHtml(QStringLiteral("等待抽取..."));

    QFont font;
    font.setFamily(QStringLiteral("Microsoft YaHei"));
    font.setPointSize(kFontSize);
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
                       .arg(kFontSize);
    for (int i = 0; i < names.size(); i += cols) {
        html += QStringLiteral("<tr>");
        for (int j = 0; j < cols; ++j) {
            const int idx = i + j;
            if (idx < names.size())
                html += QStringLiteral(
                            "<td align='center' style='padding:2px 4px;white-space:nowrap;'>%1</td>")
                            .arg(names.at(idx).toHtmlEscaped());
            else
                html += QStringLiteral("<td></td>");
        }
        html += QStringLiteral("</tr>");
    }
    html += QStringLiteral("</table>");
    return html;
}

// 列表呈现：一个人名一行（带序号），整行不折行
QString SessionTabPage::buildListResultHtml(const QStringList &names) const {
    if (names.isEmpty())
        return placeholderHtml(QStringLiteral("等待抽取..."));

    QString html = QStringLiteral(
        "<div style='font-family:\"Microsoft YaHei\";padding:8px 16px;'>");
    for (int i = 0; i < names.size(); ++i)
        html += QStringLiteral(
                    "<div style='font-size:%1pt;color:#333333;padding:4px 0;"
                    "white-space:nowrap;'><span style='color:#8A8F98;'>%2.</span> %3</div>")
                    .arg(kFontSize)
                    .arg(i + 1)
                    .arg(names.at(i).toHtmlEscaped());
    html += QStringLiteral("</div>");
    return html;
}

bool SessionTabPage::useListView() const {
    // 列表切换只在高级视图出现，其余视图一律网格呈现
    return viewMode() == SrtViewMode::Advanced && m_listViewCheck && m_listViewCheck->isChecked();
}

QString SessionTabPage::resultHtml(const QStringList &names) const {
    if (groupedEnabled())
        return buildGroupedResultHtml(names);
    return useListView() ? buildListResultHtml(names) : buildResultHtml(names);
}

void SessionTabPage::displayResult(const QStringList &names) {
    m_lastPicked = names;
    m_resultBrowser->setHtml(resultHtml(names));
}

// 分组呈现：把已抽出的名单按「每组人数」切分，最后一组为不足额小组
QString SessionTabPage::buildGroupedResultHtml(const QStringList &names) const {
    if (names.isEmpty())
        return placeholderHtml(QStringLiteral("等待抽取..."));

    const int perGroup = std::max(1, m_perGroupSpin ? m_perGroupSpin->value() : 1);
    QString html = QStringLiteral(
        "<div style='font-family:\"Microsoft YaHei\";padding:8px 4px;'>");
    int gi = 1;
    int idx = 1;   // 列表模式下跨组延续的序号
    for (int i = 0; i < names.size(); i += perGroup) {
        const QStringList g = names.mid(i, perGroup);
        html += QStringLiteral(
                    "<div style='font-size:15px;font-weight:bold;color:#0078D4;"
                    "margin:8px 0 4px 0;'>第 %1 组（%2 人）</div>")
                    .arg(gi++)
                    .arg(g.size());
        if (useListView()) {
            // 列表形式：组内每个人名单独一行（带序号）
            for (const QString &name : g)
                html += QStringLiteral(
                            "<div style='font-size:%1pt;color:#333333;padding:2px 0;"
                            "white-space:nowrap;'><span style='color:#8A8F98;'>%2.</span> %3</div>")
                            .arg(kFontSize)
                            .arg(idx++)
                            .arg(name.toHtmlEscaped());
        } else {
            html += QStringLiteral(
                        "<div style='font-size:%1pt;color:#333333;white-space:nowrap;'>%2</div>")
                        .arg(kFontSize)
                        .arg(g.join(QStringLiteral("　")).toHtmlEscaped());
        }
    }
    html += QStringLiteral("</div>");
    return html;
}

void SessionTabPage::displayPlaceholder(const QString &text) {
    m_lastPicked.clear();
    m_resultBrowser->setHtml(placeholderHtml(text));
}

bool SessionTabPage::eventFilter(QObject *obj, QEvent *event) {
    if (obj == m_resultBrowser && event->type() == QEvent::Resize) {
        if (!m_lastPicked.isEmpty())
            m_resultBrowser->setHtml(resultHtml(m_lastPicked));
    }
    return QWidget::eventFilter(obj, event);
}
