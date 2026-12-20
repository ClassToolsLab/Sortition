/**
 * @file sortitionmainwindow.cpp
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
#include "sortitionmainwindow.h"

#include "WECore/utils/navsidebar.h"
#include "floatingball.h"
#include "miniwindow.h"
#include "sessiontabpage.h"
#include "sessiontabs.h"

#include "RosterCore/RosterStore.h"
#include "SortitionCore/ISortitionKernel.h"
#include "SortitionCore/SrtPortion.h"
#include "SortitionCore/SrtRegistry.h"

#include "WECore/config/WConfig.h"
#include "WECore/config/WConfigDocument.h"
#include "WECore/config/WConfigGroupWidget.h"
#include "WECore/config/WConfigItemWidget.h"
#include "WECore/config/WConfigTemplate.h"
#include "WECore/config/WConfigViewer.h"
#include "WECore/config/WConfigWidget.h"
#include "WECore/config/WCoreSettings.h"
#include "WECore/def/wedef.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wplugindata.h"
#include "WECore/style/wstyle.h"
#include "WECore/system/wurlscheme.h"
#include "WECore/we/we.h"
#include "WECore/we/webase.h"
#include "WECore/we/weclass.h"

#include <QApplication>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFocusEvent>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextBrowser>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>
#include <QVBoxLayout>

#include <functional>

using namespace srt;
using namespace we::Consts;

namespace {

// 「关于」页内容：由设置模板中的容器型 display 项承载。
QWidget *buildAboutPanel(QWidget *parent) {
    auto *panel = new QWidget(parent);
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    QString name = QStringLiteral("Sortition");
    QString desc = QStringLiteral("抽签工具");
    QString version;
    QString author;
    QString homepage;
    if (PPlugin) {
        if (!PPlugin->name().isEmpty())
            name = PPlugin->name();
        if (!PPlugin->desc().isEmpty())
            desc = PPlugin->desc();
        version = PPlugin->version();
        author = PPlugin->author();
        homepage =
            PPlugin->getMetaData(QString::fromLatin1(Plugin::Homepage)).toString();
    }

    auto *title = new QLabel(name, panel);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 4);
    titleFont.setBold(true);
    title->setFont(titleFont);

    auto *descLabel = new QLabel(desc, panel);
    descLabel->setWordWrap(true);
    descLabel->setVisible(!desc.isEmpty());

    QString meta = QStringLiteral("版本：%1")
                       .arg(version.isEmpty() ? QStringLiteral("-") : version);
    if (!author.isEmpty())
        meta += QStringLiteral("<br/>作者：%1").arg(author);
    if (!homepage.isEmpty())
        meta += QStringLiteral("<br/>主页：<a href=\"%1\">%1</a>").arg(homepage);
    auto *metaLabel = new QLabel(meta, panel);
    metaLabel->setWordWrap(true);
    metaLabel->setOpenExternalLinks(true);
    metaLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);

    auto *license = new QLabel(
        QStringLiteral(
            "本程序使用 GNU Lesser General Public License v3.0 发布。"),
        panel);
    license->setWordWrap(true);
    QFont licenseFont = license->font();
    licenseFont.setPointSize(licenseFont.pointSize() - 1);
    license->setFont(licenseFont);

    layout->addWidget(title);
    layout->addWidget(descLabel);
    layout->addWidget(metaLabel);
    layout->addWidget(license);
    layout->addStretch();
    return panel;
}

// 小组名归一化统一使用 RosterCore 的共享实现（rt::normalizeGroupKey），
// 保证与「名单」插件及其它插件交换数据时规则完全一致。

// 表头双击后的整列批量编辑框：每行对应一行的该列内容，
// Esc 取消，Ctrl+Enter 或失焦提交。
class ColumnEditor : public QPlainTextEdit {
public:
    std::function<void(bool)> finish; // true = 提交，false = 取消

    explicit ColumnEditor(QWidget *parent) : QPlainTextEdit(parent) {}

protected:
    void focusOutEvent(QFocusEvent *e) override {
        if (finish)
            finish(true);
        QPlainTextEdit::focusOutEvent(e);
    }

    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape) {
            if (finish)
                finish(false);
            return;
        }
        if ((e->modifiers() & Qt::ControlModifier) &&
            (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)) {
            if (finish)
                finish(true);
            return;
        }
        QPlainTextEdit::keyPressEvent(e);
    }
};

// 居中占位提示
void resultPlaceholder(QTextBrowser *b, const QString &text) {
    b->setHtml(QStringLiteral(
                   "<div style='color:#999999;text-align:center;margin-top:60px;"
                   "font-size:14px;'>%1</div>")
                   .arg(text.toHtmlEscaped()));
}

// 居中单行消息（可指定颜色，用于错误提示）
void resultMessage(QTextBrowser *b, const QString &text,
                   const QString &color = QStringLiteral("#333333")) {
    b->setHtml(
        QStringLiteral("<div style='color:%1;text-align:center;margin-top:40px;"
                       "font-size:14px;'>%2</div>")
            .arg(color, text.toHtmlEscaped()));
}

// 主标题 + 条目列表的结果呈现
void resultLines(QTextBrowser *b, const QString &title,
                 const QStringList &lines,
                 const QString &itemColor = QStringLiteral("#333333")) {
    if (lines.isEmpty()) {
        resultPlaceholder(b, QStringLiteral("暂无结果"));
        return;
    }
    QString html = QStringLiteral(
        "<div style='font-family:\"Microsoft YaHei\";padding:6px 4px;'>");
    if (!title.isEmpty()) {
        html += QStringLiteral(
                    "<div style='font-size:16px;font-weight:bold;color:#0078D4;"
                    "margin-bottom:12px;'>%1</div>")
                    .arg(title.toHtmlEscaped());
    }
    for (const QString &l : lines) {
        html += QStringLiteral(
                    "<div style='font-size:14px;color:%1;padding:3px 0;'>%2</div>")
                    .arg(itemColor, l.toHtmlEscaped());
    }
    html += QStringLiteral("</div>");
    b->setHtml(html);
}

// QRandomPicker 风格的结果区：只读、无边框、大字号。
QTextBrowser *makeResultBrowser(QWidget *parent, const QString &placeholder) {
    auto *b = new QTextBrowser(parent);
    b->setOpenExternalLinks(false);
    b->setReadOnly(true);
    b->setFrameShape(QFrame::NoFrame);
    QFont f = b->font();
    f.setFamily(QStringLiteral("Microsoft YaHei"));
    f.setPointSize(13);
    b->setFont(f);
    resultPlaceholder(b, placeholder);
    return b;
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

SortitionMainWindow::SortitionMainWindow(ISortitionKernel *kernel,
                                         const QString &dataDir,
                                         bool standalone, QWidget *parent)
    : QMainWindow(parent), m_kernel(kernel), m_standalone(standalone),
      m_dataDir(dataDir) {
    // 名单 / 会话 / 奖品等数据文件统一放在插件数据目录
    if (!m_dataDir.isEmpty())
        QDir().mkpath(m_dataDir);
    m_store.setStorageDir(dataFilePath(QStringLiteral("sortition_store")));

    // 载入 WECore 配置（宿主 config/config.json + 挂载的 Sortition 子配置）
    initSortitionConfig();

    auto *central = new QWidget(this);
    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // 左：72px 侧边栏；右：内容区（状态条 + 页面堆栈）
    m_sidebar = new NavSideBar(central);
    m_sidebar->setExpandable(true);
    m_sidebar->setLogoText(QStringLiteral("抽"));
    root->addWidget(m_sidebar);

    auto *content = new QWidget(central);
    auto *cl = new QVBoxLayout(content);
    cl->setContentsMargins(12, 12, 12, 12);
    cl->setSpacing(8);

    // 顶部信息栏：固定单行，多段信息用分隔符拼接，避免挤占内容区高度
    m_statusLabel = new QLabel(content);
    m_statusLabel->setWordWrap(false);
    m_statusLabel->setFixedHeight(20);
    m_statusLabel->setStyleSheet(QStringLiteral("color:#666666;"));
    m_statusLabel->setText(QStringLiteral("就绪"));
    cl->addWidget(m_statusLabel);

    m_stack = new QStackedWidget(content);
    m_stack->addWidget(buildRosterPage());
    m_stack->addWidget(buildDrawPage());
    m_stack->addWidget(buildPrizePage());
    m_stack->addWidget(buildPortionPage());
    m_stack->addWidget(buildHistoryPage());
    m_stack->addWidget(buildSettingsPage()); // 设置页内嵌为第 6 页
    cl->addWidget(m_stack, 1);

    root->addWidget(content, 1);
    setCentralWidget(central);

    // 侧边栏项：索引与 stack 页面一一对应（设置作为页脚项）
    m_sidebar->addNavItem(QStringLiteral(":/sortition/icons/roster.svg"),
                          QStringLiteral("名单与权重"));
    m_sidebar->addNavItem(QStringLiteral(":/sortition/icons/draw.svg"),
                          QStringLiteral("抽取人员"));
    m_sidebar->addNavItem(QStringLiteral(":/sortition/icons/prize.svg"),
                          QStringLiteral("抽取奖品"));
    m_sidebar->addNavItem(QStringLiteral(":/sortition/icons/portion.svg"),
                          QStringLiteral("分份数"));
    m_sidebar->addNavItem(QStringLiteral(":/sortition/icons/history.svg"),
                          QStringLiteral("历史"));
    m_sidebar->addFooterItem(QStringLiteral(":/sortition/icons/settings.svg"),
                             QStringLiteral("设置"));
    connect(m_sidebar, &NavSideBar::itemActivated, this,
            &SortitionMainWindow::onSidebarItemActivated);
    m_sidebar->connectStack(m_stack);

    // 载入持久化的名单档案与会话，并结合 WECore 配置恢复上次使用状态
    m_store.load();
    applyPreferences();
    restoreWindowGeometry();
    refreshRosterCombo();
    refreshHistoryList();
    initPrizeLists();
    if (m_store.sessions().isEmpty()) {
        scheduleStartupMode();
        return;
    }

    const bool restore =
        m_sortitionConfig &&
                         m_sortitionConfig->getValue(QStringLiteral("restoreSession")).toBool();
    if (restore) {
        // 恢复上次打开的全部会话标签（openSessionIds），并激活上次使用的那个
        const QVariantList opened =
            m_meta.value(QStringLiteral("openSessionIds")).toList();
        QStringList restored;
        for (const QVariant &v : opened) {
            const QString sid = v.toString();
            if (sid.isEmpty())
                continue;
            m_sessionTabs->openSession(sid, false);
            restored << sid;
        }
        if (!restored.isEmpty()) {
            const QString activeId = m_meta.value("sessionId").toString();
            const QString target =
                restored.contains(activeId) ? activeId : restored.first();
            selectSessionById(target);
            scheduleStartupMode();
            return;
        }
    }
    // 未恢复任何会话时，默认打开首个已保存会话
    if (m_sessionTabs && !m_store.sessions().isEmpty())
        m_sessionTabs->openSession(m_store.sessions().first().id, true);
    scheduleStartupMode();
}

// ============================================================
// 页：名单与权重 —— 顶部档案选择/操作，主体为可编辑表格
//   双击表头：把该列整体变成批量编辑框（每行对应一行的内容）
//   本页只管名单档案，不含会话（会话在「抽取人员」页的标签中切换）
// ============================================================
QWidget *SortitionMainWindow::buildRosterPage() {
    auto *page = new QWidget(this);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(14, 8, 14, 8);
    lay->setSpacing(8);

    // 顶部：档案选择 + 档案名 + 名单操作 + 保存
    auto *topBar = new QHBoxLayout;
    topBar->setSpacing(8);
    m_rosterCombo = new QComboBox(page);
    m_rosterCombo->setMinimumWidth(150);
    connect(m_rosterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SortitionMainWindow::onSelectRoster);
    m_rosterNameEdit = new QLineEdit(page);
    m_rosterNameEdit->setPlaceholderText(QStringLiteral("档案名"));
    m_rosterNameEdit->setMaximumWidth(200);
    topBar->addWidget(m_rosterCombo);
    topBar->addWidget(m_rosterNameEdit);

    auto *newRosterButton = new QPushButton(QStringLiteral("新建名单"), page);
    connect(newRosterButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onNewRoster);
    topBar->addWidget(newRosterButton);
    auto *delRosterButton = new QPushButton(QStringLiteral("删除名单"), page);
    connect(delRosterButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onDeleteRoster);
    topBar->addWidget(delRosterButton);
    auto *importRosterButton =
        new QPushButton(QStringLiteral("从统一名单导入"), page);
    connect(importRosterButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onImportSharedRoster);
    topBar->addWidget(importRosterButton);
    auto *exportRosterButton =
        new QPushButton(QStringLiteral("导出到统一名单"), page);
    connect(exportRosterButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onExportSharedRoster);
    topBar->addWidget(exportRosterButton);
    topBar->addStretch(1);
    auto *saveRosterButton = new QPushButton(QStringLiteral("保存名单"), page);
    saveRosterButton->setObjectName(QStringLiteral("primaryButton"));
    connect(saveRosterButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onSaveRoster);
    topBar->addWidget(saveRosterButton);
    lay->addLayout(topBar);

    lay->addWidget(
        new QLabel(QStringLiteral("双击表头可整列批量编辑（每行一条，支持整段粘贴"
                                  "）；双击单元格可编辑单个格子"),
                   page));

    // 主体：姓名 / 分组 / 权重表格（可直接编辑）
    m_weightTable = new QTableWidget(0, 3, page);
    m_weightTable->setHorizontalHeaderLabels(
        {QStringLiteral("姓名"), QStringLiteral("分组"), QStringLiteral("权重")});
    m_weightTable->horizontalHeader()->setSectionResizeMode(0,
                                                            QHeaderView::Stretch);
    m_weightTable->horizontalHeader()->setSectionResizeMode(1,
                                                            QHeaderView::Stretch);
    m_weightTable->horizontalHeader()->setSectionsClickable(true);
    m_weightTable->setWordWrap(false);
    m_weightTable->setToolTip(QStringLiteral(
        "双击表头整列批量编辑；双击单元格编辑单个格子，改完点“保存名单”生效"));
    // 表头双击 = 该列批量编辑
    connect(m_weightTable->horizontalHeader(), &QHeaderView::sectionDoubleClicked,
            this, &SortitionMainWindow::onRosterHeaderDoubleClicked);
    // 表格编辑标记为“未保存”，切换档案或保存时据此提示
    connect(m_weightTable, &QTableWidget::itemChanged, this,
            [this](QTableWidgetItem *) { m_rosterTableDirty = true; });
    lay->addWidget(m_weightTable, 1);

    return page;
}

// ============================================================
// 页：抽取人员 —— QRandomPicker「每个会话一个标签页」容器
//   顶部工具栏 + SessionTabs（内含 SessionTabPage 标签）
// ============================================================
QWidget *SortitionMainWindow::buildDrawPage() {
    m_sessionTabs = new SessionTabs(&m_store, this);

    connect(m_sessionTabs, &SessionTabs::statusMessage, this,
            [this](const QString &msg) { m_statusLabel->setText(msg); });
    connect(m_sessionTabs, &SessionTabs::activeSessionChanged, this,
            [this](const QString &id) {
                if (id.isEmpty())
            return;
                // 奖品页 / 分份页名单下拉跟随当前会话名单
                refreshAuxRosterCombos();
    });
    // 编辑名单：切换到名单页并选中对应档案（方案 A：模型无损）
    connect(m_sessionTabs, &SessionTabs::editRosterRequested, this,
            [this](const QString &rosterId) {
                m_sidebar->setCurrentIndex(0);
        if (!rosterId.isEmpty()) {
                    const SrtRoster *r = m_store.rosterById(rosterId);
            if (r) {
                        const int idx = m_store.rosterIndexByName(r->name);
                if (idx >= 0)
                            m_rosterCombo->setCurrentIndex(idx +
                                                   1); // 触发 onSelectRoster
            }
        }
        m_weightTable->setFocus();
    });
    connect(m_sessionTabs, &SessionTabs::requestMiniWindow, this,
            &SortitionMainWindow::onRequestMiniWindow);
    connect(m_sessionTabs, &SessionTabs::requestFloatingBall, this,
            &SortitionMainWindow::onRequestFloatingBall);
    return m_sessionTabs;
}

// 小窗模式：与主界面/悬浮球互斥，进入时隐藏主界面
void SortitionMainWindow::onRequestMiniWindow(const QString &sessionId) {
    SessionTabPage *page =
        m_sessionTabs ? m_sessionTabs->pageById(sessionId) : nullptr;
    if (!page)
        return;
    if (m_miniWindow) {
        m_miniWindow->raise();
        m_miniWindow->activateWindow();
        return;
    }
    // 与悬浮球互斥
    if (m_floatingBall) {
        m_floatingBall->close();
        m_floatingBall = nullptr;
    }
    hide(); // 三种形态不同时存在（先隐藏主界面，再显示小窗）
    // 不挂到主窗口下：小窗是独立顶层窗口，主窗口最小化/隐藏都不影响它。
    // 生命周期由 WA_DeleteOnClose 与 ~SortitionMainWindow 收尾。
    auto *w = new MiniWindow(page, nullptr);
    w->setAttribute(Qt::WA_DeleteOnClose);
    m_miniWindow = w;
    // 小窗“返回”关闭后恢复主界面
    connect(w, &QDialog::finished, this, [this](int) { showMainWindow(); });
    // 小窗“关闭”按钮：只退出小窗，不退出程序；主界面由 finished 信号恢复
    connect(w, &MiniWindow::quitRequested, this, [w]() { w->close(); });
    w->show();
}

// 悬浮球位置：WMetaDocument 经 QJsonValue::fromVariant 序列化，QPoint
// 无法往返， 故拆成两个 int 键保存。
void SortitionMainWindow::saveFloatingBallPos(const QPoint &pos) {
    m_meta.setValue(QStringLiteral("floatingBallX"), pos.x());
    m_meta.setValue(QStringLiteral("floatingBallY"), pos.y());
    m_meta.save(metaFilePath());
}

QPoint SortitionMainWindow::floatingBallPos() const {
    if (!m_meta.contains(QStringLiteral("floatingBallX")) ||
        !m_meta.contains(QStringLiteral("floatingBallY")))
        return QPoint(-1, -1);
    return QPoint(m_meta.value(QStringLiteral("floatingBallX")).toInt(),
                  m_meta.value(QStringLiteral("floatingBallY")).toInt());
}

// 悬浮球模式（去动画）；位置持久化到 sortition_meta.json，与主界面/小窗互斥
void SortitionMainWindow::onRequestFloatingBall(const QString &sessionId) {
    SessionTabPage *page =
        m_sessionTabs ? m_sessionTabs->pageById(sessionId) : nullptr;
    if (!page)
        return;
    if (m_floatingBall) {
        m_floatingBall->raise();
        return;
    }
    if (m_miniWindow) {
        m_miniWindow->close();
        m_miniWindow = nullptr;
    }
    hide(); // 三种形态不同时存在（先隐藏主界面，再显示悬浮球）
    auto *ball = new FloatingBall(page, floatingBallPos());
    ball->setAttribute(Qt::WA_DeleteOnClose);
    connect(ball, &FloatingBall::positionChanged, this,
            [this](const QPoint &pos) { saveFloatingBallPos(pos); });
    connect(ball, &FloatingBall::returnToMain, this, [this]() {
        m_meta.save(metaFilePath());
        showMainWindow();
    });
    m_floatingBall = ball;
    ball->show();
}

// 恢复主界面显示（从小窗/悬浮球返回）
void SortitionMainWindow::showMainWindow() {
    // 存在「班级软件集合」且由其内嵌本插件时，本窗口不独立显示：从小窗/悬浮球
    // 返回只交回外壳，不再弹出一个单独的主界面（也避免退出小窗后程序只剩空窗）。
    if (!m_isMainWidget)
        return;
    show();
    raise();
    activateWindow();
}

// 框架选举结果：非主控件时本窗口完全不显示（否则会和真正的主控件窗口并存）
void SortitionMainWindow::setMainWidget(bool value) { m_isMainWidget = value; }

// URL 快捷方式入口：按 mode 进入三种窗口形态。内嵌在外壳中时主窗口不独立
// 显示（showMainWindow 会安全地 no-op），小窗/悬浮球仍可直接打开。
void SortitionMainWindow::showFromUrl(const QUrl &url) {
    const QString mode =
        QUrlQuery(url).queryItemValue(QStringLiteral("mode")).trimmed().toLower();
    const QString id =
        m_sessionTabs ? m_sessionTabs->activeSessionId() : QString();

    if (mode == QStringLiteral("mini")) {
        if (!id.isEmpty())
            onRequestMiniWindow(id);
        return;
    }
    if (mode == QStringLiteral("ball")) {
        if (!id.isEmpty())
            onRequestFloatingBall(id);
        return;
    }
    showMainWindow();
}

// 延后一个事件循环再应用：宿主的 show() 在主窗口构造之后调用，
// 若此处立即进入小窗/悬浮球并 hide()，会被随后的 show() 重新显示，故必须等
// show() 之后再执行。
void SortitionMainWindow::scheduleStartupMode() {
    QTimer::singleShot(0, this, [this]() { applyStartupMode(); });
}

void SortitionMainWindow::applyStartupMode() {
    if (!m_sessionTabs || !m_sortitionConfig)
        return;

    // 未被框架选举为主控件：不显示主界面，也不进入小窗/悬浮球
    if (!m_isMainWidget)
        return;

    // 默认启动界面 → 侧边栏页面索引（主界面 = 名单与权重页）
    const QString page =
        m_sortitionConfig->getValue(QStringLiteral("startupPage")).toString();
    int pageIndex = 0;
    if (page == QStringLiteral("抽人"))
        pageIndex = 1;
    else if (page == QStringLiteral("抽奖品"))
        pageIndex = 2;
    else if (page == QStringLiteral("分份"))
        pageIndex = 3;
    else if (page == QStringLiteral("历史"))
        pageIndex = 4;
    if (m_sidebar && pageIndex >= 0 && pageIndex < m_stack->count())
        m_sidebar->setCurrentIndex(pageIndex);

    // 仅当默认界面为“抽人”时，小窗/悬浮球才自动生效（并隐藏主窗口）；
    // 其它默认界面一律显示主窗口。
    const QString mode =
        m_sortitionConfig->getValue(QStringLiteral("startupMode")).toString();
    const QString id = m_sessionTabs->activeSessionId();
    if (page == QStringLiteral("抽人") && !id.isEmpty()) {
        if (mode == QStringLiteral("小窗")) {
            onRequestMiniWindow(id);
            return;
        }
        if (mode == QStringLiteral("悬浮球")) {
            onRequestFloatingBall(id);
            return;
        }
    }
    showMainWindow();
}

// ============================================================
// 页：抽取奖品 —— 左=奖品库存，右=中奖结果 + 控制条
// ============================================================
QWidget *SortitionMainWindow::buildPrizePage() {
    auto *page = new QWidget(this);
    auto *lay = new QHBoxLayout(page);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    auto *inv = new QGroupBox(QStringLiteral("奖品模板库"), page);
    inv->setMaximumWidth(460);
    auto *iv = new QVBoxLayout(inv);

    // 奖品清单：多份全局档案，可新建 / 切换 / 删除（类似名单档案）
    auto *listRow = new QHBoxLayout;
    listRow->addWidget(new QLabel(QStringLiteral("清单"), inv));
    m_prizeListCombo = new QComboBox(inv);
    m_prizeListCombo->setToolTip(QStringLiteral("选择要编辑/抽取的奖品清单"));
    connect(m_prizeListCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SortitionMainWindow::onSelectPrizeList);
    listRow->addWidget(m_prizeListCombo, 1);
    auto *newListButton = new QPushButton(QStringLiteral("新建"), inv);
    connect(newListButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onNewPrizeList);
    listRow->addWidget(newListButton);
    auto *delListButton = new QPushButton(QStringLiteral("删除"), inv);
    connect(delListButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onDeletePrizeList);
    listRow->addWidget(delListButton);
    iv->addLayout(listRow);

    // 中奖者来源名单（明确显示当前名单并支持切换）
    auto *rosterRow = new QHBoxLayout;
    rosterRow->addWidget(new QLabel(QStringLiteral("中奖名单"), inv));
    m_prizeRosterCombo = new QComboBox(inv);
    m_prizeRosterCombo->setToolTip(
        QStringLiteral("选择中奖者将从哪个名单中抽取"));
    rosterRow->addWidget(m_prizeRosterCombo, 1);
    iv->addLayout(rosterRow);

    m_prizeTable = new QTableWidget(0, 4, inv);
    m_prizeTable->setHorizontalHeaderLabels(
        {QStringLiteral("名称"), QStringLiteral("权重"),
         QStringLiteral("初始库存"), QStringLiteral("本次剩余")});
    m_prizeTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_prizeTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_prizeTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_prizeTable->setToolTip(
        QStringLiteral("「初始库存」为模板库定义，抽取不会改动它；\n「本次剩余」"
                       "是本次运行的可用库存，可随时点“重置库存”恢复"));
    iv->addWidget(m_prizeTable);
    // 编辑“初始库存”即视为该奖品本次库存重置为新值
    connect(m_prizeTable, &QTableWidget::itemChanged, this,
            &SortitionMainWindow::onPrizeTableItemChanged);

    // 底部控制区：数量一行，四个操作按钮一行水平等宽排列
    auto *countRow = new QHBoxLayout;
    countRow->addWidget(new QLabel(QStringLiteral("数量"), inv));
    m_prizeCountSpin = new QSpinBox(inv);
    m_prizeCountSpin->setRange(1, 100000);
    m_prizeCountSpin->setValue(1);
    countRow->addWidget(m_prizeCountSpin, 1);
    // 记住上次使用的数量（“保留上一次的最后参数”）
    connect(m_prizeCountSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int v) { m_meta.setValue(QStringLiteral("prizeCount"), v); });
    iv->addLayout(countRow);

    auto *stockRow = new QHBoxLayout;
    stockRow->setSpacing(6);
    auto *resetStockButton = new QPushButton(QStringLiteral("重置库存"), inv);
    resetStockButton->setToolTip(
        QStringLiteral("把“本次剩余”恢复为模板库的初始库存"));
    connect(resetStockButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onResetPrizeStock);
    stockRow->addWidget(resetStockButton, 1);
    auto *tplStockButton = new QPushButton(QStringLiteral("另存为模板库"), inv);
    tplStockButton->setToolTip(QStringLiteral(
        "以当前“本次剩余”作为初始库存，新建一份模板库清单（不改动原清单）"));
    connect(tplStockButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onSetStockAsTemplate);
    stockRow->addWidget(tplStockButton, 1);
    auto *addPrizeButton = new QPushButton(QStringLiteral("添加奖品"), inv);
    connect(addPrizeButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onAddPrizeRow);
    stockRow->addWidget(addPrizeButton, 1);
    auto *delPrizeButton = new QPushButton(QStringLiteral("删除奖品"), inv);
    connect(delPrizeButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onDeletePrizeRow);
    stockRow->addWidget(delPrizeButton, 1);
    iv->addLayout(stockRow);

    auto *invHint = new QLabel(
        QStringLiteral(
            "清单为“模板库”，抽取只扣减本次剩余库存，不会改动模板库。"),
        inv);
    invHint->setWordWrap(true);
    invHint->setStyleSheet(QStringLiteral("color:#888888;"));
    iv->addWidget(invHint);

    lay->addWidget(inv);
    lay->addWidget(makeVDivider(page));

    auto *right = new QWidget(page);
    auto *rv = new QVBoxLayout(right);
    rv->setContentsMargins(14, 0, 0, 0);
    rv->setSpacing(8);
    m_prizeResult = makeResultBrowser(right, QStringLiteral("等待抽取奖品..."));
    rv->addWidget(m_prizeResult, 1);

    auto *bar = new QWidget(right);
    bar->setFixedHeight(44);
    auto *bl = new QHBoxLayout(bar);
    bl->setContentsMargins(0, 4, 0, 0);
    bl->addStretch(1);
    auto *drawPrizeButton = new QPushButton(QStringLiteral("抽取奖品"), bar);
    drawPrizeButton->setObjectName(QStringLiteral("primaryButton"));
    connect(drawPrizeButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onDrawPrizes);
    bl->addWidget(drawPrizeButton);
    rv->addWidget(bar);

    lay->addWidget(right, 1);
    return page;
}

// ============================================================
// 页：分份数 —— 左=参数，右=结果 + 控制条
// ============================================================
QWidget *SortitionMainWindow::buildPortionPage() {
    auto *page = new QWidget(this);
    auto *lay = new QHBoxLayout(page);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    auto *params = new QGroupBox(QStringLiteral("分份参数"), page);
    params->setMaximumWidth(320);
    auto *form = new QFormLayout(params);

    // 模式：平均 / 随机
    m_portionModeCombo = new QComboBox(params);
    m_portionModeCombo->addItem(QStringLiteral("平均")); // 0
    m_portionModeCombo->addItem(QStringLiteral("随机")); // 1
    form->addRow(QStringLiteral("模式"), m_portionModeCombo);

    // 绑定名单（可选）：选择后份数固定为名单人数，并逐份对应到人
    m_portionRosterCombo = new QComboBox(params);
    m_portionRosterCombo->setToolTip(
        QStringLiteral("选择后：份数 = 名单人数，每份对应一个名单成员"));
    form->addRow(QStringLiteral("名单"), m_portionRosterCombo);

    m_totalSpin = new QDoubleSpinBox(params);
    m_totalSpin->setRange(0.01, 1.0e9);
    m_totalSpin->setDecimals(3);
    m_totalSpin->setValue(100.0);
    form->addRow(QStringLiteral("总数"), m_totalSpin);

    m_portionCountSpin = new QSpinBox(params);
    m_portionCountSpin->setRange(1, 100000);
    m_portionCountSpin->setValue(5);
    form->addRow(QStringLiteral("份数"), m_portionCountSpin);

    m_minPartSpin = new QDoubleSpinBox(params);
    m_minPartSpin->setRange(0.001, 1.0e9);
    m_minPartSpin->setDecimals(3);
    m_minPartSpin->setValue(1.0);
    form->addRow(QStringLiteral("最小份"), m_minPartSpin);

    m_maxPartSpin = new QDoubleSpinBox(params);
    m_maxPartSpin->setRange(0.001, 1.0e9);
    m_maxPartSpin->setDecimals(3);
    m_maxPartSpin->setValue(50.0);
    form->addRow(QStringLiteral("最大份"), m_maxPartSpin);

    m_unitSpin = new QDoubleSpinBox(params);
    m_unitSpin->setRange(0.001, 1.0e9);
    m_unitSpin->setDecimals(3);
    m_unitSpin->setValue(2.5);
    form->addRow(QStringLiteral("最小单位"), m_unitSpin);

    m_portionHint = new QLabel(params);
    m_portionHint->setWordWrap(true);
    m_portionHint->setStyleSheet(QStringLiteral("color:#888888;"));
    form->addRow(m_portionHint);

    lay->addWidget(params);
    lay->addWidget(makeVDivider(page));

    auto *right = new QWidget(page);
    auto *rv = new QVBoxLayout(right);
    rv->setContentsMargins(14, 0, 0, 0);
    rv->setSpacing(8);
    m_resultList = makeResultBrowser(right, QStringLiteral("等待分份..."));
    rv->addWidget(m_resultList, 1);

    auto *bar = new QWidget(right);
    bar->setFixedHeight(44);
    auto *bl = new QHBoxLayout(bar);
    bl->setContentsMargins(0, 4, 0, 0);
    bl->addStretch(1);
    auto *runButton = new QPushButton(QStringLiteral("执行分份"), bar);
    runButton->setObjectName(QStringLiteral("primaryButton"));
    connect(runButton, &QPushButton::clicked, this,
            &SortitionMainWindow::onRunPortionDemo);
    bl->addWidget(runButton);
    rv->addWidget(bar);

    connect(m_portionModeCombo, &QComboBox::currentIndexChanged, this,
            &SortitionMainWindow::updatePortionControls);
    connect(m_portionRosterCombo, &QComboBox::currentIndexChanged, this,
            &SortitionMainWindow::updatePortionControls);

    lay->addWidget(right, 1);
    return page;
}

// ============================================================
// 页：历史 —— 全量一览 + 清空
// ============================================================
QWidget *SortitionMainWindow::buildHistoryPage() {
    auto *page = new QWidget(this);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);

    auto *bar = new QWidget(page);
    bar->setFixedHeight(44);
    auto *bl = new QHBoxLayout(bar);
    bl->setContentsMargins(0, 4, 0, 0);
    bl->addWidget(new QLabel(QStringLiteral("历史记录"), bar));
    bl->addStretch(1);
    auto *historyBtn = new QPushButton(QStringLiteral("清空"), bar);
    connect(historyBtn, &QPushButton::clicked, this,
            &SortitionMainWindow::onClearHistory);
    bl->addWidget(historyBtn);
    lay->addWidget(bar);

    m_historyList = makeResultBrowser(page, QStringLiteral("暂无历史记录"));
    lay->addWidget(m_historyList, 1);
    return page;
}

// ============================================================
// 侧边栏 / WECore 设置（WConfig）
// ============================================================
void SortitionMainWindow::onSidebarItemActivated(int index) {
    // 设置页已内嵌为内容堆栈第 6 页，切换过去时刷新其显示
    if (index == 5 && m_settingsWidget)
        m_settingsWidget->refreshDisplay();
    // 历史页在切回时重新聚合：离开期间可能有新的抽取/清空，否则会显示旧内容
    else if (index == 4)
        refreshHistoryList();
}

void SortitionMainWindow::initSortitionConfig() {
    using namespace we::config;

    const QString subConfigPath = dataFilePath(QStringLiteral("config.json"));

    m_meta.load(metaFilePath(), true);
    // 首次运行尚无 meta 文件：先落盘一份默认文档，避免每次启动都打印读取失败。
    if (!QFileInfo::exists(metaFilePath()))
        m_meta.save(metaFilePath());

    // 子配置：本插件设置，独立保存在插件数据目录下的 config.json；
    // 仍挂载到宿主以共用同一套设置界面（保存时各写各的文件）
    m_sortitionTemplate = new WConfigTemplate;
    m_sortitionTemplate->addSelect(
        "", "mode",
        WConfigItemInfo()
            .defaultValue("random")
            .displayName(QStringLiteral("默认抽取模式"))
            .options(QStringList()
                                                                                                     << "random" << "fair" << "weighted" << "group"));
    m_sortitionTemplate->addInt("", "drawCount",
                                WConfigItemInfo().defaultValue(3).displayName(
                                    QStringLiteral("抽取人数 / 组数")));
    m_sortitionTemplate->addInt("", "perGroup",
                                WConfigItemInfo().defaultValue(5).displayName(
                                    QStringLiteral("每组人数")));
    m_sortitionTemplate->addInt("", "prizeCount",
                                WConfigItemInfo().defaultValue(1).displayName(
                                    QStringLiteral("抽取奖品数量")));
    m_sortitionTemplate->addDouble(
        "", "portionTotal",
        WConfigItemInfo().defaultValue(100.0).decimalPlaces(3).displayName(
            QStringLiteral("分份总数")));
    m_sortitionTemplate->addInt("", "portionCount",
                                WConfigItemInfo().defaultValue(5).displayName(
                                    QStringLiteral("分份份数")));
    m_sortitionTemplate->addDouble(
        "", "portionUnit",
        WConfigItemInfo().defaultValue(2.5).decimalPlaces(3).displayName(
            QStringLiteral("分份最小单位")));
    m_sortitionTemplate->addBool("", "restoreSession",
                                 WConfigItemInfo().defaultValue(true).displayName(
                                     QStringLiteral("启动时恢复上次会话")));
    m_sortitionTemplate->addBool("", "saveGeometry",
                                 WConfigItemInfo().defaultValue(true).displayName(
                                     QStringLiteral("退出时保存窗口几何")));
    m_sortitionTemplate->addSelect(
        "", "startupPage",
        WConfigItemInfo()
            .defaultValue(QStringLiteral("名单与权重"))
            .displayName(QStringLiteral("默认启动界面"))
            .description(QStringLiteral("打开程序时进入的页面"))
            .options(QStringList()
                                                                                                                                                                             << QStringLiteral("名单与权重") << QStringLiteral("抽人")
                                                                                                                                                                                           << QStringLiteral("抽奖品") << QStringLiteral("分份")
                                                                                                                                                                                           << QStringLiteral("历史")));
    m_sortitionTemplate->addSelect(
        "", "startupMode",
        WConfigItemInfo()
            .defaultValue(QStringLiteral("主窗口"))
            .displayName(QStringLiteral("启动窗口"))
            .description(QStringLiteral(
                                                                                                                         "仅当默认启动界面为“抽人”时，小窗/悬浮球才自动生效"))
            .options(QStringList()
                                                                                                                                                                                                  << QStringLiteral("主窗口") << QStringLiteral("小窗")
                                                                                                                                                                                                                << QStringLiteral("悬浮球")));
    m_sortitionTemplate->setViewerMeta("", QStringLiteral("Sortition"),
                                       QStringLiteral("抽签工具设置"));
    // 「关于」页：容器型 display 项，具体内容由设置控件填装（见
    // buildSettingsPage）。
    m_sortitionTemplate->addCustom("About", "Content", QStringLiteral("display"));
    m_sortitionTemplate->setViewerMeta("About", QStringLiteral("关于"),
                                       QStringLiteral("版本、作者与项目主页"));

    // 作为 Active main widget（独立应用）时，像 WStyle 那样把 WECore 基础设置
    // 与样式模板一并构建进本插件的设置模板，设置页因此同时显示三者；在
    // ClassSuite 中只显示本插件自己的设置。
    if (m_standalone) {
        WCoreSettings::buildTemplate(*m_sortitionTemplate);
        we::style::WStyle::buildTemplate(*m_sortitionTemplate,
                                         QString::fromLatin1(Config::Style));
    }

    m_sortitionConfig = new WConfig;
    m_sortitionConfig->initialize(subConfigPath, m_sortitionTemplate);
    // 首次运行尚无 config.json：按模板默认值落盘一次，避免每次启动都读失败。
    if (!QFileInfo::exists(subConfigPath))
        m_sortitionConfig->save();
    registerSettingsGroups();

    // 宿主配置仅用于读取协议号等框架级设置。
    m_config = we::WE::inst()->getWEClass()->configManager();
}

// 内嵌设置页：把 WECore 的 WConfigWidget
// 作为普通控件放进内容堆栈（不再新开窗口）
QWidget *SortitionMainWindow::buildSettingsPage() {
    using namespace we::config;

    auto *page = new QWidget;
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);

    // 模板在独立运行时已包含基础设置与样式，这里统一使用本插件配置即可。
    m_settingsWidget = new WConfigWidget(m_sortitionConfig, page);
    m_settingsWidget->setWindowFlags(Qt::Widget);
    m_settingsWidget->setItemAdjuster(
        QStringLiteral("About"), QStringLiteral("Content"),
        [](WConfigItemWidget *item) {
            QWidget *host = item ? item->editorWidget() : nullptr;
            if (!host || !host->layout() || host->layout()->count() > 0)
                return;
            host->layout()->addWidget(buildAboutPanel(host));
        });
    l->addWidget(m_settingsWidget);

    // 保存成功：同步本插件偏好与样式
    connect(m_settingsWidget, &QDialog::accepted, this, [this] {
        applyPreferences();
        if (m_standalone) {
            // 基础设置与样式保存在本插件模板中，同步回宿主并立即应用。
            WCoreSettings::syncToHost(m_sortitionConfig);
        } else if (auto *style = we::style::WStyle::active()) {
            style->applyFromValues(m_config->document()
                                       ->toVariant()
                                       .toMap()
                                       .value(Config::Style)
                                       .toMap());
        }
        // 协议号改动立即生效：重新注册系统协议并刷新内部分发器
        if (auto *urlScheme = we::WE::inst()->getWEClass()->urlScheme()) {
            const QVariantMap root = m_config->document()->toVariant().toMap();
            const QString schemePath =
                we::config::WCoreSettings::path(Config::UrlScheme);
            const QString value =
                (root.contains(schemePath)
                                       ? root.value(schemePath)
                                       : root.value(QString::fromLatin1(Config::UrlScheme)))
                                      .toString()
                                      .trimmed();
            if (!value.isEmpty() && value.compare(urlScheme->instanceScheme(),
                                                  Qt::CaseInsensitive) != 0) {
                QString error;
                if (!urlScheme->setInstanceScheme(value, &error))
                    QMessageBox::warning(this, QStringLiteral("通信协议号"), error);
            }
        }
    });
    // 取消：内嵌模式下 WConfigWidget 会 close()
    // 隐藏自身，这里重新显示以保持页面可见
    connect(m_settingsWidget, &QDialog::rejected, this, [this] {
        if (m_settingsWidget)
            m_settingsWidget->show();
    });
    return page;
}

namespace {
// 与 Quantify 的 gridButtons 一致：用一列网格布局排布分组内的成员项，
// 保证成员标题与分组标题左对齐、宽度占满。
we::config::WConfigGroupLayoutBuilder sortitionGroupGrid() {
    return [](we::config::WConfigGroupWidget *group) -> QLayout * {
        auto *grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(6);
        int row = 0;
        for (const auto &member : std::as_const(group->groupSpec()->members)) {
            if (we::config::WConfigItemWidget *item =
                group->memberWidget(member.first))
                grid->addWidget(item, row++, 0);
        }
        grid->setColumnStretch(0, 1);
        return grid;
    };
}
} // namespace

void SortitionMainWindow::registerSettingsGroups() {
    using namespace we::config;
    if (!m_sortitionConfig || !m_sortitionConfig->document() ||
        !m_sortitionConfig->document()->root())
        return;

    // 以 Sortition 子配置的根视图作为注册目标（与 Quantify 一致）：挂载之后它
    // 就是宿主设置树中的 "Sortition" 节点，因此这里直接取自己的 root()。
    WConfigViewer *viewer = m_sortitionConfig->document()->root();

    WConfigGroupSpec draw;
    draw.groupId = "draw";
    draw.displayName = QStringLiteral("抽取");
    draw.members = {{"mode", WConfigItemMode::Inline},
                    {"drawCount", WConfigItemMode::Inline},
                    {"perGroup", WConfigItemMode::Inline}};
    draw.layoutBuilder = sortitionGroupGrid();
    viewer->addGroup(draw);

    WConfigGroupSpec prize;
    prize.groupId = "prize";
    prize.displayName = QStringLiteral("奖品");
    prize.members = {{"prizeCount", WConfigItemMode::Inline}};
    prize.layoutBuilder = sortitionGroupGrid();
    viewer->addGroup(prize);

    WConfigGroupSpec portion;
    portion.groupId = "portion";
    portion.displayName = QStringLiteral("分份");
    portion.members = {{"portionTotal", WConfigItemMode::Inline},
                       {"portionCount", WConfigItemMode::Inline},
                       {"portionUnit", WConfigItemMode::Inline}};
    portion.layoutBuilder = sortitionGroupGrid();
    viewer->addGroup(portion);

    WConfigGroupSpec startup;
    startup.groupId = "startup";
    startup.displayName = QStringLiteral("启动与窗口");
    startup.members = {{"restoreSession", WConfigItemMode::Inline},
                       {"saveGeometry", WConfigItemMode::Inline},
                       {"startupPage", WConfigItemMode::Inline},
                       {"startupMode", WConfigItemMode::Inline}};
    startup.layoutBuilder = sortitionGroupGrid();
    viewer->addGroup(startup);
}

SortitionMainWindow::~SortitionMainWindow() {
    // 小窗/悬浮球已是独立顶层窗口，主窗口销毁时需显式关闭。
    if (m_miniWindow)
        m_miniWindow->close();
    if (m_floatingBall)
        m_floatingBall->close();
    m_store.save();
}

// 新建名单：清空编辑区（combo 选「临时名单」），保存时生成新档案
void SortitionMainWindow::onNewRoster() {
    if (!confirmDiscardRosterEdits(QStringLiteral("新建名单")))
        return;
    m_currentRoster = SrtRoster();
    m_rosterCombo->setCurrentIndex(0);
    m_rosterNameEdit->clear();
    populateRosterTable();
    markRosterClean();
    m_rosterNameEdit->setFocus();
}

// 删除名单：不可逆，且需提示引用了该名单的会话
void SortitionMainWindow::onDeleteRoster() {
    const int idx = m_rosterCombo->currentIndex();
    if (idx <= 0) {
        QMessageBox::information(
            this, QStringLiteral("删除名单"),
            QStringLiteral("请先在下拉框中选择一个已保存的名单档案。"));
        return;
    }
    const SrtRoster roster = m_store.rosters().at(idx - 1);

    int refs = 0;
    for (const SrtSession &s : m_store.sessions())
        if (s.rosterIds.contains(roster.id))
            ++refs;

    QString msg =
        QStringLiteral("确定删除名单“%1”吗？此操作不可撤销。").arg(roster.name);
    if (refs > 0)
        msg += QStringLiteral(
                   "\n\n有 %1 个会话引用了该名单，删除后这些会话将回退到首个名单。")
                   .arg(refs);
    if (QMessageBox::question(this, QStringLiteral("删除名单"), msg,
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes)
        return;

    m_store.removeRoster(roster.id);
    m_store.save();

    m_currentRoster = SrtRoster();
    refreshRosterCombo();
    m_rosterCombo->setCurrentIndex(0);
    m_rosterNameEdit->clear();
    populateRosterTable();
    markRosterClean();
    m_statusLabel->setText(QStringLiteral("已删除名单“%1”").arg(roster.name));
}

void SortitionMainWindow::refreshRosterCombo() {
    m_rosterCombo->blockSignals(true);
    m_rosterCombo->clear();
    m_rosterCombo->addItem(QStringLiteral("（临时名单）"));
    for (const SrtRoster &r : m_store.rosters())
        m_rosterCombo->addItem(r.name);
    m_rosterCombo->blockSignals(false);

    refreshAuxRosterCombos();
}

// 奖品页 / 分份页的名单下拉：项目数据存 rosterId，空串表示不使用名单
void SortitionMainWindow::refreshAuxRosterCombos() {
    if (!m_prizeRosterCombo || !m_portionRosterCombo)
        return;

    const QString activeRosterId =
        (m_sessionTabs && m_sessionTabs->activePage())
                                       ? m_sessionTabs->activePage()->session().rosterIds.value(0)
                                       : QString();

    // 奖品页：默认跟随当前会话名单（无则首个名单）
    {
        const QString prev = m_prizeRosterCombo->currentData().toString();
        m_prizeRosterCombo->blockSignals(true);
        m_prizeRosterCombo->clear();
        m_prizeRosterCombo->addItem(QStringLiteral("（不使用名单）"), QString());
        for (const SrtRoster &r : m_store.rosters())
            m_prizeRosterCombo->addItem(
                QStringLiteral("%1（%2人）").arg(r.name).arg(r.entrants.size()),
                r.id);
        int idx = m_prizeRosterCombo->findData(prev);
        if (idx <= 0 && !activeRosterId.isEmpty())
            idx = m_prizeRosterCombo->findData(activeRosterId);
        if (idx <= 0 && m_prizeRosterCombo->count() > 1)
            idx = 1;
        m_prizeRosterCombo->setCurrentIndex(idx < 0 ? 0 : idx);
        m_prizeRosterCombo->blockSignals(false);
    }

    // 分份页：默认不绑定名单
    {
        const QString prev = m_portionRosterCombo->currentData().toString();
        m_portionRosterCombo->blockSignals(true);
        m_portionRosterCombo->clear();
        m_portionRosterCombo->addItem(QStringLiteral("（不使用名单）"), QString());
        for (const SrtRoster &r : m_store.rosters())
            m_portionRosterCombo->addItem(
                QStringLiteral("%1（%2人）").arg(r.name).arg(r.entrants.size()),
                r.id);
        int idx = m_portionRosterCombo->findData(prev);
        if (idx < 0)
            idx = 0;
        m_portionRosterCombo->setCurrentIndex(idx);
        m_portionRosterCombo->blockSignals(false);
    }

    updatePortionControls();
}

// 双击表头：把该列整体变成一个编辑框（每行对应一行的内容），
// 提交后一次性写回整列，效果等同原来的“快捷录入”。
void SortitionMainWindow::onRosterHeaderDoubleClicked(int column) {
    if (column < 0 || column >= m_weightTable->columnCount())
        return;
    // 已有编辑框时先提交上一列
    if (m_columnEditor)
        finishRosterColumnEdit(true);

    auto *editor = new ColumnEditor(m_weightTable->viewport());
    m_columnEditor = editor;
    m_columnEditIndex = column;

    QStringList lines;
    for (int r = 0; r < m_weightTable->rowCount(); ++r) {
        QTableWidgetItem *item = m_weightTable->item(r, column);
        lines.append(item ? item->text() : QString());
    }
    editor->setPlainText(lines.join(QChar('\n')));
    editor->setToolTip(
        column == 0
            ? QStringLiteral(
                  "每行一个姓名，行数即人数；Ctrl+Enter 或点击别处提交，Esc 取消")
            : QStringLiteral(
                  "每行对应一行的内容；Ctrl+Enter 或点击别处提交，Esc 取消"));
    editor->setStyleSheet(QStringLiteral(
        "QPlainTextEdit{background:#FFFFFF;border:2px solid #0078D4;"
        "font:12px \"Microsoft YaHei\";padding:2px;}"));
    editor->setGeometry(m_weightTable->columnViewportPosition(column), 0,
                        m_weightTable->columnWidth(column),
                        m_weightTable->viewport()->height());
    editor->show();
    editor->setFocus();
    editor->selectAll();
    editor->finish = [this, editor](bool commit) {
        if (m_columnEditor != editor)
            return;
        finishRosterColumnEdit(commit);
    };
}

// 结束整列编辑：commit=true 写回该列，false 丢弃
void SortitionMainWindow::finishRosterColumnEdit(bool commit) {
    QPlainTextEdit *editor = m_columnEditor;
    if (!editor)
        return;
    const int column = m_columnEditIndex;
    m_columnEditor = nullptr;
    m_columnEditIndex = -1;

    const QString text = editor->toPlainText();
    editor->hide();
    editor->deleteLater();

    if (!commit)
        return;

    static const QRegularExpression lineBreak(QStringLiteral("[\\r\\n]"));
    QStringList lines = text.split(lineBreak);
    if (column == 0) {
        // 姓名列：整列替换，空行忽略（行数即人数，与快捷录入一致）
        QStringList cleaned;
        for (const QString &line : std::as_const(lines))
            if (!line.trimmed().isEmpty())
                cleaned.append(line.trimmed());
        lines = cleaned;
        while (lines.size() > m_weightTable->rowCount()) {
            const int row = m_weightTable->rowCount();
            m_weightTable->insertRow(row);
            m_weightTable->setItem(row, 1, new QTableWidgetItem);
            m_weightTable->setItem(row, 2, new QTableWidgetItem(QStringLiteral("1")));
        }
        while (lines.size() < m_weightTable->rowCount())
            m_weightTable->removeRow(m_weightTable->rowCount() - 1);
    } else {
        while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
            lines.removeLast();
    }

    for (int i = 0; i < lines.size() && i < m_weightTable->rowCount(); ++i) {
        QTableWidgetItem *item = m_weightTable->item(i, column);
        if (!item) {
            item = new QTableWidgetItem;
            m_weightTable->setItem(i, column, item);
        }
        item->setText(lines.at(i).trimmed());
    }

    // 表格是最终来源：立即同步人数与内容，保存时不会丢人
    syncRosterFromTable();
    m_rosterTableDirty = true;
    m_statusLabel->setText(
        QStringLiteral("已批量更新「%1」列，共 %2 人；点“保存名单”写入档案")
            .arg(m_weightTable->horizontalHeaderItem(column)
                     ? m_weightTable->horizontalHeaderItem(column)->text()
                     : QString())
            .arg(m_currentRoster.entrants.size()));
}

void SortitionMainWindow::onSelectRoster(int index) {
    if (index <= 0) // 0 为"临时名单"
        return;
    const auto &rosters = m_store.rosters();
    if (index - 1 >= rosters.size())
        return;
    if (!confirmDiscardRosterEdits(QStringLiteral("切换名单档案"))) {
        // 回退下拉到当前档案（屏蔽信号避免递归）
        const int back = m_currentRoster.id.isEmpty()
                             ? 0
                             : m_store.rosterIndexByName(m_currentRoster.name) + 1;
        m_rosterCombo->blockSignals(true);
        m_rosterCombo->setCurrentIndex(back);
        m_rosterCombo->blockSignals(false);
        return;
    }
    const SrtRoster &r = rosters.at(index - 1);

    m_rosterNameEdit->setText(r.name);
    m_currentRoster = r;
    populateRosterTable();
    markRosterClean();
}

void SortitionMainWindow::onSaveRoster() {
    // 打开中的整列编辑框先提交，避免刚输入的内容被丢弃
    if (m_columnEditor)
        finishRosterColumnEdit(true);
    syncRosterFromTable(); // 表格是姓名 / 分组 / 权重的最终来源

    SrtRoster roster = m_currentRoster;
    if (roster.entrants.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("保存名单"),
                             QStringLiteral("名单为空，无法保存。"));
        return;
    }

    roster.name = m_rosterNameEdit->text().trimmed();
    if (roster.name.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("保存名单"),
                             QStringLiteral("请填写档案名。"));
        return;
    }

    // 若当前编辑的是已有档案，则复用其 id 以保持 RecordId 稳定
    const int idx = m_rosterCombo->currentIndex();
    if (idx > 0) {
        const auto &existing = m_store.rosters().at(idx - 1);
        roster.id = existing.id;
    } else {
        roster.id = QStringLiteral("R%1").arg(QDateTime::currentMSecsSinceEpoch());
    }

    m_store.upsertRoster(roster);
    m_store.save();
    m_currentRoster = roster;
    // 先清标记再刷新下拉：setCurrentIndex 会触发 onSelectRoster，
    // 若此时仍为“未保存”状态会误弹确认框
    markRosterClean();
    refreshRosterCombo();
    m_rosterCombo->setCurrentIndex(m_store.rosterIndexByName(roster.name) + 1);
    m_statusLabel->setText(QStringLiteral("已保存名单“%1”（%2 人）")
                               .arg(roster.name)
                               .arg(roster.entrants.size()));
}

// 从统一名单（RosterPlugin）导入：按 id 合并，不清空本插件已有条目
void SortitionMainWindow::onImportSharedRoster() {
    QList<rt::Roster> rosters;
    if (!rt::RosterStore::loadAll(rosters) || rosters.isEmpty()) {
        QMessageBox::information(
            this, QStringLiteral("提示"),
            QStringLiteral("统一名单为空或尚未创建，请先在「名单」插件中维护。"));
        return;
    }
    QStringList names;
    for (const rt::Roster &r : std::as_const(rosters))
        names.append(r.name.trimmed().isEmpty() ? r.id : r.name);
    bool ok = false;
    const QString choice =
        QInputDialog::getItem(this, QStringLiteral("选择统一名单"),
                                                 QStringLiteral("名单："), names, 0, false, &ok);
    if (!ok)
        return;
    rt::Roster roster = rosters.at(names.indexOf(choice));
    if (roster.members.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("该名单没有成员。"));
        return;
    }
    // 表格是当前编辑内容，先同步，避免导入覆盖未同步的编辑
    syncRosterFromTable();

    int added = 0, updated = 0;
    for (const rt::RosterMember &rm : std::as_const(roster.members)) {
        const QString name = rt::memberDisplayName(rm);
        if (name.isEmpty())
            continue;
        SrtEntrant *target = nullptr;
        if (!rm.id.isEmpty())
            for (SrtEntrant &e : m_currentRoster.entrants)
                if (e.id == rm.id) {
                    target = &e;
                    break;
                }
        if (!target) {
            SrtEntrant e;
            e.id = rm.id;
            // 空 id 或与现有条目重复时重新生成
            bool duplicated = e.id.isEmpty();
            while (duplicated) {
                e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                duplicated = false;
                for (const SrtEntrant &x : std::as_const(m_currentRoster.entrants))
                    if (x.id == e.id) {
                        duplicated = true;
                        break;
                    }
            }
            e.name = name;
            m_currentRoster.entrants.append(e);
            target = &m_currentRoster.entrants.last();
            ++added;
        } else {
            ++updated;
        }
        target->name = name;
        target->group = rt::normalizeGroupKey(rm.group);
        // 附加归类写入标签（形如「性别:男」）
        target->tags.clear();
        for (const rt::RosterAttribute &a : std::as_const(roster.attributes)) {
            const QString value = rm.attributes.value(a.key).trimmed();
            if (!value.isEmpty())
                target->tags.append(a.name + QLatin1Char(':') + value);
        }
    }

    populateRosterTable();
    m_rosterTableDirty = true;
    m_statusLabel->setText(
        QStringLiteral("已从统一名单导入：新增 %1 人，更新 %2 人（记得保存名单）")
            .arg(added)
            .arg(updated));
}

// 导出到统一名单：按 id 合并（保留对方已有字段），不清空对方数据
void SortitionMainWindow::onExportSharedRoster() {
    syncRosterFromTable();

    QList<rt::Roster> rosters;
    rt::RosterStore::loadAll(rosters);

    // 目标名单：可选已有名单，也可直接输入新名称
    QString defaultName =
        rosters.isEmpty() ? QStringLiteral("统一名单") : rosters.first().name;
    QStringList names;
    for (const rt::Roster &r : std::as_const(rosters))
        names.append(r.name);
    if (names.isEmpty())
        names.append(defaultName);
    int defaultIndex = names.indexOf(defaultName);
    if (defaultIndex < 0) {
        names.prepend(defaultName);
        defaultIndex = 0;
    }
    bool ok = false;
    const QString target =
        QInputDialog::getItem(
                               this, QStringLiteral("导出到统一名单"),
                               QStringLiteral("目标名单（可选已有或输入新名称）："), names,
                               defaultIndex, true, &ok)
                               .trimmed();
    if (!ok || target.isEmpty())
        return;

    rt::Roster roster;
    const bool exists = rt::findRosterByName(rosters, target) != nullptr;
    if (exists)
        roster = *rt::findRosterByName(rosters, target);
    else {
        roster.id = rt::RosterStore::newRosterId(rosters);
        roster.name = target;
    }

    int exported = 0;
    for (const SrtEntrant &e : std::as_const(m_currentRoster.entrants)) {
        const QString name = e.name.trimmed();
        if (name.isEmpty())
            continue;
        QString id = e.id;
        if (id.isEmpty())
            id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        rt::RosterMember &m = rt::upsertMember(roster, id);
        m.zhName = name;
        m.group = rt::normalizeGroupKey(e.group);
        for (const QString &tag : e.tags) {
            int pos = tag.indexOf(QLatin1Char(':'));
            if (pos < 0)
                pos = tag.indexOf(QChar(0xFF1A)); // 全角冒号
            if (pos <= 0)
                continue;
            const QString attrName = tag.left(pos).trimmed();
            const QString value = tag.mid(pos + 1).trimmed();
            if (attrName.isEmpty() || value.isEmpty())
                continue;
            const QString attrKey = rt::ensureAttribute(roster, attrName).key;
            m.attributes.insert(attrKey, value);
        }
        ++exported;
    }

    if (exists) {
        if (rt::Roster *dst = rt::findRosterByName(rosters, target))
            *dst = roster;
    } else {
        rosters.append(roster);
    }

    if (!rt::RosterStore::saveAll(rosters)) {
        QMessageBox::warning(this, QStringLiteral("导出失败"),
                             QStringLiteral("无法写入统一名单文件：%1")
                                 .arg(rt::RosterStore::sharedRostersFilePath()));
        return;
    }
    m_statusLabel->setText(
        QStringLiteral("已导出 %1 人到名单“%2”").arg(exported).arg(target));
}

void SortitionMainWindow::refreshStatus() {
    auto *portion = m_kernel->portionStrategies();
    Q_UNUSED(portion);
    m_statusLabel->setText(QStringLiteral("Sortition 抽签已加载。"));
    /*内核扩展点现状：分份策略注册
         %1 项：%2") .arg(portion->count())
         .arg(portion->keys().join(QStringLiteral(", "))));*/
}

