/**
 * @file suiteplugin.cpp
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
#include "suiteplugin.h"

#include "suitemainwindow.h"

#include "WECore/def/wedef.h"
#include "WECore/metadata/WEvent.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wpluginmessage.h"
#include "WECore/service/wserviceregistry.h"
#include "WECore/service/wuipageservice.h"
#include "WECore/system/wurlscheme.h"
#include "WECore/system/wautostart.h"
#include "WECore/utils/wpath.h"
#include "WECore/we/webase.h"
#include "WECore/we/weclass.h"
#include "WECore/widget/wwidgetmanager.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QMenu>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QUrl>
#include <QUuid>

using namespace we;
using namespace we::Consts;

SuitePlugin::SuitePlugin() = default;

SuitePlugin::~SuitePlugin() = default;

bool SuitePlugin::init(WMessage &msg) {
    if (m_inited)
        return false;
    m_inited = true;

    auto *weBase = qvariant_cast<WEBase *>(msg.map.value(Data::WEBase));
    const bool isMainWidget = msg.map.value(Data::IsMainWidget).toBool();

    // 未被选举为主控件时不创建任何界面，避免与当选主控件重复出现。
    if (!isMainWidget)
        return true;

    WWidgetManager *widgetManager =
        weBase ? weBase->getWEClass()->widgetManager() : nullptr;
    WServiceRegistry *serviceRegistry =
        weBase ? weBase->getWEClass()->serviceRegistry() : nullptr;
    we::config::WConfig *config =
        weBase ? weBase->getWEClass()->configManager() : nullptr;

    if (!serviceRegistry)
        qWarning() << "Suite: no service registry, contributed pages skipped";

    // 本插件数据目录：外链 README 等缓存写入此处（WECore 统一存储根下）。
    auto *self = qvariant_cast<WPlugin *>(msg.map.value(Data::Plugin));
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

    m_window = new SuiteMainWindow(serviceRegistry, config, dataDir,
                                   weBase ? weBase->getWEClass()->pluginManager()
                                          : nullptr);
    const QStringList launchParams =
        msg.map.value(Data::Params).toStringList();
    m_window->setAutostartLaunch(
        launchParams.contains(WAutostart::commandLineArgument()));
    m_window->resize(1180, 760);
    m_window->hide();

    installTray(weBase);

    if (serviceRegistry) {
        // 服务发现：子应用注册/注销页面服务时自动重建磁贴，外壳无需认识具体插件。
        QObject::connect(serviceRegistry, &WServiceRegistry::serviceRegistered,
                         m_window, [this](const QString &) {
                             if (m_window)
                                 m_window->rebuildPages();
                         });
        QObject::connect(
            serviceRegistry, &WServiceRegistry::serviceUnregistered, m_window,
            [this](const QString &) {
                if (m_window)
                    m_window->rebuildPages();
            });
    }

    if (widgetManager) {
        // URL 入口：协议转发 / 本地 HTTP / 快捷方式都会走到这里。
        widgetManager->subscribe(
            QString::fromLatin1(Topics::Url), m_window,
            SubscribeFunc([this](const WEvent &event) {
                const QString pluginId =
                    event.msg.map.value(QString::fromLatin1(Data::Plugin))
                        .toString();
                // 只处理应用自身的协议；插件专属协议归对应插件。
                if (!pluginId.isEmpty() || !m_window)
                    return;
                const QUrl url = qvariant_cast<QUrl>(
                    event.msg.map.value(QString::fromLatin1(Data::Url)));
                if (m_window && m_window->handlesUrl(url))
                    m_window->showFromUrl(url);
            }));

        // 本地请求：显示窗口并回传响应内容。
        widgetManager->subscribe(
            QString::fromLatin1(Topics::UrlRequest), m_window,
            SubscribeFunc([this, widgetManager](const WEvent &event) {
                const QString pluginId =
                    event.msg.map.value(QString::fromLatin1(Data::Plugin))
                        .toString();
                if (!pluginId.isEmpty())
                    return;
                const QUrl url = qvariant_cast<QUrl>(
                    event.msg.map.value(QString::fromLatin1(Data::Url)));
                if (!m_window || !m_window->handlesUrl(url))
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

        // 主控件总是最先初始化（WPluginLoader::loadMainAndRest），其余插件在
        // 它之后才加载并订阅页面收集主题。因此把广播延后到事件循环首轮，此时
        // 全部插件的订阅都已就绪；收到后各插件注册页面服务，外壳再按服务发现
        // 的结果重建磁贴。
        QTimer::singleShot(0, m_window, [widgetManager]() {
            widgetManager->publish(
                WEvent(QString::fromLatin1(uipages::kTopicCollect)));
        });
    }

    return true;
}

void SuitePlugin::installTray(WEBase *weBase) {
    Q_UNUSED(weBase);
    if (m_tray)
        return;
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        // 没有托盘时不能把关闭解释成隐藏，否则窗口再也打不开。
        // 此时保持 Qt 默认行为：主窗口是唯一入口，关掉它就退出。
        if (m_window)
            m_window->setCloseToTray(false);
        return;
    }
    if (m_window)
        m_window->setCloseToTray(true);

    // 托盘使用应用图标；资源缺失时退回侧栏图标，避免出现空白托盘项。
    QIcon trayIcon(QStringLiteral(":/icons/icons/we.png"));
    if (trayIcon.isNull())
        trayIcon = QIcon(QStringLiteral(":/suite/icons/home.svg"));
    m_tray = new QSystemTrayIcon(trayIcon, this);
    m_tray->setToolTip(QStringLiteral("班集"));

    auto *menu = new QMenu(m_window);
    auto *showAction = menu->addAction(QStringLiteral("显示主窗口"));
    auto *quitAction = menu->addAction(QStringLiteral("退出"));
    connect(showAction, &QAction::triggered, this, [this]() {
        if (m_window)
            m_window->showFromUrl(QUrl());
    });
    connect(quitAction, &QAction::triggered, this, []() { qApp->quit(); });
    m_tray->setContextMenu(menu);

    connect(m_tray, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger ||
                    reason == QSystemTrayIcon::DoubleClick) {
                    if (m_window)
                        m_window->showFromUrl(QUrl());
                }
            });
    m_tray->show();

    // qApp->quit() 时插件不一定走 deinit，托盘图标会作为「僵尸图标」留在通知
    // 区域，直到鼠标划过才被系统回收。退出前主动隐藏并销毁，让 shell 立即移除。
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
        if (m_tray) {
            m_tray->hide();
            delete m_tray;
            m_tray = nullptr;
        }
    });
}

void SuitePlugin::recMsg(WMessage &msg) { Q_UNUSED(msg); }

bool SuitePlugin::deinit(WMessage &msg) {
    Q_UNUSED(msg);
    if (m_tray) {
        m_tray->hide();
        delete m_tray;
        m_tray = nullptr;
    }
    if (m_window) {
        delete m_window;
        m_window = nullptr;
    }
    return true;
}
