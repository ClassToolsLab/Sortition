/**
 * @file sortitionmain.cpp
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
#include "sortitionmain.h"
#include "sortitionmainwindow.h"

#include "SortitionCore/SrtConsts.h"
#include "SortitionCore/ISortitionKernel.h"

#include "WECore/def/wedef.h"
#include "WECore/metadata/WEvent.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wplugindata.h"
#include "WECore/plugin/wpluginloader.h"
#include "WECore/plugin/wpluginmanager.h"
#include "WECore/service/wserviceregistry.h"
#include "WECore/service/wuipageservice.h"
#include "WECore/utils/wpath.h"
#include "WECore/we/webase.h"
#include "WECore/we/weclass.h"
#include "WECore/we/we.h"
#include "WECore/widget/wwidgetmanager.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QUrl>
#include <QVariantMap>
#include <QUuid>

using namespace we;
using namespace we::Consts;
using namespace srt;

namespace {
// 「班级软件集合」外壳中的标签页注册 ID（全局控件目录内唯一）
constexpr auto kSuitePageId = "0f9f2c11-6d3a-4b57-9a10-5c7e2b8d4401";

// 回环 / IP 字面量（localhost、127.0.0.1、::1）：不作为路由名。
bool isLoopbackHost(const QString &host) {
    if (host.compare(QStringLiteral("localhost"), Qt::CaseInsensitive) == 0)
        return true;
    if (host.isEmpty())
        return false;
    for (const QChar c : host) {
        if (!c.isDigit() && c != QLatin1Char('.') && c != QLatin1Char(':'))
            return false;
    }
    return true;
}

// 路由：应用自身协议（we-xxxxx://sortition）取 host；本地 HTTP 回退地址
// （http://127.0.0.1:<port>/sortition）取路径第一段。
QString routeOf(const QUrl &url) {
    const QString host = url.host().trimmed();
    if (!host.isEmpty() && !isLoopbackHost(host))
        return host;
    return url.path().section(QLatin1Char('/'), 1, 1);
}

bool isSortitionUrl(const QUrl &url) {
    return routeOf(url).compare(QStringLiteral("sortition"),
                                Qt::CaseInsensitive) == 0;
}
} // namespace

SortitionMain::SortitionMain() = default;

SortitionMain::~SortitionMain() = default;

bool SortitionMain::init(WMessage &msg) {
    if (m_inited)
        return false;
    m_inited = true;

    auto weBase = qvariant_cast<WEBase *>(msg.map[Data::WEBase]);
    auto self = qvariant_cast<WPlugin *>(msg.map[Data::Plugin]);

    // 插件身份（Uuid/Name/Version/Author/Desc）由 metadata.json 声明，
    // 框架在加载时自动合并，这里不再重复设置。

    // 只有被框架选举为主控件时才显示自己的主窗口，否则多个主界面会同时出现
    const bool isMainWidget = msg.map.value(Data::IsMainWidget).toBool();

    // 本插件数据目录：WECore 统一存储根 <模块目录>/data/<local-uuid>/ 下的 data 子目录。
    QString dataDir;
    if (self)
        dataDir = self->dataDir().absolutePath();
    if (dataDir.isEmpty()) {
        const QString root = we::WPath(weBase).ensureDataFolder(
            self ? self->localUuid() : QUuid());
        if (!root.isEmpty())
            dataDir = QDir(root).filePath(we::Consts::Package::DirData);
    }
    QDir().mkpath(dataDir);

    // 创建并持有 Sortition 内核桥（扩展点容器）
    m_kernel = new ISortitionKernel();

    // 把内核注入所有功能插件的 init 消息。加载其余插件的工作已归框架
    // (WPluginLoader)，本插件只注册一次装饰器。
    if (auto *loader = weBase->getWEClass()->pluginLoader()) {
        loader->setGlobalInitDecorator([this](WMessage &d) {
            d.map.insert(QString::fromLatin1(srt::Consts::Kernel),
                         QVariant::fromValue(m_kernel));
        });
    }

    // 恢复本插件上下文，使 PPlugin / PData 指向 Sortition 自身
    PluginData::setData(weBase);
    PluginData::setPlugin(self);

    // 创建主窗口。把“是否主控件”告知窗口，使其不会在延迟启动逻辑里自行显示；
    // 非主控件时窗口构造后保持隐藏（但插件仍完成初始化，供依赖它的插件使用）。
    // 只有被框架选举为 Active main widget 时，设置页才与 WECore 基础设置合并。
    // 只有被框架选举为 Active main widget，或以 Init = "start" 独立运行时，
    // 设置页才与 WECore 基础设置合并。
    m_window = new SortitionMainWindow(
        m_kernel, dataDir,
        self && (self->isActiveMainWidget() ||
                 self->initArg() == QStringLiteral("start")));
    m_window->setMainWidget(isMainWidget);
    m_window->setWindowTitle(QStringLiteral("Sortition"));
    m_window->resize(1180, 760);
    m_window->refreshStatus();
    if (isMainWidget) {
        m_window->show();
    } else if (auto *widgetManager = weBase->getWEClass()->widgetManager()) {
        // 未被选举为主控件：订阅页面收集请求，收到后把界面内容区发布为一个
        // 页面服务，供外壳通过服务发现内嵌为标签页。takeCentralWidget() 第二次
        // 返回空，天然避免重复注册。
        const QString serviceName =
            QString::fromLatin1(uipages::kServiceNamePrefix) +
            (self ? self->localUuid().toString()
                  : QString::fromLatin1(kSuitePageId));
        const QString topic =
            QString::fromLatin1(uipages::kTopicPrefix) + serviceName;

        // 插件只负责提供 README 来源：GitHub 仓库地址，由外壳拉取并缓存。
        const QString readmePath =
            QStringLiteral("https://github.com/ClassToolsLab/Sortition");

        widgetManager->subscribe(
            QString::fromLatin1(uipages::kTopicCollect), this,
            SubscribeFunc([this, serviceName, topic, weBase,
                           readmePath](const WEvent &) {
                if (m_page)
                    return;
                m_page = m_window->takeCentralWidget();
                if (!m_page)
                    return;
                QVariantMap metadata;
                metadata.insert(QString::fromLatin1(uipages::kMetaTitle),
                                QStringLiteral("抽签"));
                QIcon appIcon;
                appIcon.addFile(QStringLiteral(":/sortition/icons/app_24.png"),
                                QSize(24, 24));
                appIcon.addFile(QStringLiteral(":/sortition/icons/app_48.png"),
                                QSize(48, 48));
                appIcon.addFile(QStringLiteral(":/sortition/icons/app_96.png"),
                                QSize(96, 96));
                appIcon.addFile(QStringLiteral(":/sortition/icons/app_512.png"),
                                QSize(512, 512));
                appIcon.addFile(QStringLiteral(":/sortition/icons/app.png"),
                                QSize(1024, 1024));
                metadata.insert(QString::fromLatin1(uipages::kMetaIcon), appIcon);
                metadata.insert(QString::fromLatin1(uipages::kMetaDesc),
                                QStringLiteral("随机抽取人员与奖品"));
                metadata.insert(QString::fromLatin1(uipages::kMetaReadme),
                                readmePath);
                if (auto *registry =
                        weBase ? weBase->getWEClass()->serviceRegistry()
                               : nullptr)
                    registry->registerService(
                        serviceName, topic, m_page, QStringLiteral("1.0"),
                        QString::fromLatin1(uipages::kIfaceId), metadata);
            }));
    }

    // URL 快捷方式入口：无论是否主控件都订阅。仅处理应用自身协议（Plugin 为空）
    // 且路由为 sortition 的 URL，其余交给外壳或对应插件。
    if (auto *widgetManager =
            weBase ? weBase->getWEClass()->widgetManager() : nullptr) {
        widgetManager->subscribe(
            QString::fromLatin1(Topics::Url), this,
            SubscribeFunc([this](const WEvent &event) {
                if (!event.msg.map.value(QString::fromLatin1(Data::Plugin))
                         .toString()
                         .isEmpty())
                    return;
                const QUrl url = qvariant_cast<QUrl>(
                    event.msg.map.value(QString::fromLatin1(Data::Url)));
                if (m_window && isSortitionUrl(url))
                    m_window->showFromUrl(url);
            }));

        widgetManager->subscribe(
            QString::fromLatin1(Topics::UrlRequest), this,
            SubscribeFunc([this, widgetManager](const WEvent &event) {
                if (!event.msg.map.value(QString::fromLatin1(Data::Plugin))
                         .toString()
                         .isEmpty())
                    return;
                const QUrl url = qvariant_cast<QUrl>(
                    event.msg.map.value(QString::fromLatin1(Data::Url)));
                if (!isSortitionUrl(url))
                    return;

                const QString requestId =
                    event.msg.map.value(QString::fromLatin1(Data::RequestId))
                        .toString();
                if (m_window)
                    m_window->showFromUrl(url);

                WEvent reply(QString::fromLatin1(Topics::UrlResponse));
                reply.msg.map.insert(QString::fromLatin1(Data::RequestId),
                                     requestId);
                reply.msg.map.insert(
                    QString::fromLatin1(Data::Response),
                    QStringLiteral("{\"ok\":true,\"action\":\"show\"}"));
                widgetManager->publish(reply);
            }));
    }

    return true;
}

void SortitionMain::recMsg(WMessage &msg) {
    Q_UNUSED(msg);
}

bool SortitionMain::deinit(WMessage &msg) {
    Q_UNUSED(msg);
    // 页面服务随 provider 销毁自动注销；这里只负责释放自己创建的对象。
    if (m_page) {
        delete m_page;
        m_page = nullptr;
    }
    if (m_window) {
        delete m_window;
        m_window = nullptr;
    }
    if (m_kernel) {
        delete m_kernel;
        m_kernel = nullptr;
    }
    return true;
}