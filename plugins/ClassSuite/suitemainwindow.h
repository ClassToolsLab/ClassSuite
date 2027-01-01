/**
 * @file suitemainwindow.h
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
#ifndef SUITEMAINWINDOW_H
#define SUITEMAINWINDOW_H

#include <QHash>
#include <QIcon>
#include <QList>
#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <QUuid>
#include <QUrl>
#include <QUrlQuery>
#include <QWidget>

class QCloseEvent;
class QEvent;
class QJsonObject;
class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkAccessManager;
class QNetworkReply;
class QPushButton;
class QStackedWidget;
class QTabWidget;
class QTextBrowser;
class QToolButton;
class QVBoxLayout;
class NavSideBar;
class FlowLayout;

namespace we {
class WWidgetManager;
class WPluginManager;
class WServiceRegistry;
namespace config {
class WConfig;
class WConfigWidget;
} // namespace config
} // namespace we

// 「班集」外壳主窗口。
//
// 「主界面」（启动器）本身就是第一个标签页，始终固定在最前面，与后续打开的
// 工具标签并列显示。主界面上列出全局控件目录里所有子应用工具磁贴；用户点击
// 某个磁贴后才把对应的子应用界面挂成一个新的标签页并切换过去。因此未点击
// 工具时不会打开任何工具标签页（也不会触发 QuantifyPageHost 那样的惰性创建）。
//
// 外壳不直接依赖任何子应用：磁贴列表来自服务注册表中声明的页面服务
// （we::uipages::kIfaceId），配置页显示框架创建的全局 WConfig。
class SuiteMainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit SuiteMainWindow(we::WServiceRegistry *serviceRegistry,
                             we::config::WConfig *config,
                             const QString &dataDir = QString(),
                             we::WPluginManager *pluginManager = nullptr,
                             QWidget *parent = nullptr);
    ~SuiteMainWindow() override;

    // 通过服务发现收集页面服务，按标题排序重建主界面磁贴。
    // 必须等所有插件加载完成后再调用（见 SuitePlugin::init）。
    void rebuildPages();

    // URL 入口：显示/前置主窗口，并按 URL 中的路由打开页面或独立窗口。
    // 支持 we-<digits>://suite、we-<digits>://page?name=...、
    // we-<digits>://sortition[?mode=...]、we-<digits>://tool?id=...（外部工具）
    // 及各自的 HTTP 回退形态。
    void showFromUrl(const QUrl &url);

    // 该 URL 是否由本外壳处理（用于总线订阅过滤，避免响应其他插件的路由）。
    bool handlesUrl(const QUrl &url) const;

    // 是否把关闭动作解释为「隐藏到托盘」。托盘不可用时关闭会正常退出。
    void setCloseToTray(bool enabled);

    // 本次进程是否由任务计划程序的登录自启动触发（命令行带 --autostart）。
    void setAutostartLaunch(bool autostart) { m_autostartLaunch = autostart; }

protected:
    // 关闭主窗口只隐藏到托盘，不退出程序；真正退出走托盘菜单。
    void closeEvent(QCloseEvent *event) override;
    // 应用调色板变化（即深浅主题切换）时刷新本窗口的配色。
    void changeEvent(QEvent *event) override;

private:
    struct Entry {
        QString title;
        QString desc;
        QIcon icon;
        QWidget *page = nullptr;
        QUuid pluginId;      // 插件实例 UUID，用于启用/停用
        QString uuid;        // 插件固定的 UUID（插件自身声明）
        QString localUuid;   // 本地实例 UUID（框架分配）
        QString serviceName; // 页面服务名，用于插件管理页展示
        QString key;         // URL 用的 ASCII 标识（服务名后缀）
        QString readme;      // 插件提供的 README.md 绝对路径或外链
        QString author;      // 来自插件元数据
        QString version;     // 来自插件元数据
        QString homepage;    // 插件主页（可选）
        bool enabled = true; // 插件是否启用
        bool sidebar = false;      // 贡献到主界面侧栏（而非磁贴）
        bool sidebarFooter = false; // 贡献到侧栏脚注区（多项，排在固定脚注前）
        QString sidebarIcon;       // 侧栏图标（单色 SVG 资源路径）
    };

    QList<Entry> collectEntries() const;
    // 插件管理列表用：在页面服务之外补上已停用（或暂未提供页面）的插件，
    // 否则停用后条目会消失，无法再启用。
    QList<Entry> collectManagerEntries() const;
    // 按服务发现结果重建主界面侧栏：固定「主界面 / 插件管理 / 设置」，
    // 中间插入声明了 sidebar 元数据的贡献页。
    void rebuildSidebar();
    // 切到主界面标签页并显示指定侧栏页面。
    void activateSidebarPage(QWidget *page);
    void openPage(const Entry &entry);
    // 把页面从标签栏取出，作为独立窗口显示（快捷方式入口）。
    void openPageDetached(const Entry &entry);
    void openPageDetached(const QString &title);
    void openSettingsPage();
    void openHelpPage();
    // 配置里记录的开机自启模式（AutoStart/Mode）。
    QString currentAutoStartMode() const;
    // 主界面内切换：启动器视图 / 「插件管理」视图（不新增标签页）。
    void showHomeView();
    void openPluginManagerPage(const QString &key = QString());
    QWidget *buildPluginManagerView();

    // 外部工具（任意文件 / 命令 / URL 启动器），持久化到数据目录。
    struct ExternalTool {
        QString id;
        QString name;
        QString description;
        QString target;
        QString arguments;
        QString workingDir;
        int showMode = 1; // SW_NORMAL
        QString iconPath;
        QString homepage;
        // 多个触发器共用一个启动动作。
        QStringList urlTriggers;      // URL 响应：内部路由/URL 触发串列表
        bool triggerOnClick = true;   // 在主界面点击执行
        bool confirmOnClick = false;  // 点击执行前弹出确认询问
        bool triggerOnAutostart = false; // 登录自启动时执行
        bool triggerOnStartup = false;   // 软件启动时执行
    };
    // 主界面磁贴显示/隐藏管理（tile_visibility.json）。
    QString tileVisibilityPath() const;
    void loadTileVisibility();
    void saveTileVisibility() const;
    bool isTileHidden(const QString &key) const;
    void setTileHidden(const QString &key, bool hidden);
    void openTileManagerDialog();
    // 外部工具持久化与管理。
    QString externalToolsPath() const;
    void loadExternalTools();
    void saveExternalTools() const;
    QJsonObject externalToolToJson(const ExternalTool &tool) const;
    ExternalTool externalToolFromJson(const QJsonObject &obj) const;
    QIcon externalToolIcon(const ExternalTool &tool) const;
    void launchExternalTool(const ExternalTool &tool);
    // 主界面点击触发器：按需弹出确认询问后启动。
    void triggerExternalToolOnClick(const ExternalTool &tool);
    // 软件启动/登录自启动触发器。
    void runStartupExternalTools();
    // 根据 URL 查找绑定到该路由（及查询参数）的外部工具，返回下标。
    int matchExternalToolAction(const QUrl &url) const;
    void openExternalToolManager();
    bool runExternalToolDialog(ExternalTool &tool, QWidget *parent);
    void importExternalTools();
    void exportExternalTools();
    void createExternalToolShortcut(const ExternalTool &tool);

    void rebuildPluginManager();
    void selectPlugin(const QString &key);
    void refreshPluginDetail();
    // 启用/停用插件：停用立即卸载，启用立即加载并初始化。
    void togglePluginEnabled(const QUuid &pluginId);
    // 外链 README：缓存路径、拉取与渲染。候选地址按顺序回退，
    // 与「工具市场」访问 GitHub 的方式一致（raw.githubusercontent → jsDelivr）。
    QString readmeCachePath(const QString &key) const;
    void fetchReadme(const QString &key, const QList<QUrl> &urls);
    void requestReadme(const QString &key, const QList<QUrl> &urls, int index);
    void showReadme(const Entry &entry);
    // 显示外链 README 的来源状态（实时拉取 / 本地缓存与缓存时间）。
    void setReadmeSource(const QString &text);
    // 按当前主题（由应用调色板判断深浅）重建本窗口的样式表。
    void applyThemeStyle();
    // 构造指向本实例路由的 URL：优先使用应用自身协议，否则回退本地 HTTP。
    QUrl makeRouteUrl(const QString &route,
                      const QUrlQuery &query = QUrlQuery()) const;
    // 生成指向本外壳 URL 的快捷方式（.lnk / .url 由用户选择）。
    void createShortcut();
    // 为指定 URL 生成快捷方式（默认保存到桌面），@p icon 非空时用作图标，
    // @p iconKey 用于复用同一条目生成的 .ico 缓存文件。
    void createShortcutFor(const QUrl &url, const QString &suggestedName,
                           const QIcon &icon = QIcon(),
                           const QString &iconKey = QString());
    // 重启应用：通知宿主释放单实例锁后拉起新进程。
    void restartApplication();
    // 插件数据目录（data/data）导入导出：只处理插件业务数据，不含日志与临时
    // 文件。@p dataPath 为该目录的绝对路径。
    void exportPluginData(const QString &dataPath, const QString &pluginName);
    void importPluginData(const QString &dataPath, const QString &pluginName);
    // 关闭指定标签页。索引 0（主界面）不可关闭；只移除不销毁，工具页归插件所有，
    // 设置页保留实例以便再次打开。
    void closeTab(int index);

    we::WServiceRegistry *m_serviceRegistry = nullptr;
    we::WPluginManager *m_pluginManager = nullptr; // 读取作者/版本/主页等元数据
    we::config::WConfig *m_config = nullptr;
    NavSideBar *m_sidebar = nullptr;    // 主界面内部的导航栏（可折叠）
    QList<QWidget *> m_sidebarPages;    // 挂在主界面堆栈中的侧栏贡献页
    QStringList m_sidebarSignature;     // 侧栏条目签名，避免无谓重建
    bool m_sidebarBuilt = false;        // 是否已完成首次侧栏构建
    QWidget *m_activeSidebarPage = nullptr; // 当前侧栏页，重建后据此恢复选中
    QWidget *m_home = nullptr;          // 固定在索引 0 的主界面标签页
    FlowLayout *m_tileLayout = nullptr;
    we::config::WConfigWidget *m_settingsWidget = nullptr; // 内嵌设置页
    QStackedWidget *m_homeStack = nullptr; // 主界面内视图堆栈（启动器/插件管理）
    QWidget *m_managerPage = nullptr;
    QWidget *m_helpPage = nullptr;      // 插件管理视图
    QListWidget *m_pluginList = nullptr;   // 左侧插件列表
    QLineEdit *m_pluginSearch = nullptr;   // 插件搜索框
    QTabWidget *m_pluginTabs = nullptr;    // 右侧 介绍 / 管理
    QLabel *m_pluginIcon = nullptr;
    QLabel *m_pluginName = nullptr;
    QLabel *m_pluginMeta = nullptr;
    QLabel *m_pluginInfo = nullptr; // 作者 / 版本 / 状态 / 主页
    QTextBrowser *m_pluginIntro = nullptr;
    QPushButton *m_openDetachedButton = nullptr;
    QPushButton *m_refreshReadmeButton = nullptr; // 仅外链 README 显示
    QLabel *m_readmeSourceLabel = nullptr;        // 外链 README 的来源/缓存时间
    QNetworkAccessManager *m_network = nullptr;
    QHash<QString, QNetworkReply *> m_readmeReplies; // key → 正在进行的请求
    QString m_dataDir;
    QString m_readmeCacheDir;
    bool m_autostartLaunch = false;
    QVBoxLayout *m_pluginActions = nullptr; // 管理页行动列表
    QString m_selectedKey;                  // 当前选中的插件
    QList<ExternalTool> m_externalTools;    // 外部工具列表
    QHash<QString, bool> m_hiddenTiles;     // 磁贴 key → 是否隐藏
    // 打开设置页时的开机自启模式；保存时与之相同则不再写任务计划程序。
    QString m_lastAutoStartMode;
    QVariantMap m_lastStyleValues;
    QVariantMap m_lastUrlSchemeValues;
    QTabWidget *m_tabs = nullptr;
    bool m_closeToTray = true;
    bool m_applyingStyle = false; // applyThemeStyle 重入保护
};

#endif // SUITEMAINWINDOW_H
