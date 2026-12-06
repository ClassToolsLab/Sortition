/**
 * @file sortitionmain.h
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
#ifndef SORTITIONMAIN_H
#define SORTITIONMAIN_H

#include "WECore/plugin/wplugininterface.h"

#include <QObject>
#include <QtPlugin>

namespace srt {
class ISortitionKernel;
}
class SortitionMainWindow;
class QWidget;

// Sortition 主插件（平替 LightMain）。
// 作为 MainWidget 插件，由宿主（WidgetExplorer 壳）发现、加载并初始化；
// 负责创建 Sortition 内核桥，创建并显示主窗口，并初始化其余功能插件。
class SortitionMain : public QObject, public WPluginInterface {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID WPluginInterface_iid FILE "metadata.json")
    Q_INTERFACES(WPluginInterface)

public:
    SortitionMain();
    ~SortitionMain() override;

    bool init(we::WMessage &msg) override;
    void recMsg(we::WMessage &msg) override;
    bool deinit(we::WMessage &msg) override;

private:
    srt::ISortitionKernel *m_kernel = nullptr;
    SortitionMainWindow *m_window = nullptr;
    QWidget *m_page = nullptr; // 注册给外壳的页面服务提供者（内容区）
    bool m_inited = false;
};

#endif // SORTITIONMAIN_H