/**
 * @file main.cpp
 * @brief Program entry point: application initialization and main flow control.
 * @author howdy213
 * @date 2026-08-20
 * @version 2.0.0
 *
 * Copyright 2025-2026 howdy213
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
#include "lightwidget.h"
#include "lightwidgetwindow.h"
#include "CustomSettings.h"

#include "WECore/metadata/WEvent.h"
#include "WECore/plugin/wpluginconfigwidget.h"
#include "WECore/system/winstanceguard.h"
#include "WECore/system/wlocalserver.h"
#include "WECore/system/wurlscheme.h"
#include "WECore/utils/wpath.h"
#include "WECore/config/WConfig.h"
#include "WECore/config/WConfigDocument.h"
#include "WECore/config/WConfigItemInfo.h"
#include "WECore/config/WConfigTemplate.h"
#include "WECore/config/WCoreSettings.h"
#include "WECore/system/wautostart.h"
#include "WECore/style/wstyle.h"
#include "WECore/system/wsingleinstance.h"
#include "WECore/we/we.h"
#include "WECore/widget/wwidgetmanager.h"

#include <QApplication>
#include <QDebug>
#include <QDialog>
#include <QDir>
#include <memory>
#include <QFontDatabase>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QStringList>
#include <QStyleFactory>
#include <QSystemTrayIcon>
#include <QTranslator>
#include <QUrl>
#include <QVBoxLayout>
#include <QVariantMap>
#include <QVariant>
#include <QFileInfo>
#include <QProcess>
#include <WECore/utils/wshellexecute.h>

#ifdef Q_OS_WIN
#include <shobjidl.h>
#endif

using namespace we::Consts;
using namespace we;

// Forward declarations
QStringList processParams(int argc, char *argv[], bool &pluginManagerMode);
we::config::WConfig *initConfigManager(WEBase *base);
bool handleQtEnvironment(we::config::WConfig *config);
bool installTranslation(we::config::WConfig *config);
void installApplicationFont();
bool applyStyle(we::config::WConfig *config);
void openPluginManagerWindow(LightWidget *base);
bool initMainPlugin(LightWidget *base, QStringList params,
                    we::config::WConfig *config);
bool startCommunication(LightWidget *base, const QStringList &params);
void deliverArguments(LightWidget *base, const QStringList &arguments,
                      bool urlsOnly);

// Restart support: the new process is launched with --restart-wait <pid> and
// waits for the old process to exit so the QLockFile and QLocalServer
// single-instance names are released; otherwise it is treated as a duplicate.
static qint64 g_restartWaitPid = 0;
static we::WSingleInstance *g_singleInstance = nullptr;
static bool g_restartRequested = false;
static bool g_autostartLaunch = false;
static constexpr auto kRestartTopic = "we.application.restart";

/// Explicit AppUserModelID of the process. Must stay in sync with the identity
/// the shortcuts are created for, so a pinned shortcut and a running window are
/// the same taskbar button.
static constexpr wchar_t kAppUserModelId[] = L"ClassToolsLab.WidgetExplorer";

/**
 * @brief Declares the taskbar identity of this process up front.
 *
 * Without an explicit id Windows derives an implicit one from the shortcut a
 * process was started with: every window of the process is then grouped under
 * that shortcut and the taskbar shows the shortcut's name and icon instead of
 * the window's own (why all windows suddenly look like the plugin the shortcut
 * belongs to). Declaring the id here makes Windows use the icon and the title
 * each window actually sets, no matter which shortcut started the process.
 */
static void installAppUserModelId() {
#ifdef Q_OS_WIN
    SetCurrentProcessExplicitAppUserModelID(kAppUserModelId);
#endif
}

static void waitForProcessExit(qint64 pid, int timeoutMs) {
#ifdef Q_OS_WIN
    HANDLE handle = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (!handle)
        return;
    WaitForSingleObject(handle, static_cast<DWORD>(timeoutMs));
    CloseHandle(handle);
#else
    Q_UNUSED(pid);
    Q_UNUSED(timeoutMs);
#endif
}

