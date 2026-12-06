/**
 * @file portionplugin.cpp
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
#include "portionplugin.h"

#include "SortitionCore/SrtAlgorithm.h"
#include "SortitionCore/SrtConsts.h"
#include "SortitionCore/ISortitionKernel.h"
#include "SortitionCore/SrtRegistry.h"

#include "WECore/def/wedef.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wpluginmessage.h"

#include <QVariant>

using namespace srt;

namespace {

// 具体分份算法：包装核心 splitPortion 逻辑，作为插件注册进内核。
class PortionAlgorithm final : public SrtAlgorithm {
public:
    QString name() const override { return QStringLiteral("defaultPortion"); }
    QString description() const override {
        return QStringLiteral("把总数按最小单位整数倍均分为指定份数");
    }
};

} // namespace

PortionPlugin::PortionPlugin() = default;

PortionPlugin::~PortionPlugin() = default;

bool PortionPlugin::init(we::WMessage &msg) {
    if (m_inited)
        return false;

    // 插件身份（Uuid/Name/Version/Author/Desc）由 metadata.json 声明，框架加载时
    // 自动合并，这里不再重复覆盖。

    auto kernel = qvariant_cast<ISortitionKernel *>(
        msg.map[QString::fromLatin1(Consts::Kernel)]);
    if (!kernel)
        return false; // 未获得内核，无法注册扩展；不标记已初始化以便框架后续重试

    m_inited = true;
    m_algorithm = new PortionAlgorithm();
    kernel->portionStrategies()->registerObject(
        QString::fromLatin1(Consts::DefaultPortionAlgorithm),
        QVariant::fromValue(static_cast<SrtAlgorithm *>(m_algorithm)));

    return true;
}

void PortionPlugin::recMsg(we::WMessage &msg) {
    Q_UNUSED(msg);
}

bool PortionPlugin::deinit(we::WMessage &msg) {
    Q_UNUSED(msg);
    delete m_algorithm;
    m_algorithm = nullptr;
    return true;
}