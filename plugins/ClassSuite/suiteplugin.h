/**
 * @file suiteplugin.h
 *
 * @author ClassToolsLab
 *
 * Copyright 2025-2026 ClassToolsLab
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#ifndef SUITEPLUGIN_H
#define SUITEPLUGIN_H

#include "WECore/plugin/wplugininterface.h"

#include <QObject>
#include <QtPlugin>

class SuiteMainWindow;
class QSystemTrayIcon;

namespace we {
class WEBase;
} // namespace we

// 「班级软件集合」外壳插件（平替各子应用自己的主窗口）。
// 作为 MainWidget 插件被框架选举后，创建 SuiteMainWindow 并把子应用
// （Sortition / ClassPoints）注册的界面聚合为标签页。
class SuitePlugin : public QObject, public WPluginInterface {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID WPluginInterface_iid FILE "metadata.json")
    Q_INTERFACES(WPluginInterface)

public:
    SuitePlugin();
    ~SuitePlugin() override;

    bool init(we::WMessage &msg) override;
    void recMsg(we::WMessage &msg) override;
    bool deinit(we::WMessage &msg) override;

private:
    void installTray(we::WEBase *weBase);

    SuiteMainWindow *m_window = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
    bool m_inited = false;
};

#endif // SUITEPLUGIN_H