// Release the single-instance lock, launch a new instance and exit the current
// process. Start first, then unlock: if launching fails the lock remains so
// later processes are not falsely treated as duplicate instances.
static void requestRestart() {
    if (g_restartRequested)
        return;
    g_restartRequested = true;

    const QString exe = QCoreApplication::applicationFilePath();
    const QString workDir = QFileInfo(exe).absolutePath();
    const QStringList args{QStringLiteral("--restart-wait"),
                           QString::number(QCoreApplication::applicationPid())};
    if (!QProcess::startDetached(exe, args, workDir)) {
        g_restartRequested = false;
        qWarning() << "restart: failed to start a new instance";
        return;
    }

    if (g_singleInstance)
        g_singleInstance->release();
    QCoreApplication::quit();
}

static void installRestartHandler(LightWidget *base) {
    auto *widgetManager = base ? base->getWEClass()->widgetManager() : nullptr;
    if (!widgetManager)
        return;
    widgetManager->subscribe(QString::fromLatin1(kRestartTopic), qApp,
                             SubscribeFunc([](const WEvent &) {
                                 requestRestart();
                             }));
}

/**
 * @brief Application entry point.
 * @param argc Number of command line arguments.
 * @param argv Command line arguments.
 * @return Exit code: 0 for a normal exit, non-zero on error or when the user
 *         quit early.
 */
int main(int argc, char *argv[]) {
    // Declare the taskbar identity before creating any window: otherwise
    // Windows uses the shortcut's icon and name for the taskbar (see
    // installAppUserModelId).
    installAppUserModelId();

    // Host-specific setting customization (fixed scheduled task name, fixed
    // custom URL scheme, numeric-only instance scheme editor). Must run before
    // the configuration template is built.
    CustomSettings::install();

    bool pluginManagerMode = false;
    QStringList params = processParams(argc, argv, pluginManagerMode);
    if (g_autostartLaunch)
        qInfo() << "main: launched by logon autostart task";

    // The restarted process waits for the old process to exit so the
    // single-instance lock / local server name are not still occupied.
    if (g_restartWaitPid > 0)
        waitForProcessExit(g_restartWaitPid, 15000);

    // Create the LightWidget instance and initialize the core system.
    auto lw = new LightWidget;
    if (!WE::init(lw))
        return 0;
    if (!lw->init())
        return 0;

    auto config = initConfigManager(lw);

    // Qt environment variables must be set before QApplication exists.
    handleQtEnvironment(config);

    QApplication a(argc, argv);
    // Window icons and titles are set by each window itself (the main window
    // belongs to the active plugin); only an application-level fallback icon is
    // provided here. Do not set applicationDisplayName: the Windows platform
    // plugin appends it to every window title, overriding plugin window titles.
    installApplicationFont();
    a.setWindowIcon(QIcon(":/icons/icons/we.png"));

    // Another instance owns this installation: forward the arguments and exit.
    // The instance key is resolved through the same helper the running instance
    // uses to pick its listen name, so the two cannot disagree.
    auto *singleInstance = new we::WSingleInstance(qApp);
    g_singleInstance = singleInstance;
    if (!singleInstance->acquire(
            WUrlScheme::instanceSchemeFromConfig(config), params))
        return 0;

    // Translation needs QApplication; rebuild the template afterwards so the
    // display names use the active language.
    installTranslation(config);
    config = initConfigManager(lw);

    applyStyle(config);

    // Claim the instance name and install the URL protocols.
    if (!startCommunication(lw, params))
        return 0;

    installRestartHandler(lw);

    lw->startPluginWatch();

    // Plugin manager mode: open the tab shell and keep running.
    if (pluginManagerMode) {
        openPluginManagerWindow(lw);
        return a.exec();
    }

    // Flag plugins that crashed a previous run before loading anything.
    lw->startPluginRecovery();

    if (!initMainPlugin(lw, params, config)) {
        // No main widget: fall back to the host shell so it can be repaired.
        openPluginManagerWindow(lw);
        return a.exec();
    }

    // The main plugin (tray) is ready: keep the application resident in the
    // tray. This is done here rather than at startup because plugin-manager
    // mode and the fallback mode above have no tray and must keep Qt's default
    // "quit when the last window closes"; otherwise the process would have no
    // entry point after its windows close.
    CustomSettings::applyApplicationSettings();

    // A URL passed on the command line is also published on the event bus.
    if (!params.isEmpty())
        deliverArguments(lw, params, true);

    return a.exec();
}