void SortitionMainWindow::populateRosterTable() {
    // 逐格 setItem 会触发 itemChanged，程序化填充期间屏蔽信号，
    // 否则每次载入档案都会被误标为“未保存修改”
    m_weightTable->blockSignals(true);
    m_weightTable->setRowCount(0);
    for (const SrtEntrant &e : std::as_const(m_currentRoster.entrants)) {
        const int row = m_weightTable->rowCount();
        m_weightTable->insertRow(row);
        m_weightTable->setItem(row, 0, new QTableWidgetItem(e.name));
        m_weightTable->setItem(row, 1, new QTableWidgetItem(e.group));
        m_weightTable->setItem(row, 2,
                               new QTableWidgetItem(QString::number(e.baseWeight)));
    }
    m_weightTable->blockSignals(false);

    // 名单变更后刷新所有会话标签页（参与人列表 / 计数 / 统计）
    if (m_sessionTabs)
        m_sessionTabs->reloadAllPages();
}

// 表格 -> 当前名单：姓名 / 分组 / 权重
void SortitionMainWindow::syncRosterFromTable() {
    const int rows = m_weightTable->rowCount();
    // 表格行数即最终人数：多删少补（新增行先占位，姓名在下面同步）
    while (m_currentRoster.entrants.size() > rows)
        m_currentRoster.entrants.removeLast();
    while (m_currentRoster.entrants.size() < rows) {
        SrtEntrant e;
        e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_currentRoster.entrants.append(e);
    }

    // 第 i 行对应 m_currentRoster.entrants[i]
    for (int i = 0; i < rows; ++i) {
        SrtEntrant &e = m_currentRoster.entrants[i];
        if (m_weightTable->item(i, 0)) {
            const QString name = m_weightTable->item(i, 0)->text().trimmed();
            if (!name.isEmpty())
                e.name = name;
        }
        if (m_weightTable->item(i, 1))
            e.group = m_weightTable->item(i, 1)->text().trimmed();
        if (m_weightTable->item(i, 2)) {
            const double w = m_weightTable->item(i, 2)->text().toDouble();
            if (w > 0.0)
                e.baseWeight = w;
        }
    }
}

