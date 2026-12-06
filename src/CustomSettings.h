/**
 * @file CustomSettings.h
 * @brief ClassSuite 对 WECore 通用设置的定制项。
 *
 * src/ 属于 WECore 框架而不是 ClassSuite 独有：框架提供一套通用的设置模板，
 * 而具体应用往往需要固定或隐藏其中某些项，让用户少做选择题。这里集中存放
 * ClassSuite 的定制：
 *   - Windows 任务计划程序中的任务名固定为 ClassSuite-Autostart；
 *   - 可读 URL 协议固定为 classsuite://，设置里只保留一个整数端口项（we-xxxxx
 *     的数字），框架原来的「实例协议 / 别名」「默认主插件 UUID」等项直接隐藏。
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
#ifndef CUSTOMSETTINGS_H
#define CUSTOMSETTINGS_H

#include <QString>

namespace we::config {
class WConfig;
class WConfigTemplate;
}

/**
 * @brief ClassSuite 的设置定制入口。
 *
 * install() 必须在配置模板建立之前调用（main.cpp 的最前面）；buildTemplate()
 * 向框架模板追加 ClassSuite 自己的设置项；configure() 在配置初始化之后把旧的
 * 实例协议项同步成端口项的值，并隐藏不再需要的项。
 */
namespace CustomSettings {

/// 固定的任务计划程序名称。
QString autostartTaskName();

/// 固定的可读 URL 协议名（不含 "://"）。
QString customUrlScheme();

/// 应用进程级行为（托盘常驻时关闭「最后一个窗口关闭即退出」）。需在
/// QApplication 创建之后调用。
void applyApplicationSettings();

/// 固定任务计划名。
void install();

/// 向框架设置模板追加 ClassSuite 的设置项（实例端口）。
void buildTemplate(we::config::WConfigTemplate &root);

/// 固定可读协议、同步实例协议项并隐藏不再需要的设置项。
void configure(we::config::WConfig *config);

} // namespace CustomSettings

#endif // CUSTOMSETTINGS_H