/**
 * @brief Parses the command line into the run mode and the remaining arguments.
 */
QStringList processParams(int argc, char *argv[], bool &pluginManagerMode) {
    QStringList params;
    for (int i = 1; i < argc; ++i) {
        QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == "-pluginmanager" || arg == "--pluginmanager") {
            pluginManagerMode = true;
            continue;
        }
        if (arg == "--restart-wait") {
            if (i + 1 < argc)
                g_restartWaitPid =
                    QString::fromLocal8Bit(argv[++i]).toLongLong();
            continue;
        }
        if (arg == we::WAutostart::commandLineArgument()) {
            g_autostartLaunch = true;
            // Kept in params so the main plugin can tell an autostart launch
            // from a manual one when deciding which external tools to run.
            params.append(arg);
            continue;
        }
        params.append(arg);
    }
    return params;
}

/**
 * @brief Initializes the global configuration document.
 */
we::config::WConfig *initConfigManager(WEBase *base) {
    using namespace we::config;
    QString path = WPath().getModuleFolder() + Config::ConfigPath;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        file.close();

    // Rebuilt on every call so the titles follow the active translator; the
    // template must outlive the config that points at it.
    static std::unique_ptr<WConfigTemplate> rootTemplate;
    if (!rootTemplate)
        rootTemplate = std::make_unique<WConfigTemplate>();
    else
        rootTemplate->clear();
    WConfigTemplate *rootTemplatePtr = rootTemplate.get();
    // The shared Basic/DefaultMain and Basic/UrlScheme entries live in
    // WCoreSettings::buildTemplate so standalone plugin settings show the same
    // complete Basic section as the host.
    WCoreSettings::buildTemplate(*rootTemplatePtr);
    rootTemplatePtr->addString(
        QString::fromUtf8(Config::Basic), Config::CustomUrlScheme,
        WConfigItemInfo().defaultValue(QString()).displayName(
            QObject::tr("Custom URL scheme")));
    // Host-specific entries (instance port) replacing the framework's
    // protocol/alias entries.
    CustomSettings::buildTemplate(*rootTemplatePtr);

    we::config::WConfig *config = base->getWEClass()->configManager();
    config->initialize(path, rootTemplatePtr);
    // Host customization: fixed readable scheme plus hidden scheme switch.
    // Applied here so every template rebuild (including after a language
    // switch) takes effect immediately.
    CustomSettings::configure(config);
    return config;
}

static bool hasBaseConfig(we::config::WConfig *config, const char *key) {
    return config->contains(we::config::WCoreSettings::path(key));
}

static QVariant baseConfigValue(we::config::WConfig *config, const char *key) {
    return config->value(we::config::WCoreSettings::path(key));
}

/**
 * @brief Sets the Qt environment variables from the configuration. Must run
 *        before QApplication is created.
 */
bool handleQtEnvironment(we::config::WConfig *config) {
    if (/*qEnvironmentVariableIsEmpty("QT_FONT_DPI")*/ true) {
        if (we::config::WCoreSettings::scaleEnabled(config)) {
            if (hasBaseConfig(config, Config::Font))
                qputenv("QT_FONT_DPI",
                        baseConfigValue(config, Config::Font).toString().toUtf8());
            if (hasBaseConfig(config, Config::Scale))
                qputenv("QT_SCALE_FACTOR",
                        baseConfigValue(config, Config::Scale).toString().toUtf8());
        }
    }
    return true;
}

/**
 * @brief Installs the UI translation selected by the Language entry.
 */