void SortitionMainWindow::markRosterClean() { m_rosterTableDirty = false; }

bool SortitionMainWindow::hasUnappliedRosterEdits() const {
    return m_rosterTableDirty;
}

// 有未保存修改时先确认；返回 false 表示用户取消
bool SortitionMainWindow::confirmDiscardRosterEdits(const QString &action) {
    // 先把打开中的整列编辑框提交，否则未保存标记不准确
    if (m_columnEditor)
        finishRosterColumnEdit(true);
    if (!hasUnappliedRosterEdits())
        return true;
    return QMessageBox::question(
               this, QStringLiteral("未保存的修改"),
               QStringLiteral(
                   "当前名单有未保存的修改，%1将丢弃这些修改，是否继续？")
                   .arg(action),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) == QMessageBox::Yes;
}

void SortitionMainWindow::refreshHistoryList() {
    // 一次抽取一条，最新批次排在最前；名单/模式/会话都显示可读名称
    const QList<SrtHistoryEntry> entries = m_store.history();
    QStringList lines;
    lines.reserve(entries.size());
    int persons = 0;
    for (int i = entries.size() - 1; i >= 0; --i) {
        const SrtHistoryEntry &e = entries.at(i);
        const SrtSession *s =
            e.sessionId.isEmpty() ? nullptr : m_store.sessionById(e.sessionId);
        const QString sessionName = s ? s->name : QStringLiteral("—");

        QString rosterName = QStringLiteral("临时名单");
        if (e.rosterId == QLatin1String("temp"))
            rosterName = QStringLiteral("（无名单）");
        else if (!e.rosterId.isEmpty())
            rosterName = m_store.rosterById(e.rosterId)
                             ? m_store.rosterById(e.rosterId)->name
                             : QStringLiteral("（名单已删除）");

        const QString modeStr = e.mode == QLatin1String("prize")
                                    ? QStringLiteral("抽奖品")
                                    : modeDisplayName(modeFromString(e.mode));
        persons += e.entrantNames.size();
        lines.append(QStringLiteral("%1　[%2]　%3　%4　%5人：%6")
                         .arg(e.when, sessionName, rosterName, modeStr)
                         .arg(e.entrantNames.size())
                         .arg(e.entrantNames.join(QStringLiteral(", "))));
    }
    resultLines(m_historyList,
                QStringLiteral("历史记录（共 %1 批，%2 人次）")
                    .arg(lines.size())
                    .arg(persons),
                lines);
}

