/**
 * @file CustomSettings.cpp
 * @brief ClassSuite 对 WECore 通用设置的定制项实现。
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
#include "CustomSettings.h"

#include "WECore/config/WConfig.h"
#include "WECore/config/WConfigItemInfo.h"
#include "WECore/config/WConfigTemplate.h"
#include "WECore/config/WConfigViewer.h"
#include "WECore/config/WCoreSettings.h"
#include "WECore/def/wedef.h"
#include "WECore/system/wautostart.h"

#include <QApplication>
#include <QRegularExpression>
#include <QSystemTrayIcon>

#include <cstring>

using namespace we::Consts;

namespace {

/// 新增的端口设置项键名：we-xxxxx 中的五位数。
constexpr auto kPortKey = "UrlSchemePort";
/// 固定的任务计划程序名称。
constexpr auto kAutostartTaskName = "ClassSuite-Autostart";
/// 固定的可读协议：classsuite://。
constexpr auto kCustomSchemeName = "classsuite";
constexpr int kPortMin = 10000;
constexpr int kPortMax = 65535;

/// 当前界面语言，由 configure() 从配置中读取；用于为 ClassSuite 自有设置项
/// 提供中英文文本，避免修改 WECore 框架翻译文件。
char g_language[16] = "zh_CN";

bool isEnglishLanguage() {
    return (g_language[0] == 'e' || g_language[0] == 'E') &&
           (g_language[1] == 'n' || g_language[1] == 'N');
}

QString localized(const char *zh, const char *en) {
    return isEnglishLanguage() ? QString::fromUtf8(en) : QString::fromUtf8(zh);
}

/// Extracts the number from "we-12345" (or a plain number); 0 when malformed.
int portFromStored(const QString &text) {
    static const QRegularExpression pattern(
        QStringLiteral("^(?:we-)?(\\d{5})$"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = pattern.match(text.trimmed());
    return match.hasMatch() ? match.captured(1).toInt() : 0;
}

bool isValidPort(int port) {
    return port >= kPortMin && port <= kPortMax;
}

} // namespace

namespace CustomSettings {

QString autostartTaskName() {
    return QString::fromLatin1(kAutostartTaskName);
}

QString customUrlScheme() {
    return QString::fromLatin1(kCustomSchemeName);
}

void applyApplicationSettings() {
    if (!qApp)
        return;
    // ClassSuite 以托盘常驻方式运行：主界面关闭只是隐藏，工具窗口（独立页面、
    // 小窗等）可能比主界面活得更久。若沿用 Qt 的「最后一个可见窗口关闭即退出」，
    // 在主界面隐藏时关掉任意一个工具窗口都会把整个进程带走。没有托盘时保持 Qt
    // 默认行为，否则窗口全部关闭后就没有任何入口了。
    if (QSystemTrayIcon::isSystemTrayAvailable())
        qApp->setQuitOnLastWindowClosed(false);
}

void install() {
    // 任务计划名固定，创建、查询、删除都用它：不同安装之间不再按可执行文件
    // 路径推导名称，用户也不会再看到随路径变化的名字。
    we::WAutostart::setTaskName(autostartTaskName());
}

void buildTemplate(we::config::WConfigTemplate &root) {
    // 用一个整数设置项代替框架的「实例协议 / 别名」：设置页上就是一个数字
    // 输入框（微调框），同时说明仍然可以直接用 classsuite:// 打开本实例。
    const QString basic = QString::fromUtf8(Config::Basic);
    root.addInt(
        basic, QString::fromLatin1(kPortKey),
        we::config::WConfigItemInfo()
            .displayName(localized("实例端口", "Instance port"))
            .description(localized(
                "五位数字，作为本实例的本地 HTTP 端口（http://127.0.0.1:端口/）"
                "与内部实例标识。本实例只使用 classsuite:// 和 "
                "127.0.0.1:端口触发，不注册 we-xxxxx 协议。修改后需重启生效。",
                "Five digits used as the local HTTP port (http://127.0.0.1:port/) "
                "and internal instance identifier. This instance is opened only "
                "through classsuite:// and 127.0.0.1:port; the we-xxxxx protocol "
                "is never registered. Takes effect after a restart."))
            .defaultValue(0)
            .range(kPortMin, kPortMax)
            .property(we::config::Property::RestartRequired));

    // 只使用 custom URL：不向系统注册 we-xxxxx 协议，内部仍用该数字作为
    // 本地 HTTP 端口与单实例标识。此项隐藏，由 ClassSuite 固定为关闭。
    root.addBool(
        basic, QString::fromLatin1(Config::InstanceSchemeEnabled),
        we::config::WConfigItemInfo()
            .displayName(localized("注册实例协议", "Register instance scheme"))
            .description(localized("关闭后只注册可读协议（classsuite://）",
                                   "Only the readable classsuite:// scheme is "
                                   "registered when disabled"))
            .defaultValue(true));

    // 缩放与字体缩放沿用框架默认的 Basic 设置项与默认布局，不再追加自定义
    // 「启用缩放」开关或分组。
}

void configure(we::config::WConfig *config) {
    if (!config)
        return;

    const QString languagePath =
        we::config::WCoreSettings::path(Config::Language);
    const QString language = config->value(languagePath).toString().trimmed();
    const QByteArray languageCode =
        (language.isEmpty() ? QStringLiteral("zh_CN") : language).toLatin1();
    std::strncpy(g_language, languageCode.constData(), sizeof(g_language) - 1);
    g_language[sizeof(g_language) - 1] = '\0';

    // 可读协议固定为 classsuite://：写入后由 WUrlScheme 注册到系统。
    const QString aliasPath =
        we::config::WCoreSettings::path(Config::CustomUrlScheme);
    const QString currentAlias = config->value(aliasPath).toString().trimmed();
    bool changed = false;
    if (currentAlias.compare(customUrlScheme(), Qt::CaseInsensitive) != 0) {
        config->setValue(aliasPath, customUrlScheme());
        changed = true;
    }

    // 端口项是新设置项，框架的实例协议项只作为 WUrlScheme 的读取来源：
    // 每次启动把端口项同步过去；端口项还没有值时（首次升级），沿用原有协议号。
    const QString portPath = we::config::WCoreSettings::path(kPortKey);
    const QString schemePath = we::config::WCoreSettings::path(Config::UrlScheme);
    int port = config->value(portPath).toInt();
    if (!isValidPort(port)) {
        port = portFromStored(config->value(schemePath).toString());
        if (isValidPort(port)) {
            config->setValue(portPath, port);
            changed = true;
        }
    }
    if (isValidPort(port)) {
        const QString scheme = QStringLiteral("we-%1").arg(port);
        if (config->value(schemePath).toString().compare(
                scheme, Qt::CaseInsensitive) != 0) {
            config->setValue(schemePath, scheme);
            changed = true;
        }
    }
    // 不注册 we-xxxxx 协议，只使用 classsuite://；端口数字仍作为内部端口。
    const QString enabledPath =
        we::config::WCoreSettings::path(Config::InstanceSchemeEnabled);
    if (config->value(enabledPath).toBool()) {
        config->setValue(enabledPath, false);
        changed = true;
    }
    // 框架内置项与缩放组由 WConfigTemplate 重建时统一刷新；这里仅同步
    // ClassSuite 自有「实例端口」项在配置中的显示文本与说明。
    if (config->document() && config->document()->root()) {
        we::config::WConfigViewer *root = config->document()->root();
        auto updateText = [&](we::config::WConfigViewer *viewer, const QString &key,
                              const QString &name, const QString &desc) {
            if (!viewer)
                return;
            we::config::WConfigDataBase *data = viewer->findConfigData(key);
            if (!data)
                return;
            we::config::WConfigItemInfo info = data->info();
            info.displayName(name).description(desc);
            data->setInfo(info);
        };
        const QString basicPath = QString::fromUtf8(Config::Basic);
        we::config::WConfigViewer *basicViewer = root->findChildViewer(basicPath);
        if (basicViewer) {
            updateText(
                basicViewer, QString::fromLatin1(kPortKey),
                localized("实例端口", "Instance port"),
                localized(
                    "五位数字，作为本实例的本地 HTTP 端口（http://127.0.0.1:端口/）"
                    "与内部实例标识。本实例只使用 classsuite:// 和 "
                    "127.0.0.1:端口触发，不注册 we-xxxxx 协议。修改后需重启生效。",
                    "Five digits used as the local HTTP port (http://127.0.0.1:port/) "
                    "and internal instance identifier. This instance is opened only "
                    "through classsuite:// and 127.0.0.1:port; the we-xxxxx protocol "
                    "is never registered. Takes effect after a restart."));
        }
    }

    if (changed)
        config->save();

    // 这些项不再暴露给用户：别名固定，实例协议由上方的端口项驱动，
    // 默认主插件与「是否注册实例协议」由程序自己维护。
    config->setDisplayFilter(
        QString::fromUtf8(Config::Basic),
        we::config::WConfigFilterMode::Blacklist,
        {QString::fromLatin1(Config::UrlScheme),
         QString::fromLatin1(Config::CustomUrlScheme),
         QString::fromLatin1(Config::DefaultMain),
         QString::fromLatin1(Config::InstanceSchemeEnabled)});
}

} // namespace CustomSettings