bool installTranslation(we::config::WConfig *config) {
    static QTranslator translator;
    QString language = hasBaseConfig(config, Config::Language)
                           ? baseConfigValue(config, Config::Language).toString()
                           : QString();
    if (language.isEmpty())
        language = "zh_CN";
    if (language == "en_US")
        return true; // English is the source language.
    if (!translator.load(":/i18n/WECore_" + language))
        qWarning() << "Failed to load the translation file:" << language;
    else
        QCoreApplication::installTranslator(&translator);
    return true;
}

/**
 * @brief Registers the bundled UI font and makes it the default application
 *        font. Must run after QApplication exists and before any widget.
 */
void installApplicationFont() {
    const int fontId = QFontDatabase::addApplicationFont(
        QStringLiteral(":/fonts/HarmonyOS_Sans_SC_Light.ttf"));
    if (fontId < 0) {
        qWarning() << "Failed to load the bundled UI font.";
        return;
    }
    const QStringList families = QFontDatabase::applicationFontFamilies(fontId);
    if (families.isEmpty())
        return;
    QFont appFont = QApplication::font();
    appFont.setFamilies(families);
    QApplication::setFont(appFont);
}

/**
 * @brief Applies the UI style described by the Style section. Must run after
 *        QApplication exists.
 */
bool applyStyle(we::config::WConfig *config) {
    if (!config)
        return false;
    we::config::WCoreSettings::applyStyle(config);
    return true;
}

/**
 * @brief Delivers forwarded arguments to the running application.
 *
 * Arguments naming a known URL scheme go to Topics::Url, everything else to
 * Topics::Arguments.
 */
void deliverArguments(LightWidget *base, const QStringList &arguments,
                      bool urlsOnly = false) {
    auto weclass = base->getWEClass();
    auto *widgetManager = weclass->widgetManager();
    if (!widgetManager)
        return;
    auto *urlScheme = weclass->urlScheme();

    QStringList plain;
    for (const QString &argument : arguments) {
        const QUrl url(argument);
        const QString scheme = url.scheme();
        const QString pluginId =
            urlScheme ? urlScheme->pluginForScheme(scheme) : QString();
        const bool ownScheme =
            urlScheme &&
            ((!urlScheme->instanceScheme().isEmpty() &&
              scheme.compare(urlScheme->instanceScheme(), Qt::CaseInsensitive) ==
                  0) ||
             (!urlScheme->customScheme().isEmpty() &&
              scheme.compare(urlScheme->customScheme(), Qt::CaseInsensitive) ==
                  0));
        if (scheme.isEmpty() || (!ownScheme && pluginId.isEmpty())) {
            plain << argument;
            continue;
        }
        WEvent event(QString::fromLatin1(Topics::Url));
        event.msg.map.insert(QString::fromLatin1(Data::Url),
                             QVariant::fromValue(url));
        event.msg.map.insert(QString::fromLatin1(Data::Plugin), pluginId);
        widgetManager->publish(event);
    }
    if (!urlsOnly && !plain.isEmpty()) {
        WEvent event(QString::fromLatin1(Topics::Arguments));
        event.msg.map.insert(QString::fromLatin1(Data::Arguments), plain);
        widgetManager->publish(event);
    }
}

/**
 * @brief Sets up the custom URL protocols and the single instance lock.
 * @param base The LightWidget instance, used to reach the managers.
 * @param params Arguments of this process, forwarded when another instance runs.
 * @return false when another instance is running; it has then already received
 *         the arguments and this process is expected to exit.
 *
 * Must be called after QApplication exists: both the URL dispatcher and the
 * local socket need a running application object.
 */