void SortitionMainWindow::onClearHistory() {
    const int count = m_store.history().size();
    if (count == 0) {
        m_statusLabel->setText(QStringLiteral("暂无历史记录可清空"));
        return;
    }
    if (QMessageBox::question(this, QStringLiteral("清空历史记录"),
                              QStringLiteral("将清空所有会话的历史记录（共 %1 "
                                             "批），此操作不可撤销。\n是否继续？")
                                  .arg(count),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes)
        return;
    m_store.clearHistory();
    m_store.save();
    refreshHistoryList();
    // 各会话页底部的“抽取历史/统计”也要同步，否则仍显示已删除的记录
    if (m_sessionTabs)
        m_sessionTabs->refreshAllHistoryViews();
    m_statusLabel->setText(
        QStringLiteral("已清空历史记录（共 %1 批）").arg(count));
}

// ============================================================
// 奖品清单（全局档案库，类似名单档案）
// ============================================================
void SortitionMainWindow::initPrizeLists() {
    // 首次运行：播种一份默认清单，便于直接使用
    if (m_store.prizeLists().isEmpty()) {
        SrtPrizeList def;
        def.id = QStringLiteral("PL%1").arg(QDateTime::currentMSecsSinceEpoch());
        def.name = QStringLiteral("默认奖品");
        const qint64 base = QDateTime::currentMSecsSinceEpoch();
        auto mk = [base](const QString &name, double weight, int stock, int seq) {
            SrtPrize p;
            p.id = QStringLiteral("PZ%1-%2").arg(base).arg(seq);
            p.name = name;
            p.weight = weight;
            p.initialStock = stock;
            p.remainingStock = stock;
            return p;
        };
        def.prizes << mk(QStringLiteral("一等奖"), 1.0, 3, 1)
                   << mk(QStringLiteral("二等奖"), 3.0, 5, 2);
        m_store.upsertPrizeList(def);
        m_store.save();
    }
    refreshPrizeListCombo();
    if (!m_store.prizeLists().isEmpty()) {
        // 恢复上次使用的清单与数量（保留上一次的最后参数）
        const QString lastId =
            m_meta.value(QStringLiteral("prizeListId")).toString();
        const SrtPrizeList *target =
            lastId.isEmpty() ? nullptr : m_store.prizeListById(lastId);
        loadPrizeListIntoTable(target ? target->id
                                      : m_store.prizeLists().first().id);
    }
    if (m_prizeCountSpin) {
        const int lastCount = m_meta.value(QStringLiteral("prizeCount")).toInt();
        if (lastCount > 0)
            m_prizeCountSpin->setValue(lastCount);
    }
}

void SortitionMainWindow::refreshPrizeListCombo() {
    if (!m_prizeListCombo)
        return;
    const QString keep = m_currentPrizeListId.isEmpty()
                             ? m_prizeListCombo->currentData().toString()
                             : m_currentPrizeListId;
    m_prizeListCombo->blockSignals(true);
    m_prizeListCombo->clear();
    for (const SrtPrizeList &l : m_store.prizeLists())
        m_prizeListCombo->addItem(l.name, l.id);
    int idx = m_prizeListCombo->findData(keep);
    if (idx < 0 && m_prizeListCombo->count() > 0)
        idx = 0;
    if (idx >= 0)
        m_prizeListCombo->setCurrentIndex(idx);
    m_prizeListCombo->blockSignals(false);
    if (idx >= 0)
        m_currentPrizeListId = m_prizeListCombo->itemData(idx).toString();
}

void SortitionMainWindow::loadPrizeListIntoTable(const QString &id) {
    const SrtPrizeList *l = m_store.prizeListById(id);
    if (!l)
        return;
    m_currentPrizeListId = id;
    writePrizesToTable(l->prizes);
    if (m_prizeListCombo) {
        const int idx = m_prizeListCombo->findData(id);
        if (idx >= 0 && idx != m_prizeListCombo->currentIndex()) {
            m_prizeListCombo->blockSignals(true);
            m_prizeListCombo->setCurrentIndex(idx);
            m_prizeListCombo->blockSignals(false);
        }
    }
}

QList<SrtPrize> SortitionMainWindow::prizesFromTable() const {
    QList<SrtPrize> out;
    if (!m_prizeTable)
        return out;
    for (int row = 0; row < m_prizeTable->rowCount(); ++row) {
        QTableWidgetItem *nameItem = m_prizeTable->item(row, 0);
        if (!nameItem || nameItem->text().trimmed().isEmpty())
            continue;

        QTableWidgetItem *wItem = m_prizeTable->item(row, 1);
        QTableWidgetItem *sItem = m_prizeTable->item(row, 2);

        SrtPrize p;
        p.id = nameItem->data(Qt::UserRole).toString();
        if (p.id.isEmpty())
            p.id = QStringLiteral("PZ%1-%2")
                       .arg(QDateTime::currentMSecsSinceEpoch())
                       .arg(row);
        p.name = nameItem->text().trimmed();
        const double w = wItem ? wItem->text().toDouble() : 1.0;
        p.weight = w > 0.0 ? w : 1.0;
        const int stock = sItem ? sItem->text().toInt() : 1;
        p.initialStock = stock > 0 ? stock : 0;
        p.remainingStock = p.initialStock; // 模板库只描述初始库存
        out.append(p);
    }
    return out;
}

void SortitionMainWindow::writePrizesToTable(const QList<SrtPrize> &prizes) {
    if (!m_prizeTable)
        return;
    // 载入期间屏蔽信号：逐格 setItem 会触发 itemChanged，此时不应回写模板库
    m_prizeTable->blockSignals(true);
    m_prizeTable->setRowCount(0);
    for (const SrtPrize &p : prizes) {
        const int row = m_prizeTable->rowCount();
        m_prizeTable->insertRow(row);
        auto *nameItem = new QTableWidgetItem(p.name);
        nameItem->setData(Qt::UserRole, p.id);
        m_prizeTable->setItem(row, 0, nameItem);
        m_prizeTable->setItem(row, 1,
                              new QTableWidgetItem(QString::number(p.weight)));
        m_prizeTable->setItem(
            row, 2, new QTableWidgetItem(QString::number(p.initialStock)));
        auto *stockItem = new QTableWidgetItem;
        stockItem->setFlags(stockItem->flags() &
                            ~Qt::ItemIsEditable); // 本次剩余只读
        m_prizeTable->setItem(row, 3, stockItem);
    }
    m_prizeTable->blockSignals(false);

    // 载入一份模板库后，本次库存从初始库存开始
    resetPrizeRuntimeStock();
}

int SortitionMainWindow::runtimeStock(const QString &prizeId) const {
    return m_prizeRuntimeStock.value(prizeId, 0);
}

void SortitionMainWindow::resetPrizeRuntimeStock() {
    m_prizeRuntimeStock.clear();
    for (const SrtPrize &p : prizesFromTable())
        m_prizeRuntimeStock.insert(p.id, p.initialStock);
    refreshPrizeStockColumn();
}

void SortitionMainWindow::refreshPrizeStockColumn() {
    if (!m_prizeTable)
        return;
    for (int row = 0; row < m_prizeTable->rowCount(); ++row) {
        QTableWidgetItem *nameItem = m_prizeTable->item(row, 0);
        if (!nameItem)
            continue;
        if (QTableWidgetItem *item = m_prizeTable->item(row, 3)) {
            item->setText(QString::number(
                runtimeStock(nameItem->data(Qt::UserRole).toString())));
        }
    }
}

void SortitionMainWindow::onResetPrizeStock() {
    resetPrizeRuntimeStock();
    m_statusLabel->setText(QStringLiteral("本次库存已按模板库的初始库存重置"));
}

// 以当前“本次剩余”作为初始库存，新建一份模板库清单（不改动原有清单）
void SortitionMainWindow::onSetStockAsTemplate() {
    if (!m_prizeTable)
        return;
    QList<SrtPrize> prizes = prizesFromTable();
    if (prizes.isEmpty()) {
        m_statusLabel->setText(
            QStringLiteral("当前清单没有奖品，无法另存为模板库"));
        return;
    }

    const QString baseName =
        (m_prizeListCombo && !m_prizeListCombo->currentText().isEmpty())
                                 ? m_prizeListCombo->currentText()
                                 : QStringLiteral("奖品清单");
    bool ok = false;
    const QString name = QInputDialog::getText(
        this, QStringLiteral("另存为模板库"), QStringLiteral("新清单名称："),
        QLineEdit::Normal, QStringLiteral("%1-快照").arg(baseName), &ok);
    if (!ok || name.trimmed().isEmpty())
        return;
    const QString newName = name.trimmed();
    if (m_store.prizeListIndexByName(newName) >= 0) {
        m_statusLabel->setText(
            QStringLiteral("已存在同名奖品清单：%1").arg(newName));
        return;
    }

    // 初始库存取当前“本次剩余”，即把本次结果固化为模板
    for (SrtPrize &p : prizes) {
        p.initialStock = runtimeStock(p.id);
        p.remainingStock = p.initialStock;
    }

    SrtPrizeList l;
    l.id = QStringLiteral("PL%1").arg(QDateTime::currentMSecsSinceEpoch());
    l.name = newName;
    l.prizes = prizes;
    m_store.upsertPrizeList(l);
    m_store.save();

    refreshPrizeListCombo();
    loadPrizeListIntoTable(l.id); // 切到新清单（本次库存即新模板库的初始库存）
    m_meta.setValue(QStringLiteral("prizeListId"), l.id);
    m_statusLabel->setText(
        QStringLiteral("已按当前剩余库存新建模板库：%1").arg(newName));
}

void SortitionMainWindow::onPrizeTableItemChanged(QTableWidgetItem *item) {
    if (!item || !m_prizeTable)
        return;
    // 编辑“初始库存”时同步把本次库存重置为新值
    if (item->column() == 2) {
        QTableWidgetItem *nameItem = m_prizeTable->item(item->row(), 0);
        if (nameItem) {
            const QString id = nameItem->data(Qt::UserRole).toString();
            if (!id.isEmpty()) {
                const int stock = item->text().toInt();
                m_prizeRuntimeStock.insert(id, stock > 0 ? stock : 0);
                refreshPrizeStockColumn();
            }
        }
    }
    commitPrizeTable(); // 名称/权重/初始库存都属于模板库定义，编辑后立即持久化
}

void SortitionMainWindow::commitPrizeTable() {
    if (m_currentPrizeListId.isEmpty())
        return;
    const SrtPrizeList *cur = m_store.prizeListById(m_currentPrizeListId);
    SrtPrizeList l;
    l.id = m_currentPrizeListId;
    l.name = cur ? cur->name : QStringLiteral("奖品清单");
    l.prizes = prizesFromTable();
    m_store.upsertPrizeList(l);
    m_store.save();
}

void SortitionMainWindow::onSelectPrizeList(int) {
    if (!m_prizeListCombo)
        return;
    const QString id = m_prizeListCombo->currentData().toString();
    if (id.isEmpty() || id == m_currentPrizeListId)
        return;

    // 切换清单会丢弃当前“本次剩余”库存，先确认是否放弃
    if (prizeStockDirty() &&
        QMessageBox::question(
                                 this, QStringLiteral("切换清单"),
                                                   QStringLiteral(
                                                       "切换清单将放弃当前“本次剩余”库存"
                                                                  "（可先用“另存为模板库”新建一份清单保留），是否继续？"),
                                                   QMessageBox::Yes | QMessageBox::No,
                                                   QMessageBox::No) != QMessageBox::Yes) {
        const int back = m_prizeListCombo->findData(m_currentPrizeListId);
        m_prizeListCombo->blockSignals(true);
        m_prizeListCombo->setCurrentIndex(back);
        m_prizeListCombo->blockSignals(false);
        return;
    }

    if (!m_currentPrizeListId.isEmpty())
        commitPrizeTable(); // 先保存正在编辑的旧清单
    loadPrizeListIntoTable(id);
    m_meta.setValue(QStringLiteral("prizeListId"), id); // 记住上次使用的清单
}

// 当前“本次剩余”是否已偏离模板库的初始库存（即本次已抽过）
bool SortitionMainWindow::prizeStockDirty() const {
    for (const SrtPrize &p : prizesFromTable())
        if (runtimeStock(p.id) != p.initialStock)
            return true;
    return false;
}

void SortitionMainWindow::onNewPrizeList() {
    bool ok = false;
    const QString name = QInputDialog::getText(
        this, QStringLiteral("新建奖品清单"), QStringLiteral("清单名称："),
        QLineEdit::Normal, QString(), &ok);
    if (!ok || name.trimmed().isEmpty())
        return;
    if (m_store.prizeListIndexByName(name.trimmed()) >= 0) {
        m_statusLabel->setText(
            QStringLiteral("已存在同名奖品清单：%1").arg(name.trimmed()));
        return;
    }
    if (!m_currentPrizeListId.isEmpty())
        commitPrizeTable();

    SrtPrizeList l;
    l.id = QStringLiteral("PL%1").arg(QDateTime::currentMSecsSinceEpoch());
    l.name = name.trimmed();

    SrtPrize p;
    p.id = QStringLiteral("PZ%1").arg(QDateTime::currentMSecsSinceEpoch());
    p.name = QStringLiteral("新奖品");
    p.weight = 1.0;
    p.initialStock = 1;
    p.remainingStock = 1;
    l.prizes.append(p);

    m_store.upsertPrizeList(l);
    m_store.save();

    m_currentPrizeListId = l.id;
    refreshPrizeListCombo();
    loadPrizeListIntoTable(l.id);
    m_statusLabel->setText(QStringLiteral("已新建奖品清单“%1”").arg(l.name));
}

void SortitionMainWindow::onDeletePrizeList() {
    if (m_currentPrizeListId.isEmpty())
        return;
    const SrtPrizeList *cur = m_store.prizeListById(m_currentPrizeListId);
    const QString name = cur ? cur->name : QStringLiteral("该清单");
    if (QMessageBox::question(this, QStringLiteral("删除奖品清单"),
                              QStringLiteral("确定删除清单“%1”吗？").arg(name)) !=
        QMessageBox::Yes)
        return;

    m_store.removePrizeList(m_currentPrizeListId);
    m_store.save();
    m_currentPrizeListId.clear();
    refreshPrizeListCombo();
    if (!m_store.prizeLists().isEmpty())
        loadPrizeListIntoTable(m_store.prizeLists().first().id);
    else
        writePrizesToTable({});
    m_statusLabel->setText(QStringLiteral("已删除奖品清单“%1”").arg(name));
}

void SortitionMainWindow::onAddPrizeRow() {
    const int row = m_prizeTable->rowCount();
    m_prizeTable->insertRow(row);
    const QString id = QStringLiteral("PZ%1-%2")
                           .arg(QDateTime::currentMSecsSinceEpoch())
                           .arg(row);
    auto *nameItem = new QTableWidgetItem(QStringLiteral("新奖品"));
    nameItem->setData(Qt::UserRole, id);
    m_prizeTable->setItem(row, 0, nameItem);
    m_prizeTable->setItem(row, 1, new QTableWidgetItem(QStringLiteral("1")));
    m_prizeTable->setItem(row, 2, new QTableWidgetItem(QStringLiteral("1")));
    auto *stockItem = new QTableWidgetItem;
    stockItem->setFlags(stockItem->flags() & ~Qt::ItemIsEditable);
    m_prizeTable->setItem(row, 3, stockItem);
    m_prizeRuntimeStock.insert(id, 1); // 新奖品的本次库存从初始值开始
    refreshPrizeStockColumn();
    commitPrizeTable();
}

void SortitionMainWindow::onDeletePrizeRow() {
    if (!m_prizeTable)
        return;
    int row = m_prizeTable->currentRow();
    if (row < 0)
        row = m_prizeTable->rowCount() - 1;
    if (row < 0)
        return;
    if (QTableWidgetItem *nameItem = m_prizeTable->item(row, 0))
        m_prizeRuntimeStock.remove(nameItem->data(Qt::UserRole).toString());
    m_prizeTable->removeRow(row);
    refreshPrizeStockColumn();
    commitPrizeTable();
}

void SortitionMainWindow::onDrawPrizes() {
    // 1. 模板库定义（名称 / 权重 / 初始库存），抽取不会改动它
    const QList<SrtPrize> templatePrizes = prizesFromTable();

    if (templatePrizes.isEmpty()) {
        resultMessage(m_prizeResult, QStringLiteral("请先添加奖品"),
                      QStringLiteral("#D13438"));
        return;
    }

    // 记住本次使用的清单与数量，供下次启动恢复
    m_meta.setValue(QStringLiteral("prizeListId"), m_currentPrizeListId);
    m_meta.setValue(QStringLiteral("prizeCount"), m_prizeCountSpin->value());
    m_meta.save(metaFilePath());

    // 2. 在“本次库存”副本上加权抽取（库存只在副本上扣减）
    QList<SrtPrize> runtimePrizes = templatePrizes;
    for (SrtPrize &p : runtimePrizes)
        p.remainingStock = runtimeStock(p.id);

    SrtDrawOptions pOpt;
    pOpt.mode = SrtMode::Inventory;
    pOpt.count = m_prizeCountSpin->value();
    SrtDrawResult pr = m_engine.drawPrizes(runtimePrizes, pOpt);
    if (!pr.ok) {
        resultMessage(m_prizeResult, QStringLiteral("错误：%1").arg(pr.error),
                      QStringLiteral("#D13438"));
        return;
    }

    // 3. 只写回“本次剩余”，模板库与磁盘上的清单定义保持不变
    for (const SrtPrize &p : std::as_const(runtimePrizes))
        m_prizeRuntimeStock.insert(p.id, p.remainingStock);
    refreshPrizeStockColumn();

    // 4. 中奖者（得主）：从所选名单抽取（随机，可重复），件数 = 中奖奖品件数
    SrtRoster roster;
    const QString prizeRosterId =
        m_prizeRosterCombo ? m_prizeRosterCombo->currentData().toString()
                                                     : QString();
    if (!prizeRosterId.isEmpty()) {
        if (const SrtRoster *r = m_store.rosterById(prizeRosterId))
            roster = *r;
    }
    SrtDrawResult wr;
    if (!roster.entrants.isEmpty()) {
        SrtDrawOptions wOpt;
        wOpt.mode = SrtMode::Random;
        wOpt.count = pr.items.size();
        wr = m_engine.draw(roster, wOpt);
    }

    // 5. 配对展示 得主 ← 奖品，并记录到历史
    const QString when =
        QDateTime::currentDateTime().toString(QStringLiteral("MM-dd hh:mm:ss"));
    const QString rosterId =
        roster.id.isEmpty() ? QStringLiteral("temp") : roster.id;
    const QString sessionId =
        m_sessionTabs ? m_sessionTabs->activeSessionId() : QString();
    // 整批共用一个批次 id（在循环内取时间戳会把同一批拆成多条）
    const QString batchId =
        QStringLiteral("H%1").arg(QDateTime::currentMSecsSinceEpoch());

    QStringList lines;
    QStringList winnerIds;
    QStringList winnerNames;
    for (int i = 0; i < pr.items.size(); ++i) {
        QString winner = QStringLiteral("（无名单）");
        QString wId;
        if (wr.ok && i < wr.items.size()) {
            winner = wr.items.at(i).entrantName;
            wId = wr.items.at(i).entrantId;
        }
        lines.append(
            QStringLiteral("%1　←　%2").arg(winner, pr.items.at(i).entrantName));
        winnerIds.append(wId);
        winnerNames.append(winner);
    }
    // 一次抽取只记一条历史（得主合并存储）
    if (!pr.items.isEmpty()) {
        SrtHistoryEntry e;
        e.id = batchId;
        e.sessionId = sessionId;
        e.rosterId = rosterId;
        e.entrantIds = winnerIds;
        e.entrantNames = winnerNames;
        e.mode = QStringLiteral("prize");
        e.when = when;
        m_store.addHistory(e);
        m_store.save();
        refreshHistoryList();
    }

    const QString rosterName =
        roster.name.isEmpty() ? QStringLiteral("（未选择名单）") : roster.name;
    resultLines(m_prizeResult,
                QStringLiteral("中奖结果（名单：%1，共 %2 件）")
                    .arg(rosterName)
                    .arg(lines.size()),
                lines);
}

void SortitionMainWindow::updatePortionControls() {
    if (!m_portionModeCombo)
        return;
    const bool random = m_portionModeCombo->currentIndex() == 1;
    const QString rosterId = m_portionRosterCombo
                                 ? m_portionRosterCombo->currentData().toString()
                                 : QString();
    const bool hasRoster = !rosterId.isEmpty();

    if (m_minPartSpin)
        m_minPartSpin->setEnabled(random);
    if (m_maxPartSpin)
        m_maxPartSpin->setEnabled(random);
    // 绑定名单后份数由名单人数决定
    if (m_portionCountSpin)
        m_portionCountSpin->setEnabled(!hasRoster);

    if (m_portionHint) {
        if (hasRoster) {
            int n = 0;
            if (const SrtRoster *r = m_store.rosterById(rosterId))
                n = r->entrants.size();
            m_portionHint->setText(
                QStringLiteral("已绑定名单：份数固定为 %1（名单人数），每份对应一人")
                    .arg(n));
        } else {
            m_portionHint->setText(
                QStringLiteral("未绑定名单：份数由参数决定，结果不带姓名"));
        }
    }
}

void SortitionMainWindow::onRunPortionDemo() {
    const bool random =
        m_portionModeCombo && m_portionModeCombo->currentIndex() == 1;

    // 绑定名单（可选）：有名单时份数 = 名单人数，并逐份对应到人
    SrtRoster bound;
    bool hasRoster = false;
    const QString rosterId = m_portionRosterCombo
                                 ? m_portionRosterCombo->currentData().toString()
                                 : QString();
    if (!rosterId.isEmpty()) {
        if (const SrtRoster *r = m_store.rosterById(rosterId)) {
            bound = *r;
            hasRoster = !r->entrants.isEmpty();
        }
    }

    const double total = m_totalSpin->value();
    const double unit = m_unitSpin->value();
    const int count =
        hasRoster ? bound.entrants.size() : m_portionCountSpin->value();

    const SrtPortionResult res =
        random ? m_engine.splitPortionRandom(total, count, m_minPartSpin->value(),
                                                                      m_maxPartSpin->value(), unit)
                                        : m_engine.splitPortion(total, count, unit);
    if (!res.ok) {
        resultMessage(m_resultList, QStringLiteral("错误：%1").arg(res.error),
                      QStringLiteral("#D13438"));
        return;
    }

    QStringList lines;
    double sum = 0.0;
    for (int i = 0; i < res.parts.size(); ++i) {
        const double part = res.parts.at(i);
        sum += part;
        const QString amount = QString::number(part, 'f', 3);
        if (hasRoster && i < bound.entrants.size())
            lines.append(
                QStringLiteral("%1：%2").arg(bound.entrants.at(i).name, amount));
        else
            lines.append(QStringLiteral("第 %1 份 = %2").arg(i + 1).arg(amount));
    }
    lines.append(QStringLiteral("合计 = %1").arg(QString::number(sum, 'f', 3)));

    const QString modeText =
        random ? QStringLiteral("随机") : QStringLiteral("平均");
    QString title = QStringLiteral("分份结果（%1，共 %2 份）")
                        .arg(modeText)
                        .arg(res.parts.size());
    if (hasRoster)
        title += QStringLiteral("　·　名单：%1").arg(bound.name);
    resultLines(m_resultList, title, lines);
}

// ============================================================
// WECore WConfig / WMetaDocument 读写
//   可见设置（模式/人数/分份/启动选项）→ WConfig（data/config.json 子配置）
//   非可见状态（窗口几何 / 上次会话）→
//   WMetaDocument（data/sortition_meta.json）
// ============================================================
// 本插件数据文件统一位于框架分配的插件数据目录；目录不可用时回退到
// AppDataLocation
QString SortitionMainWindow::dataFilePath(const QString &fileName) const {
    QString dir = m_dataDir;
    if (dir.isEmpty())
        dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + fileName;
}

QString SortitionMainWindow::metaFilePath() const {
    return dataFilePath(QStringLiteral("sortition_meta.json"));
}

void SortitionMainWindow::applyPreferences() {
    if (!m_sortitionConfig)
        return;

    // 抽取模式 / 人数 / 每组人数 降级为“新建会话默认值”
    const QString mode =
        m_sortitionConfig->getValue(QStringLiteral("mode")).toString();
    const int drawCount =
        m_sortitionConfig->getValue(QStringLiteral("drawCount")).toInt();
    if (m_sessionTabs)
        m_sessionTabs->setCreateDefaults(mode, drawCount);
    if (m_prizeCountSpin)
        m_prizeCountSpin->setValue(
            m_sortitionConfig->getValue(QStringLiteral("prizeCount")).toInt());
    if (m_totalSpin)
        m_totalSpin->setValue(
            m_sortitionConfig->getValue(QStringLiteral("portionTotal")).toDouble());
    if (m_portionCountSpin)
        m_portionCountSpin->setValue(
            m_sortitionConfig->getValue(QStringLiteral("portionCount")).toInt());
    if (m_unitSpin)
        m_unitSpin->setValue(
            m_sortitionConfig->getValue(QStringLiteral("portionUnit")).toDouble());
}

void SortitionMainWindow::savePreferences() {
    if (!m_sortitionConfig)
        return;
    // 以当前激活会话的模式/人数作为“新建会话默认值”
    if (m_sessionTabs) {
        if (SessionTabPage *page = m_sessionTabs->activePage()) {
            m_sortitionConfig->setValue(QStringLiteral("mode"), page->session().mode);
            m_sortitionConfig->setValue(QStringLiteral("drawCount"),
                                        page->drawCount());
        }
    }
    if (m_prizeCountSpin)
        m_sortitionConfig->setValue(QStringLiteral("prizeCount"),
                                    m_prizeCountSpin->value());
    if (m_totalSpin)
        m_sortitionConfig->setValue(QStringLiteral("portionTotal"),
                                    m_totalSpin->value());
    if (m_portionCountSpin)
        m_sortitionConfig->setValue(QStringLiteral("portionCount"),
                                    m_portionCountSpin->value());
    if (m_unitSpin)
        m_sortitionConfig->setValue(QStringLiteral("portionUnit"),
                                    m_unitSpin->value());
}

void SortitionMainWindow::persistWindowGeometry() {
    m_meta.setValue(QStringLiteral("geometry"), saveGeometry().toBase64());
    m_meta.setValue(QStringLiteral("windowState"), saveState().toBase64());
}

void SortitionMainWindow::restoreWindowGeometry() {
    const bool persist =
        m_sortitionConfig &&
                         m_sortitionConfig->getValue(QStringLiteral("saveGeometry")).toBool();
    const QByteArray geom =
        persist ? m_meta.value(QStringLiteral("geometry")).toByteArray()
                                    : QByteArray();
    if (!geom.isEmpty())
        QMainWindow::restoreGeometry(geom);
    if (persist) {
        const QByteArray state =
            m_meta.value(QStringLiteral("windowState")).toByteArray();
        if (!state.isEmpty())
            QMainWindow::restoreState(state);
    }
}

bool SortitionMainWindow::selectSessionById(const QString &id) {
    if (!m_sessionTabs || !m_store.sessionById(id))
        return false;
    // 会话选择由会话标签承担：打开（或激活）对应标签即可
    m_sessionTabs->openSession(id, true);
    return true;
}

void SortitionMainWindow::closeEvent(QCloseEvent *event) {
    if (m_floatingBall) {
        saveFloatingBallPos(m_floatingBall->pos());
        m_floatingBall->close();
    }
    if (m_miniWindow)
        m_miniWindow->close();
    savePreferences();
    if (m_sortitionConfig &&
        m_sortitionConfig->getValue(QStringLiteral("saveGeometry")).toBool())
        persistWindowGeometry();
    if (m_sortitionConfig &&
        m_sortitionConfig->getValue(QStringLiteral("restoreSession")).toBool()) {
        // 记录当前使用的会话 + 本次打开的全部会话，下次启动一并恢复
        m_meta.setValue(QStringLiteral("sessionId"),
                        m_sessionTabs ? m_sessionTabs->activeSessionId()
                                      : QString());
        QVariantList opened;
        if (m_sessionTabs) {
            for (const QString &sid : m_sessionTabs->openedSessionIds())
                opened << sid;
        }
        m_meta.setValue(QStringLiteral("openSessionIds"), opened);
    }
    m_meta.save(metaFilePath());
    if (m_sortitionConfig)
        m_sortitionConfig->save();
    if (m_config)
        m_config->save();
    QMainWindow::closeEvent(event);
}