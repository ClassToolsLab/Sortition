/**
 * @file portionplugin.h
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
#ifndef PORTIONPLUGIN_H
#define PORTIONPLUGIN_H

#include "WECore/plugin/wplugininterface.h"

#include <QObject>
#include <QtPlugin>

namespace srt {
class SrtAlgorithm;
}

// 功能插件示例：由主插件（SortitionMain）加载并初始化，
// 通过 init 消息获得 Sortition 内核指针，再向内核注册分份算法。
class PortionPlugin : public QObject, public WPluginInterface {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID WPluginInterface_iid FILE "metadata.json")
    Q_INTERFACES(WPluginInterface)

public:
    PortionPlugin();
    ~PortionPlugin() override;

    bool init(we::WMessage &msg) override;
    void recMsg(we::WMessage &msg) override;
    bool deinit(we::WMessage &msg) override;

private:
    srt::SrtAlgorithm *m_algorithm = nullptr;
    bool m_inited = false; // init 幂等守卫
};

#endif // PORTIONPLUGIN_H