bool startCommunication(LightWidget *base, const QStringList &params) {
    auto data = base->getWEBaseData();

    // The URL scheme is created or loaded first, because its value names the
    // instance: two WECore applications can never reach each other.
    auto *urlScheme = new WUrlScheme(qApp);
    urlScheme->initialize();
    // This host never registers the numeric we-xxxxx scheme with the system:
    // the number is kept only as the local HTTP port, while external entry
    // points use the configured custom scheme and http://127.0.0.1:port/.
    // Clean up any registration left by older versions so none remains
    // regardless of configuration state.
    if (!urlScheme->instanceScheme().isEmpty())
        WUrlScheme::unregisterFromSystem(urlScheme->instanceScheme());
    QVariant urlSchemeValue;
    urlSchemeValue.setValue(urlScheme);
    data->addData(QString::fromLatin1(Public::UrlScheme), urlSchemeValue);

    // The instance guard claims the single instance name first, so a second
    // launch can forward its arguments and exit before it touches anything.
    auto *guard = new WInstanceGuard(qApp);
    QVariant guardValue;
    guardValue.setValue(guard);
    data->addData(QString::fromLatin1(Public::InstanceGuard), guardValue);

    QString key = urlScheme->instanceScheme();
    if (key.isEmpty())
        key = WInstanceGuard::defaultKey();

    if (!guard->listen(key)) {
        // A live instance owns the name: hand the arguments over and let the
        // caller exit. A send that fails as well means the name was merely left
        // behind by a killed process, so this instance carries on.
        if (WInstanceGuard::sendArguments(key, params))
            return false;
        qWarning() << "main: cannot claim the instance name" << key;
    }

    // Started only after the instance guard claimed the name: a busy port here
    // belongs to another program and the server may move to a free scheme.
    auto *localServer = new WLocalServer(
        urlScheme, base->getWEClass()->widgetManager(), qApp);
    QVariant localServerValue;
    localServerValue.setValue(localServer);
    data->addData(QString::fromLatin1(Public::LocalServer), localServerValue);

    // A scheme change also renames the single instance name, so the next launch
    // still finds this running instance.
    QObject::connect(urlScheme, &WUrlScheme::instanceSchemeChanged, guard,
                     [guard](const QString &scheme) {
                         if (!scheme.isEmpty())
                             guard->listen(scheme);
                     });

    QObject::connect(guard, &WInstanceGuard::argumentsReceived, qApp,
                     [base](const QStringList &arguments) {
                         deliverArguments(base, arguments);
                     });
    QObject::connect(urlScheme, &WUrlScheme::urlReceived, qApp,
                     [base](const QUrl &url, const QString &scheme,
                            const QString &pluginId) {
                         Q_UNUSED(scheme);
                         auto *widgetManager = base->getWEClass()->widgetManager();
                         if (!widgetManager)
                             return;
                         WEvent event(QString::fromLatin1(Topics::Url));
                         event.msg.map.insert(QString::fromLatin1(Data::Url),
                                              QVariant::fromValue(url));
                         event.msg.map.insert(QString::fromLatin1(Data::Plugin),
                                              pluginId);
                         widgetManager->publish(event);
                     });
    return true;
}

/**
 * @brief Opens the LightWidget tab shell with the package manager tab.
 * @param base The LightWidget instance.
 */
void openPluginManagerWindow(LightWidget *base) {
    auto *window = new LightWidgetWindow(base->pluginConfigManager(), nullptr);
    window->setAttribute(Qt::WA_DeleteOnClose, false);

    // Without a main widget the shell is the only host: a link that uses the
    // application's own scheme brings it to the foreground.
    auto *widgetManager = base->getWEClass()->widgetManager();
    if (widgetManager) {
        widgetManager->subscribe(
            QString::fromLatin1(Topics::Url), window,
            SubscribeFunc([window](const WEvent &event) {
                if (!event.msg.map.value(QString::fromLatin1(Data::Plugin))
                         .toString()
                         .isEmpty())
                    return;
                window->show();
                window->raise();
                window->activateWindow();
            }));
    }
    window->show();
}

/**
 * @brief Initializes and starts the main plugin.
 * @param base The LightWidget instance.
 * @param params The arguments parsed from the command line.
 * @param config The global configuration.
 * @return Whether a main widget was loaded.
 */
bool initMainPlugin(LightWidget *base, QStringList params,
                    we::config::WConfig *config) {
    QUuid defaultMain = QUuid();
    if (hasBaseConfig(config, Config::DefaultMain))
        defaultMain =
            QUuid(baseConfigValue(config, Config::DefaultMain).toString());

    return base->initMainPlugin(params, defaultMain);
}