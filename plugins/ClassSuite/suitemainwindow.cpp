/**
 * @file suitemainwindow.cpp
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
#include "suitemainwindow.h"

#include "WECore/config/WConfig.h"
#include "WECore/config/WCoreSettings.h"
#include "WECore/config/WConfigWidget.h"
#include "WECore/def/wedef.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wpluginmanager.h"
#include "WECore/service/wserviceregistry.h"
#include "WECore/service/wuipageservice.h"
#include "WECore/style/wstyle.h"
#include "WECore/system/wlocalserver.h"
#include "WECore/system/wurlscheme.h"
#include "WECore/utils/flowlayout.h"
#include "WECore/utils/navsidebar.h"
#include "WECore/widget/whelp.h"
#include "WECore/utils/wpath.h"
#include "WECore/utils/wshortcut.h"
#include "WECore/we/we.h"
#include "WECore/we/webase.h"
#include "WECore/we/weclass.h"
#include "WECore/widget/wwidgetmanager.h"

#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDataStream>
#include <QDateTime>
#include <QDebug>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSet>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QtCore/private/qzipreader_p.h>
#include <QtCore/private/qzipwriter_p.h>
#include <algorithm>
#include <functional>
#include <utility>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <shellapi.h>
#include <windows.h>
#endif

using namespace we;

// ---- 可拖出为独立窗口的标签页支持 ----
// DetachableTabBar：检测「按下后拖动到标签栏之外再松开」，通知宿主把该标签页
// 取出成独立窗口。不改变标签顺序（顺序由外壳固定），因此第一个标签始终固定。
namespace {
class DetachableTabBar : public QTabBar {
public:
    explicit DetachableTabBar(QTabWidget *owner) : QTabBar(owner), m_owner(owner) {}

    void setOnDetach(std::function<void(QWidget *, const QPoint &)> fn) {
        m_onDetach = std::move(fn);
    }
    // 受保护的标签页（如固定在最前的「主界面」）不允许被拖出。
    void setProtectedWidget(QWidget *w) { m_protected = w; }

protected:
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton && m_owner) {
            m_pressIndex = tabAt(e->position().toPoint());
            m_pressPage =
                m_pressIndex >= 0 ? m_owner->widget(m_pressIndex) : nullptr;
            m_pressGlobal = e->globalPosition().toPoint();
            m_moved = false;
        }
        QTabBar::mousePressEvent(e);
    }

    void mouseMoveEvent(QMouseEvent *e) override {
        if ((e->buttons() & Qt::LeftButton) && m_pressPage &&
            (e->globalPosition().toPoint() - m_pressGlobal).manhattanLength() >=
                QApplication::startDragDistance())
            m_moved = true;
        QTabBar::mouseMoveEvent(e);
    }

    void mouseReleaseEvent(QMouseEvent *e) override {
        QWidget *page = m_pressPage;
        const bool moved = m_moved;
        m_pressIndex = -1;
        m_pressPage = nullptr;
        m_moved = false;
        QTabBar::mouseReleaseEvent(e);

        if (e->button() != Qt::LeftButton || !moved || !page ||
            page == m_protected)
            return;
        // 指针在标签栏之外松开：视为「拖出为独立窗口」。
        const QPoint gp = e->globalPosition().toPoint();
        if (!rect().contains(mapFromGlobal(gp)) && m_onDetach)
            m_onDetach(page, gp);
    }

private:
    QTabWidget *m_owner = nullptr;
    QWidget *m_protected = nullptr;
    std::function<void(QWidget *, const QPoint &)> m_onDetach;
    int m_pressIndex = -1;
    QWidget *m_pressPage = nullptr;
    QPoint m_pressGlobal;
    bool m_moved = false;
};

// DetachableTabWidget：使用自定义标签栏的 QTabWidget，支持把标签页拖出成独立窗口。
class DetachableTabWidget : public QTabWidget {
public:
    explicit DetachableTabWidget(QWidget *parent = nullptr)
        : QTabWidget(parent) {
        auto *bar = new DetachableTabBar(this);
        bar->setOnDetach(
            [this](QWidget *page, const QPoint &gp) { detachPage(page, gp); });
        setTabBar(bar);
        m_bar = bar;
    }

    void setProtectedWidget(QWidget *w) {
        m_protected = w;
        if (m_bar)
            m_bar->setProtectedWidget(w);
    }

    // 页面关闭后从独立窗口交还：重新挂成一个标签页。
    void returnPage(QWidget *page, const QString &title, const QIcon &icon) {
        if (!page)
            return;
        const int index = addTab(page, icon, title);
        setCurrentIndex(index);
    }

    void detachPage(QWidget *page, const QPoint &globalPos);

private:
    DetachableTabBar *m_bar = nullptr;
    QWidget *m_protected = nullptr;
};

// DetachedPageWindow：承载被拖出的标签页的顶层窗口。关闭时把页面交还标签栏，
// 而不是随之销毁——页面归插件所有，销毁会让插件持有悬空指针。
class DetachedPageWindow : public QMainWindow {
public:
    DetachedPageWindow(DetachableTabWidget *owner, QWidget *page,
                       const QString &title, const QIcon &icon)
        : QMainWindow(nullptr), m_owner(owner), m_title(title), m_icon(icon) {
        setWindowTitle(title);
        setWindowIcon(icon);
        setAttribute(Qt::WA_DeleteOnClose, true);
        setCentralWidget(page);
        resize(900, 640);
    }

protected:
    void closeEvent(QCloseEvent *e) override {
        if (QWidget *page = takeCentralWidget()) {
            if (m_owner)
                m_owner->returnPage(page, m_title, m_icon);
        }
        QMainWindow::closeEvent(e);
    }

private:
    QPointer<DetachableTabWidget> m_owner;
    QString m_title;
    QIcon m_icon;
};

// SuiteTile：主界面工具磁贴。左侧图标，右侧上方名称、下方描述。
// 右上角的「···」按钮进入插件管理页，与点击磁贴打开工具互不影响。
class SuiteTile : public QFrame {
public:
    SuiteTile(const QString &title, const QString &desc, const QIcon &icon,
              std::function<void()> onClicked,
              std::function<void()> onManage, QWidget *parent = nullptr,
              const QString &manageTip = QStringLiteral("管理此插件"))
        : QFrame(parent), m_onClicked(std::move(onClicked)) {
        setObjectName(QStringLiteral("suiteTile"));
        setCursor(Qt::PointingHandCursor);
        setFixedSize(236, 96);
        setAttribute(Qt::WA_Hover, true);

        auto *root = new QHBoxLayout(this);
        root->setContentsMargins(16, 14, 16, 14);
        root->setSpacing(14);

        auto *iconLabel = new QLabel(this);
        iconLabel->setFixedSize(40, 40);
        iconLabel->setAlignment(Qt::AlignCenter);
        if (icon.isNull()) {
            iconLabel->setText(QStringLiteral("•"));
        } else {
            iconLabel->setPixmap(icon.pixmap(40, 40));
        }
        iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        root->addWidget(iconLabel, 0, Qt::AlignVCenter);

        auto *textCol = new QVBoxLayout;
        textCol->setContentsMargins(0, 0, 0, 0);
        textCol->setSpacing(2);

        auto *name = new QLabel(title, this);
        name->setObjectName(QStringLiteral("suiteTileName"));
        name->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        textCol->addWidget(name);

        if (!desc.isEmpty()) {
            auto *descLabel = new QLabel(desc, this);
            descLabel->setObjectName(QStringLiteral("suiteTileDesc"));
            descLabel->setWordWrap(true);
            descLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            textCol->addWidget(descLabel);
        }
        textCol->addStretch(1);
        root->addLayout(textCol, 1);

        // 「···」：磁贴子控件自行消费点击，不会冒泡到 mouseReleaseEvent。
        auto *more = new QToolButton(this);
        more->setObjectName(QStringLiteral("suiteTileMore"));
        more->setText(QStringLiteral("●●●"));
        more->setToolTip(manageTip);
        more->setCursor(Qt::PointingHandCursor);
        more->setFixedSize(22, 22);
        more->move(width() - 30, 6);
        if (onManage)
            connect(more, &QToolButton::clicked, this, std::move(onManage));
    }

protected:
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton &&
            rect().contains(e->position().toPoint()) && m_onClicked)
            m_onClicked();
        QFrame::mouseReleaseEvent(e);
    }

private:
    std::function<void()> m_onClicked;
};

void DetachableTabWidget::detachPage(QWidget *page, const QPoint &globalPos) {
    if (!page || page == m_protected)
        return;
    const int index = indexOf(page);
    if (index < 0)
        return;
    const QString title = tabText(index);
    const QIcon icon = tabIcon(index);
    removeTab(index); // 只移除标签，不销毁页面

    auto *win = new DetachedPageWindow(this, page, title, icon);
    const QSize sz = win->size();
    win->move(globalPos - QPoint(sz.width() / 2, 20));
    win->show();
    // 标签页在 Tab 内被 hide() 过（非当前页），带有「显式隐藏」标记；仅靠父窗口
    // show() 不会让它重新显示，必须显式 show()，否则独立窗口内容为空。
    page->show();
    win->raise();
    win->activateWindow();
}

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

// 页面标题 → URL 友好标识（纯 ASCII）。未收录的插件回退到服务名后缀。
QString friendlyPageKey(const QString &title) {
    static const QHash<QString, QString> keys = {
        {QStringLiteral("抽签"), QStringLiteral("sortition")},
        {QStringLiteral("量化"), QStringLiteral("classpoints")},
        {QStringLiteral("排座"), QStringLiteral("seating")},
        {QStringLiteral("计时器"), QStringLiteral("timer")},
        {QStringLiteral("名单"), QStringLiteral("roster")},
        {QStringLiteral("投票器"), QStringLiteral("vote")},
        {QStringLiteral("工具市场"), QStringLiteral("market")},
        {QStringLiteral("GitHub 加速"), QStringLiteral("fastgh")},
    };
    return keys.value(title);
}

// 路由：应用自身协议（we-xxxxx://route）取 host；本地 HTTP 回退地址
// （http://127.0.0.1:<port>/route）取路径第一段。
QString routeOf(const QUrl &url) {
    const QString host = url.host().trimmed();
    if (!host.isEmpty() && !isLoopbackHost(host))
        return host;
    return url.path().section(QLatin1Char('/'), 1, 1);
}

// Windows ShowWindow 显示模式的展示文案（与 ShellExecuteEx 的 nShow 对应）。
QString showModeLabel(int mode) {
    switch (mode) {
    case 0:
        return QStringLiteral("隐藏 (SW_HIDE)");
    case 1:
        return QStringLiteral("普通 (SW_NORMAL)");
    case 2:
        return QStringLiteral("最小化 (SW_SHOWMINIMIZED)");
    case 3:
        return QStringLiteral("最大化 (SW_SHOWMAXIMIZED)");
    case 4:
        return QStringLiteral("显示但不激活 (SW_SHOWNOACTIVATE)");
    case 7:
        return QStringLiteral("最小化但不激活 (SW_SHOWMINNOACTIVE)");
    case 8:
        return QStringLiteral("不激活显示 (SW_SHOWNA)");
    case 10:
        return QStringLiteral("按最近状态显示 (SW_SHOWDEFAULT)");
    default:
        return QStringLiteral("普通 (SW_NORMAL)");
    }
}

} // namespace

SuiteMainWindow::SuiteMainWindow(WServiceRegistry *serviceRegistry,
                                 we::config::WConfig *config,
                                 const QString &dataDir,
                                 WPluginManager *pluginManager, QWidget *parent)
    : QMainWindow(parent), m_serviceRegistry(serviceRegistry),
      m_pluginManager(pluginManager), m_config(config), m_dataDir(dataDir) {
    setWindowTitle(QStringLiteral("班集"));
    // 主窗口即 ClassSuite 本体界面，任务栏/窗口图标统一使用应用图标。
    setWindowIcon(QIcon(QStringLiteral(":/icons/icons/we.png")));

    m_readmeCacheDir = QDir(m_dataDir).filePath(QStringLiteral("readme"));
    if (!m_dataDir.isEmpty())
        QDir().mkpath(m_readmeCacheDir);

    auto *tabs = new DetachableTabWidget(this);
    m_tabs = tabs;
    m_tabs->setDocumentMode(true);
    setCentralWidget(m_tabs);

    // ---- 主界面（启动器）：固定的第一个标签页 ----
    // 主界面内部采用 Sortition 风格布局：左侧 72px 导航栏 + 右侧启动器内容。
    // 侧栏固定「主界面 / 插件管理 / 设置」三项；插件可通过页面服务的 sidebar
    // 元数据把页面贡献到中间区域，由 rebuildSidebar() 动态重建。
    m_home = new QWidget(m_tabs);
    m_home->setObjectName(QStringLiteral("suiteHome"));
    auto *homeRoot = new QHBoxLayout(m_home);
    homeRoot->setContentsMargins(0, 0, 0, 0);
    homeRoot->setSpacing(0);

    m_sidebar = new NavSideBar(m_home);
    m_sidebar->setExpandable(true);
    m_sidebar->addNavItem(QStringLiteral(":/suite/icons/home.svg"),
                          QStringLiteral("主界面"));
    m_sidebar->addNavItem(QStringLiteral(":/suite/icons/plugins.svg"),
                          QStringLiteral("插件管理"));
    m_sidebar->addFooterItem(QStringLiteral(":/wecore/icons/help.svg"),
                             QStringLiteral("帮助"));
    m_sidebar->addFooterItem(QStringLiteral(":/suite/icons/settings.svg"),
                             QStringLiteral("设置"));
    connect(m_sidebar, &NavSideBar::itemActivated, this, [this](int index) {
        // 索引 0 是「主界面」；1 是「插件管理」；随后是插件贡献的侧栏页
        // （索引 2 起与主界面堆栈一一对应）；接着是底部「帮助」，最后是「设置」。
        if (index == 0) {
            showHomeView();
            return;
        }
        if (index == 1) {
            openPluginManagerPage();
            return;
        }
        const int pageIndex = index - 2;
        if (pageIndex >= 0 && pageIndex < m_sidebarPages.size()) {
            activateSidebarPage(m_sidebarPages.at(pageIndex));
            return;
        }
        if (index == 2 + m_sidebarPages.size()) {
            openHelpPage();
            return;
        }
        openSettingsPage();
    });
    homeRoot->addWidget(m_sidebar);

    // 主界面内部视图堆栈：启动器与插件管理共用同一个标签页，互不新建 Tab。
    m_homeStack = new QStackedWidget(m_home);
    m_homeStack->setObjectName(QStringLiteral("suiteHomeStack"));
    homeRoot->addWidget(m_homeStack, 1);

    auto *body = new QWidget;
    auto *bodyRoot = new QVBoxLayout(body);
    bodyRoot->setContentsMargins(32, 28, 32, 28);
    bodyRoot->setSpacing(8);

    auto *titleRow = new QHBoxLayout;
    titleRow->setSpacing(12);
    auto *title = new QLabel(QStringLiteral("班集"), body);
    title->setObjectName(QStringLiteral("suiteHomeTitle"));
    titleRow->addWidget(title);
    titleRow->addStretch(1);

    auto *tileManageButton = new QPushButton(QStringLiteral("管理磁贴"), body);
    tileManageButton->setObjectName(QStringLiteral("suiteHomeActionButton"));
    tileManageButton->setToolTip(
        QStringLiteral("选择主界面要显示或隐藏的工具磁贴"));
    connect(tileManageButton, &QPushButton::clicked, this,
            &SuiteMainWindow::openTileManagerDialog);
    titleRow->addWidget(tileManageButton, 0, Qt::AlignTop);

    auto *externalToolsButton =
        new QPushButton(QStringLiteral("管理外部工具"), body);
    externalToolsButton->setObjectName(
        QStringLiteral("suiteHomeActionButton"));
    externalToolsButton->setToolTip(
        QStringLiteral("添加任意文件、命令或 URL 作为主界面启动项"));
    connect(externalToolsButton, &QPushButton::clicked, this,
            &SuiteMainWindow::openExternalToolManager);
    titleRow->addWidget(externalToolsButton, 0, Qt::AlignTop);

    auto *shortcutButton =
        new QPushButton(QStringLiteral("创建快捷方式"), body);
    shortcutButton->setObjectName(QStringLiteral("suiteShortcutButton"));
    shortcutButton->setToolTip(
        QStringLiteral("生成指向本窗口 URL 的快捷方式（.lnk 或 .url）"));
    connect(shortcutButton, &QPushButton::clicked, this,
            &SuiteMainWindow::createShortcut);
    titleRow->addWidget(shortcutButton, 0, Qt::AlignTop);

    auto *restartButton = new QPushButton(QStringLiteral("重启"), body);
    restartButton->setObjectName(QStringLiteral("suiteRestartButton"));
    restartButton->setToolTip(QStringLiteral("重新启动班集"));
    connect(restartButton, &QPushButton::clicked, this,
            &SuiteMainWindow::restartApplication);
    titleRow->addWidget(restartButton, 0, Qt::AlignTop);
    bodyRoot->addLayout(titleRow);

    auto *hint = new QLabel(QStringLiteral("选择一个工具开始使用"), body);
    hint->setObjectName(QStringLiteral("suiteHomeHint"));
    bodyRoot->addWidget(hint);
    bodyRoot->addSpacing(20);

    // 磁贴容器：流式布局，随窗口宽度自动换行；配合 heightForWidth 让高度自适应。
    auto *tileHost = new QWidget(body);
    QSizePolicy tileHostPolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    tileHostPolicy.setHeightForWidth(true);
    tileHost->setSizePolicy(tileHostPolicy);
    m_tileLayout = new FlowLayout(tileHost, 0, 16, 16);
    bodyRoot->addWidget(tileHost);

    // 「设置」不再与工具磁贴并列陈列：入口只保留在左侧导航栏底部（见上面的
    // addFooterItem），主界面这里只放工具磁贴。
    bodyRoot->addStretch(1);

    // 启动器内容放进滚动区：宽度变窄时磁贴会换行成很多行，若不滚动就会把
    // 整个主界面的最小高度抬得很高；放进 QScrollArea 后窗口可以继续变矮。
    auto *homeScroll = new QScrollArea(m_homeStack);
    homeScroll->setWidgetResizable(true);
    homeScroll->setFrameShape(QFrame::NoFrame);
    homeScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    homeScroll->setWidget(body);

    m_homeStack->addWidget(homeScroll);
    m_homeStack->addWidget(buildPluginManagerView());

    m_tabs->addTab(m_home, QStringLiteral("主界面"));
    m_tabs->setCurrentIndex(0);

    // 主界面固定在索引 0，不允许被拖出成独立窗口。
    tabs->setProtectedWidget(m_home);

    // 标签页可关闭：工具页与设置页都能关掉，避免页面常驻。主界面是固定启动器，
    // 去掉它的关闭按钮（索引 0），并对其关闭请求做二次拦截。
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(false);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this,
            &SuiteMainWindow::closeTab);
    if (QTabBar *bar = m_tabs->tabBar())
        bar->setTabButton(0, QTabBar::RightSide, nullptr);

    // 载入磁贴显示状态与外部工具列表，供首次构建主界面使用。
    loadTileVisibility();
    loadExternalTools();

    // 主界面配色跟随当前主题：深浅由应用调色板判断，主题切换时重建样式表。
    // WSkyStyle 切换深/浅色会替换应用调色板，本窗口通过 changeEvent 收到通知。
    applyThemeStyle();
    rebuildPages();
    // 软件启动 / 登录自启动触发器：等事件循环开始后再拉起外部工具，避免阻塞构造。
    QTimer::singleShot(0, this, [this]() { runStartupExternalTools(); });
}

SuiteMainWindow::~SuiteMainWindow() = default;

void SuiteMainWindow::changeEvent(QEvent *event) {
    // Both events occur when a style switch replaces the palette: the application
    // level one for a global palette change, the widget level one for the palette
    // the new style installs. The reentrancy guard plus the identical-sheet check
    // in applyThemeStyle() keep the setStyleSheet → event → apply cycle finite.
    if (event->type() == QEvent::ApplicationPaletteChange ||
        event->type() == QEvent::PaletteChange)
        applyThemeStyle();
    QMainWindow::changeEvent(event);
}

void SuiteMainWindow::applyThemeStyle() {
    // 防重入：setStyleSheet 自身可能再次派发调色板事件。
    if (m_applyingStyle)
        return;
    m_applyingStyle = true;
    // 深浅由应用调色板判断，不再单独维护一套主题开关：WSkyStyle 切到深色时
    // 会把调色板一起换成深色，并触发 ApplicationPaletteChange。
    const bool dark = qApp->palette().color(QPalette::Window).lightness() < 128;
    const QString window = dark ? QStringLiteral("#1C2028")
                                : QStringLiteral("#F3F3F3");
    const QString text = dark ? QStringLiteral("#E4E8F0")
                              : QStringLiteral("#1A1A1A");
    const QString muted = dark ? QStringLiteral("#98A2B3")
                               : QStringLiteral("#5A5A5A");
    const QString tile = dark ? QStringLiteral("#242A34")
                              : QStringLiteral("#FFFFFF");
    const QString tileBorder = dark ? QStringLiteral("#323A48")
                                    : QStringLiteral("#E0E0E0");
    const QString accent = dark ? QStringLiteral("#5AA9FF")
                                : QStringLiteral("#0078D4");
    const QString hover = dark ? QStringLiteral("#2C333F")
                               : QStringLiteral("#F7FBFF");
    const QString buttonBorder = dark ? QStringLiteral("#3C4553")
                                      : QStringLiteral("#C8C8C8");

    const QString sheet =
        QStringLiteral(R"(
        QWidget#suiteHome { background: %1; }
        QLabel#suiteHomeTitle { color: %2; font-size: 24px; font-weight: 600; }
        QLabel#suiteHomeHint { color: %3; font-size: 13px; }
        QFrame#suiteTile {
            background: %4; border: 1px solid %5; border-radius: 10px;
        }
        QFrame#suiteTile:hover { border: 1px solid %6; background: %7; }
        QLabel#suiteTileName { color: %2; font-size: 15px; font-weight: 600; }
        QLabel#suiteTileDesc { color: %3; font-size: 12px; }
        QPushButton#suiteShortcutButton {
            background: %4; border: 1px solid %8; border-radius: 6px;
            padding: 5px 12px; color: %2;
        }
        QPushButton#suiteShortcutButton:hover {
            border: 1px solid %6; color: %6;
        }
        QPushButton#suiteRestartButton {
            background: %4; border: 1px solid %8; border-radius: 6px;
            padding: 5px 12px; color: %2;
        }
        QPushButton#suiteRestartButton:hover {
            border: 1px solid %6; color: %6;
        }
        QPushButton#suiteHomeActionButton {
            background: %4; border: 1px solid %8; border-radius: 6px;
            padding: 5px 12px; color: %2;
        }
        QPushButton#suiteHomeActionButton:hover {
            border: 1px solid %6; color: %6;
        }
        QFrame#suiteTileManageRow {
            background: %4; border: 1px solid %5; border-radius: 8px;
        }
        QToolButton#suiteTileMore {
            background: transparent; border: none; color: %3; font-size: 16px;
        }
        QToolButton#suiteTileMore:hover { color: %6; }
        QLabel#suiteManagerTitle { color: %2; font-size: 22px; font-weight: 600; }
        QLineEdit#suiteManagerSearch {
            background: %4; border: 1px solid %5; border-radius: 6px;
            padding: 6px 10px; color: %2;
        }
        QListWidget#suitePluginList {
            background: transparent; border: none; outline: none;
        }
        QListWidget#suitePluginList::item { border-radius: 8px; margin: 2px 0; }
        QListWidget#suitePluginList::item:hover { background: %7; }
        QListWidget#suitePluginList::item:selected { background: %7; }
        QWidget#suitePluginRow { background: transparent; }
        QLabel#suitePluginRowName { color: %2; font-size: 14px; font-weight: 600; }
        QLabel#suitePluginRowDesc { color: %3; font-size: 12px; }
        QLabel#suiteManagerName { color: %2; font-size: 22px; font-weight: 600; }
        QLabel#suiteManagerMeta { color: %3; font-size: 12px; }
        QLabel#suitePluginInfo { color: %3; font-size: 12px; }
        QLabel#suiteReadmeSource { color: %3; font-size: 12px; }
        QTextBrowser#suitePluginIntro {
            background: transparent; border: none; color: %2;
        }
        QWidget#suiteManagerAction { background: transparent; }
        QLabel#suiteManagerActionName { color: %2; font-size: 13px; }
        QLabel#suiteManagerUrl { color: %6; font-size: 12px; }
        QWidget#suiteManager, QWidget#suiteManagerSide,
        QWidget#suiteManagerDetail, QWidget#suiteManagerContent,
        QScrollArea { background: transparent; }
        /* 去掉标签页内容区默认的 1px 边框：它不可见却占用空间。 */
        QTabWidget::pane { border: none; }
    )")
                      .arg(window, text, muted, tile, tileBorder, accent, hover,
                           buttonBorder);
    // Applying an identical sheet would only raise another palette event; skip it
    // so the changeEvent → applyThemeStyle cycle stops after one real change.
    if (sheet != styleSheet())
        setStyleSheet(sheet);

    // Markdown 文档内的文字颜色不受控件样式表控制，单独设置默认样式。
    if (m_pluginIntro)
        m_pluginIntro->document()->setDefaultStyleSheet(
            QStringLiteral("body { color: %1; } h1, h2, h3, h4 { color: %1; } "
                           "a { color: %2; }")
                .arg(text, accent));
    m_applyingStyle = false;
}

QList<SuiteMainWindow::Entry> SuiteMainWindow::collectEntries() const {
    QList<Entry> entries;
    if (!m_serviceRegistry)
        return entries;

    // 服务发现：只认页面服务接口标识，不关心具体是哪个插件实现。
    const QList<ServiceInfo> services =
        m_serviceRegistry->discover(QString::fromLatin1(uipages::kIfaceId));
    for (const ServiceInfo &info : services) {
        const QString title =
            info.metadata.value(QString::fromLatin1(uipages::kMetaTitle))
                .toString();
        if (title.isEmpty())
            continue;

        auto *page = qobject_cast<QWidget *>(info.provider);
        if (!page)
            continue;

        Entry entry;
        entry.title = title;
        entry.desc = info.metadata
                         .value(QString::fromLatin1(uipages::kMetaDesc))
                         .toString();
        entry.icon = info.metadata
                         .value(QString::fromLatin1(uipages::kMetaIcon))
                         .value<QIcon>();
        entry.page = page;
        entry.serviceName = info.name;
        entry.readme =
            info.metadata.value(QString::fromLatin1(uipages::kMetaReadme))
                .toString();
        // 侧栏贡献：插件声明 sidebar 后由外壳挂进主界面堆栈，不再生成磁贴。
        entry.sidebarFooter =
            info.metadata.value(QString::fromLatin1(uipages::kMetaSidebarFooter))
                .toBool();
        entry.sidebar =
            entry.sidebarFooter ||
            info.metadata.value(QString::fromLatin1(uipages::kMetaSidebar)).toBool();
        entry.sidebarIcon =
            info.metadata
                .value(QString::fromLatin1(uipages::kMetaSidebarIcon))
                .toString();
        // URL 中不夹带中文：页面服务可自带友好标识（uipages::kMetaKey），
        // 其次使用内建标题映射，最后才回退到服务名后缀（插件本机 UUID）。
        entry.key =
            info.metadata.value(QString::fromLatin1(uipages::kMetaKey)).toString();
        if (entry.key.isEmpty())
            entry.key = friendlyPageKey(entry.title);
        if (entry.key.isEmpty()) {
            const QString prefix =
                QString::fromLatin1(uipages::kServiceNamePrefix);
            entry.key = info.name.startsWith(prefix)
                            ? info.name.mid(prefix.size())
                            : info.name;
            // QUuid::toString() 默认带花括号；URL 里用不带括号的形式。
            if (entry.key.size() > 1 &&
                entry.key.startsWith(QLatin1Char('{')) &&
                entry.key.endsWith(QLatin1Char('}')))
                entry.key = entry.key.mid(1, entry.key.size() - 2);
        }
        if (entry.key.isEmpty())
            entry.key = QStringLiteral("page%1").arg(entries.size());

        // 作者/版本/状态/主页直接取插件元数据：服务名后缀就是插件实例 UUID。
        const QString prefix =
            QString::fromLatin1(uipages::kServiceNamePrefix);
        const QUuid pluginId(
            info.name.startsWith(prefix) ? info.name.mid(prefix.size())
                                         : info.name);
        entry.pluginId = pluginId;
        if (m_pluginManager && !pluginId.isNull()) {
            if (WPlugin *plugin = m_pluginManager->getPluginById(pluginId)) {
                entry.author = plugin->author();
                entry.version = plugin->version();
                entry.homepage =
                    plugin->getMetaData(QString::fromLatin1(Consts::Plugin::Homepage))
                        .toString();
                entry.enabled = plugin->enabled();
                entry.uuid = plugin->uuid().toString(QUuid::WithoutBraces);
                entry.localUuid =
                    plugin->localUuid().toString(QUuid::WithoutBraces);
            }
        }
        entries.append(entry);
    }

    // 插件无法得知其他插件的存在，因此不提供自定义排序；按标题本地化排序即可。
    std::sort(entries.begin(), entries.end(),
              [](const Entry &a, const Entry &b) {
                  return QString::localeAwareCompare(a.title, b.title) < 0;
              });
    return entries;
}

QList<SuiteMainWindow::Entry> SuiteMainWindow::collectManagerEntries() const {
    QList<Entry> entries = collectEntries();

    // 页面服务只覆盖已加载的插件页面贡献者；已停用的插件不再注册服务，
    // 若只按服务收集，停用后条目会从列表里消失，用户就没有入口再启用它。
    if (m_pluginManager) {
        QSet<QUuid> known;
        for (const Entry &entry : std::as_const(entries)) {
            if (!entry.pluginId.isNull())
                known.insert(entry.pluginId);
        }

        for (WPlugin *plugin : m_pluginManager->allPluginsInst()) {
            if (!plugin || known.contains(plugin->localUuid()))
                continue;

            Entry entry;
            entry.title = plugin->name();
            entry.desc = plugin->desc();
            // ClassSuite 自身即外壳主体，条目图标改用应用图标。
            entry.icon =
                plugin->name().compare(QStringLiteral("ClassSuite"),
                                       Qt::CaseInsensitive) == 0
                    ? QIcon(QStringLiteral(":/icons/icons/we.png"))
                    : QIcon(QStringLiteral(":/suite/icons/plugins.svg"));
            entry.pluginId = plugin->localUuid();
            // 无页面贡献时没有服务名：URL 标识退回不带花括号的实例 UUID。
            entry.key = plugin->localUuid().toString(QUuid::WithoutBraces);
            entry.author = plugin->author();
            entry.version = plugin->version();
            entry.homepage =
                plugin->getMetaData(QString::fromLatin1(Consts::Plugin::Homepage))
                    .toString();
            entry.enabled = plugin->enabled();
            entry.uuid = plugin->uuid().toString(QUuid::WithoutBraces);
            entry.localUuid =
                plugin->localUuid().toString(QUuid::WithoutBraces);
            entries.append(entry);
        }

        std::sort(entries.begin(), entries.end(),
                  [](const Entry &a, const Entry &b) {
                      return QString::localeAwareCompare(a.title, b.title) < 0;
                  });
    }
    return entries;
}

void SuiteMainWindow::rebuildPages() {
    if (!m_tileLayout || !m_tabs)
        return;

    // 只重建主界面上的工具磁贴；已打开的工具标签页保持原状。
    while (QLayoutItem *item = m_tileLayout->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }

    const QList<Entry> entries = collectEntries();
    for (const Entry &entry : entries) {
        // 侧栏贡献页由导航栏直接进入，不重复陈列成磁贴。
        if (entry.sidebar)
            continue;
        // 用户隐藏的磁贴不加入主界面布局，但仍可从插件管理页打开。
        if (isTileHidden(entry.key))
            continue;
        // 磁贴：左图标，右上名称，下方描述。
        auto *tile = new SuiteTile(
            entry.title, entry.desc, entry.icon,
            [this, entry]() { openPage(entry); },
            [this, key = entry.key]() { openPluginManagerPage(key); },
            m_tileLayout->parentWidget());
        m_tileLayout->addWidget(tile);
    }

    // 外部工具磁贴：无论是否勾选「在主界面点击执行」都显示在主界面；
    // 勾选该触发器时点击才执行（按需确认），右上「···」打开外部工具管理。
    for (const ExternalTool &tool : std::as_const(m_externalTools)) {
        const QString tileKey = QStringLiteral("tool:") + tool.id;
        if (isTileHidden(tileKey))
            continue;
        QString title = tool.name.trimmed();
        if (title.isEmpty())
            title = QFileInfo(tool.target.trimmed()).fileName();
        if (title.isEmpty())
            title = tool.target.trimmed();
        auto *tile = new SuiteTile(
            title, tool.description, externalToolIcon(tool),
            [this, tool]() {
                if (tool.triggerOnClick)
                    triggerExternalToolOnClick(tool);
            },
            [this]() { openExternalToolManager(); },
            m_tileLayout->parentWidget(),
            QStringLiteral("管理外部工具"));
        m_tileLayout->addWidget(tile);
    }

    rebuildSidebar();

    qInfo() << "Suite: home has" << entries.size() << "tool(s)";
}

void SuiteMainWindow::rebuildSidebar() {
    if (!m_sidebar || !m_homeStack)
        return;

    QList<Entry> mainEntries;
    QList<Entry> footerEntries;
    const QList<Entry> entries = collectEntries();
    for (const Entry &entry : entries) {
        if (!entry.sidebar)
            continue;
        // 脚注项排在主导航之后，但仍在固定「设置」之前；按钮索引与
        // m_sidebarPages 的顺序保持一致。
        if (entry.sidebarFooter)
            footerEntries.append(entry);
        else
            mainEntries.append(entry);
    }
    QList<Entry> sideEntries = mainEntries;
    sideEntries.append(footerEntries);

    // 服务注册会频繁触发重建：条目及其页面指针都没变时直接返回，避免抖动。
    QStringList signature;
    signature.reserve(sideEntries.size());
    for (const Entry &entry : sideEntries) {
        signature << QStringLiteral("%1|%2|%3|%4")
                         .arg(entry.key, entry.title,
                              QString::number(
                                  reinterpret_cast<quintptr>(entry.page), 16),
                              entry.sidebarFooter ? QStringLiteral("f")
                                                  : QStringLiteral("m"));
    }
    bool unchanged = m_sidebarBuilt && signature == m_sidebarSignature;
    if (unchanged) {
        for (const Entry &entry : std::as_const(sideEntries)) {
            if (!m_sidebarPages.contains(entry.page)) {
                unchanged = false;
                break;
            }
        }
    }
    if (unchanged)
        return;

    m_sidebarSignature = signature;
    m_sidebarBuilt = true;

    const int previousStackIndex = m_homeStack->currentIndex();
    QWidget *previousActive = m_activeSidebarPage;
    const bool wasHelpPage =
        m_helpPage && m_homeStack->currentWidget() == m_helpPage;

    // 先摘下旧页面但不销毁：页面始终归插件所有。
    for (QWidget *page : std::as_const(m_sidebarPages)) {
        if (page)
            m_homeStack->removeWidget(page);
    }
    m_sidebarPages.clear();

    // 重建导航项：固定的两项 + 主导航贡献页 + 脚注贡献页 + 固定「设置」。
    // 索引 2 起与 m_sidebarPages 的顺序一一对应。
    m_sidebar->clearItems();
    m_sidebar->addNavItem(QStringLiteral(":/suite/icons/home.svg"),
                          QStringLiteral("主界面"));
    m_sidebar->addNavItem(QStringLiteral(":/suite/icons/plugins.svg"),
                          QStringLiteral("插件管理"));
    for (const Entry &entry : std::as_const(mainEntries)) {
        const QString icon =
            entry.sidebarIcon.isEmpty()
                ? QStringLiteral(":/suite/icons/plugins.svg")
                : entry.sidebarIcon;
        m_sidebar->addNavItem(icon, entry.title);
    }
    for (const Entry &entry : std::as_const(footerEntries)) {
        const QString icon =
            entry.sidebarIcon.isEmpty()
                ? QStringLiteral(":/suite/icons/plugins.svg")
                : entry.sidebarIcon;
        m_sidebar->addFooterItem(icon, entry.title);
    }
    m_sidebar->addFooterItem(QStringLiteral(":/wecore/icons/help.svg"),
                             QStringLiteral("帮助"));
    m_sidebar->addFooterItem(QStringLiteral(":/suite/icons/settings.svg"),
                             QStringLiteral("设置"));

    // 贡献页挂进主界面堆栈；若此前被当作普通标签打开过，先取下标签。
    for (const Entry &entry : std::as_const(sideEntries)) {
        if (!entry.page)
            continue;
        const int tabIndex = m_tabs ? m_tabs->indexOf(entry.page) : -1;
        if (tabIndex > 0)
            m_tabs->removeTab(tabIndex);
        if (m_homeStack->indexOf(entry.page) < 0)
            m_homeStack->addWidget(entry.page);
        m_sidebarPages.append(entry.page);
    }

    // 恢复原选中项：侧栏页仍在则回到该页；否则保持插件管理视图或回启动器。
    const int restored = previousActive
                             ? m_sidebarPages.indexOf(previousActive)
                             : -1;
    if (restored >= 0) {
        m_sidebar->setCurrentIndex(restored + 2);
        m_homeStack->setCurrentWidget(m_sidebarPages.at(restored));
    } else if (wasHelpPage) {
        m_activeSidebarPage = nullptr;
        m_sidebar->setCurrentIndex(2 + m_sidebarPages.size());
    } else {
        m_activeSidebarPage = nullptr;
        m_sidebar->setCurrentIndex(previousStackIndex == 1 ? 1 : 0);
    }
}

void SuiteMainWindow::activateSidebarPage(QWidget *page) {
    if (!page || !m_sidebarPages.contains(page))
        return;

    // 侧栏属于「主界面」标签页：先把该标签切到前台。
    if (m_tabs && m_home) {
        const int homeIndex = m_tabs->indexOf(m_home);
        if (homeIndex >= 0)
            m_tabs->setCurrentIndex(homeIndex);
    }

    const int stackIndex = m_homeStack->indexOf(page);
    if (stackIndex < 0)
        return;
    m_homeStack->setCurrentIndex(stackIndex);
    // 侧栏按钮索引按「主导航贡献页 → 脚注贡献页」排列，可能与堆栈索引不同，
    // 因此用页面在侧栏列表中的位置换算。
    const int sidebarIndex = m_sidebarPages.indexOf(page);
    if (sidebarIndex >= 0)
        m_sidebar->setCurrentIndex(sidebarIndex + 2);
    m_activeSidebarPage = page;
}

void SuiteMainWindow::openPage(const Entry &entry) {
    if (!m_tabs || !entry.page)
        return;

    // 侧栏页常驻主界面堆栈，不能重复挂成标签。
    if (entry.sidebar && m_sidebarPages.contains(entry.page)) {
        activateSidebarPage(entry.page);
        return;
    }

    // 主界面固定占用索引 0，工具标签一律追加在其后。
    int index = m_tabs->indexOf(entry.page);
    if (index < 0) {
        if (entry.icon.isNull())
            index = m_tabs->addTab(entry.page, entry.title);
        else
            index = m_tabs->addTab(entry.page, entry.icon, entry.title);
    }

    m_tabs->setCurrentIndex(index);
}

void SuiteMainWindow::openPageDetached(const Entry &entry) {
    if (!entry.page || !m_tabs)
        return;

    // 侧栏页不脱离主界面：切换到该页即可。
    if (entry.sidebar && m_sidebarPages.contains(entry.page)) {
        activateSidebarPage(entry.page);
        return;
    }

    // 同一页面已经在独立窗口中：前置该窗口，避免把它重新挂到新窗口。
    for (QWidget *top : QApplication::topLevelWidgets()) {
        auto *main = qobject_cast<QMainWindow *>(top);
        if (main && main != this && main->centralWidget() == entry.page) {
            if (main->isMinimized())
                main->showNormal();
            else
                main->show();
            main->raise();
            main->activateWindow();
            return;
        }
    }

    // 页面已在标签栏中时先移除标签（只移除不销毁），再交给独立窗口承载。
    const int index = m_tabs->indexOf(entry.page);
    if (index >= 0)
        m_tabs->removeTab(index);

    auto *tabs = static_cast<DetachableTabWidget *>(m_tabs);
    auto *win = new DetachedPageWindow(tabs, entry.page, entry.title, entry.icon);
    win->setAttribute(Qt::WA_DeleteOnClose, true);
    const QRect host = geometry();
    win->move(host.center() - QPoint(win->width() / 2, win->height() / 2));
    win->show();
    // 从标签栏取出的页面带有「显式隐藏」标记，必须显式 show()。
    entry.page->show();
    win->raise();
    win->activateWindow();
}

void SuiteMainWindow::openPageDetached(const QString &titleOrKey) {
    const QString target = titleOrKey.trimmed();
    if (target.isEmpty())
        return;
    const QList<Entry> entries = collectEntries();
    // 按 URL 用的 ASCII 标识匹配。
    for (const Entry &entry : entries) {
        if (entry.key.compare(target, Qt::CaseInsensitive) == 0) {
            openPageDetached(entry);
            return;
        }
    }
}

void SuiteMainWindow::showHomeView() {
    if (m_homeStack)
        m_homeStack->setCurrentIndex(0);
    if (m_sidebar)
        m_sidebar->setCurrentIndex(0);
    m_activeSidebarPage = nullptr;
}

QWidget *SuiteMainWindow::buildPluginManagerView() {
    auto *view = new QWidget(m_homeStack);
    view->setObjectName(QStringLiteral("suiteManager"));
    m_managerPage = view;

    auto *root = new QHBoxLayout(view);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // 左侧：插件列表（仿 ClassIsland 的插件页）。
    auto *side = new QWidget(view);
    side->setObjectName(QStringLiteral("suiteManagerSide"));
    side->setMaximumWidth(320);
    auto *sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(24, 28, 16, 20);
    sideLayout->setSpacing(12);

    auto *title = new QLabel(QStringLiteral("插件"), side);
    title->setObjectName(QStringLiteral("suiteManagerTitle"));
    sideLayout->addWidget(title);

    m_pluginSearch = new QLineEdit(side);
    m_pluginSearch->setObjectName(QStringLiteral("suiteManagerSearch"));
    m_pluginSearch->setPlaceholderText(QStringLiteral("搜索插件…"));
    m_pluginSearch->setClearButtonEnabled(true);
    sideLayout->addWidget(m_pluginSearch);

    m_pluginList = new QListWidget(side);
    m_pluginList->setObjectName(QStringLiteral("suitePluginList"));
    m_pluginList->setFrameShape(QFrame::NoFrame);
    m_pluginList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pluginList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_pluginList->setSpacing(2);
    sideLayout->addWidget(m_pluginList, 1);

    connect(m_pluginSearch, &QLineEdit::textChanged, this,
            [this](const QString &text) {
                const QString needle = text.trimmed();
                for (int i = 0; i < m_pluginList->count(); ++i) {
                    QListWidgetItem *item = m_pluginList->item(i);
                    item->setHidden(
                        !needle.isEmpty() &&
                        !item->data(Qt::UserRole + 1)
                             .toString()
                             .contains(needle, Qt::CaseInsensitive));
                }
            });
    connect(m_pluginList, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem *current, QListWidgetItem *) {
                if (!current)
                    return;
                m_selectedKey = current->data(Qt::UserRole).toString();
                refreshPluginDetail();
            });

    root->addWidget(side);

    // 右侧：插件详情 + 「介绍 / 管理」两个标签页。
    auto *detail = new QWidget(view);
    detail->setObjectName(QStringLiteral("suiteManagerDetail"));
    auto *detailLayout = new QVBoxLayout(detail);
    detailLayout->setContentsMargins(28, 28, 32, 24);
    detailLayout->setSpacing(14);

    auto *head = new QHBoxLayout;
    head->setSpacing(16);
    m_pluginIcon = new QLabel(detail);
    m_pluginIcon->setFixedSize(56, 56);
    m_pluginIcon->setAlignment(Qt::AlignCenter);
    head->addWidget(m_pluginIcon, 0, Qt::AlignTop);

    auto *nameCol = new QVBoxLayout;
    nameCol->setContentsMargins(0, 0, 0, 0);
    nameCol->setSpacing(4);
    m_pluginName = new QLabel(detail);
    m_pluginName->setObjectName(QStringLiteral("suiteManagerName"));
    nameCol->addWidget(m_pluginName);
    m_pluginMeta = new QLabel(detail);
    m_pluginMeta->setObjectName(QStringLiteral("suiteManagerMeta"));
    m_pluginMeta->setWordWrap(true);
    m_pluginMeta->setTextInteractionFlags(Qt::TextSelectableByMouse);
    nameCol->addWidget(m_pluginMeta);
    // 作者 / 版本 / 状态 / 主页：仿 ClassIsland 的插件详情信息行。
    m_pluginInfo = new QLabel(detail);
    m_pluginInfo->setObjectName(QStringLiteral("suitePluginInfo"));
    m_pluginInfo->setTextFormat(Qt::RichText);
    m_pluginInfo->setOpenExternalLinks(true);
    m_pluginInfo->setTextInteractionFlags(Qt::TextBrowserInteraction);
    nameCol->addWidget(m_pluginInfo);
    head->addLayout(nameCol, 1);

    m_openDetachedButton = new QPushButton(QStringLiteral("独立窗口"), detail);
    m_openDetachedButton->setObjectName(QStringLiteral("suiteManagerButton"));
    connect(m_openDetachedButton, &QPushButton::clicked, this, [this]() {
        if (!m_selectedKey.isEmpty())
            openPageDetached(m_selectedKey);
    });
    head->addWidget(m_openDetachedButton, 0, Qt::AlignTop);
    detailLayout->addLayout(head);

    m_pluginTabs = new QTabWidget(detail);
    m_pluginTabs->setObjectName(QStringLiteral("suitePluginTabs"));
    m_pluginTabs->setDocumentMode(true);

    // 介绍页：由 ClassSuite 渲染插件提供的 README（本地 Markdown 或外链缓存）。
    // 外链 README 提供「刷新」按钮，插件自带的本地 README 不需要该按钮。
    auto *introPage = new QWidget(m_pluginTabs);
    auto *introLayout = new QVBoxLayout(introPage);
    introLayout->setContentsMargins(0, 6, 0, 0);
    introLayout->setSpacing(6);

    auto *introTop = new QHBoxLayout;
    introTop->setContentsMargins(0, 0, 0, 0);
    introTop->addStretch(1);
    // 来源提示：区分「实时拉取」与「本地缓存（含缓存时间）」，刷新按钮始终可用。
    m_readmeSourceLabel = new QLabel(introPage);
    m_readmeSourceLabel->setObjectName(QStringLiteral("suiteReadmeSource"));
    m_readmeSourceLabel->setVisible(false);
    introTop->addWidget(m_readmeSourceLabel, 0, Qt::AlignRight);
    m_refreshReadmeButton = new QPushButton(QStringLiteral("刷新"), introPage);
    m_refreshReadmeButton->setObjectName(QStringLiteral("suiteManagerButton"));
    m_refreshReadmeButton->setVisible(false);
    connect(m_refreshReadmeButton, &QPushButton::clicked, this, [this]() {
        if (m_selectedKey.isEmpty())
            return;
        // 手动刷新：丢弃缓存后重新拉取。
        const QString cache = readmeCachePath(m_selectedKey);
        if (!cache.isEmpty())
            QFile::remove(cache);
        refreshPluginDetail();
    });
    introTop->addWidget(m_refreshReadmeButton, 0, Qt::AlignRight);
    introLayout->addLayout(introTop);

    m_pluginIntro = new QTextBrowser(introPage);
    m_pluginIntro->setObjectName(QStringLiteral("suitePluginIntro"));
    m_pluginIntro->setFrameShape(QFrame::NoFrame);
    // README 里的链接只允许网页地址：本地文件路径在运行时并不存在，
    // 点击会打开失败，因此直接忽略。
    // openLinks 必须关闭，否则 QTextBrowser 会在 anchorClicked 之前
    // 自行导航到 file: 等地址。
    m_pluginIntro->setOpenLinks(false);
    m_pluginIntro->setOpenExternalLinks(false);
    connect(m_pluginIntro, &QTextBrowser::anchorClicked, this,
            [](const QUrl &url) {
                const QString scheme = url.scheme().toLower();
                if (scheme == QStringLiteral("http") ||
                    scheme == QStringLiteral("https"))
                    QDesktopServices::openUrl(url);
            });
    introLayout->addWidget(m_pluginIntro, 1);
    m_pluginTabs->addTab(introPage, QStringLiteral("介绍"));

    // 管理页：ClassSuite 生成的 URL 行动与快捷方式创建。
    auto *manageScroll = new QScrollArea(m_pluginTabs);
    manageScroll->setWidgetResizable(true);
    manageScroll->setFrameShape(QFrame::NoFrame);
    // 长路径 / URL 改为在标签内换行，禁止管理页横向溢出滚动。
    manageScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *manage = new QWidget(manageScroll);
    manage->setObjectName(QStringLiteral("suiteManagerContent"));
    m_pluginActions = new QVBoxLayout(manage);
    m_pluginActions->setContentsMargins(0, 8, 0, 0);
    m_pluginActions->setSpacing(10);
    m_pluginActions->addStretch(1);
    manageScroll->setWidget(manage);
    m_pluginTabs->addTab(manageScroll, QStringLiteral("管理"));

    detailLayout->addWidget(m_pluginTabs, 1);
    root->addWidget(detail, 1);
    return view;
}

void SuiteMainWindow::openPluginManagerPage(const QString &key) {
    if (!m_homeStack || !m_managerPage)
        return;

    m_homeStack->setCurrentIndex(1);
    if (m_sidebar)
        m_sidebar->setCurrentIndex(1);
    m_activeSidebarPage = nullptr;
    rebuildPluginManager();
    if (!key.isEmpty())
        selectPlugin(key);
}

void SuiteMainWindow::selectPlugin(const QString &key) {
    if (!m_pluginList)
        return;
    for (int i = 0; i < m_pluginList->count(); ++i) {
        QListWidgetItem *item = m_pluginList->item(i);
        if (item->data(Qt::UserRole).toString() == key) {
            m_pluginList->setCurrentItem(item);
            return;
        }
    }
}

void SuiteMainWindow::rebuildPluginManager() {
    if (!m_pluginList)
        return;

    const QString previous = m_selectedKey;
    const QList<Entry> entries = collectManagerEntries();

    const QSignalBlocker blocker(m_pluginList);
    m_pluginList->clear();
    for (const Entry &entry : entries) {
        // 条目文字留空：显示内容完全由自定义行控件负责，避免列表在图标
        // 背后绘制一层重复的文字。
        auto *item = new QListWidgetItem(m_pluginList);
        item->setData(Qt::UserRole, entry.key);
        item->setData(Qt::UserRole + 1, entry.title + QLatin1Char(' ') + entry.desc);
        item->setToolTip(entry.desc);
        item->setSizeHint(QSize(0, 62));

        auto *row = new QWidget(m_pluginList);
        row->setObjectName(QStringLiteral("suitePluginRow"));
        row->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(8, 6, 8, 6);
        rowLayout->setSpacing(10);

        auto *icon = new QLabel(row);
        icon->setFixedSize(28, 28);
        icon->setAlignment(Qt::AlignCenter);
        if (!entry.icon.isNull())
            icon->setPixmap(entry.icon.pixmap(28, 28));
        rowLayout->addWidget(icon, 0, Qt::AlignVCenter);

        auto *textCol = new QVBoxLayout;
        textCol->setContentsMargins(0, 0, 0, 0);
        textCol->setSpacing(1);
        auto *name = new QLabel(entry.title, row);
        name->setObjectName(QStringLiteral("suitePluginRowName"));
        textCol->addWidget(name);
        auto *desc = new QLabel(entry.desc, row);
        desc->setObjectName(QStringLiteral("suitePluginRowDesc"));
        desc->setWordWrap(true);
        textCol->addWidget(desc);
        rowLayout->addLayout(textCol, 1);

        // 描述按列表可用宽度自动换行，条目高度随行数自适应（侧栏最宽 320px，
        // 扣除边距、图标与「···」后文字区约 226px）。
        constexpr int kDescTextWidth = 226;
        QFont descFont = desc->font();
        descFont.setPixelSize(12);
        const int descHeight =
            QFontMetrics(descFont)
                .boundingRect(QRect(0, 0, kDescTextWidth, 10000),
                              Qt::TextWordWrap, entry.desc)
                .height();
        QFont nameFont = name->font();
        nameFont.setPixelSize(14);
        const int nameHeight = QFontMetrics(nameFont).height();
        item->setSizeHint(QSize(0, qMax(62, 12 + nameHeight + 1 + descHeight)));

        m_pluginList->setItemWidget(item, row);
    }

    m_selectedKey = previous;
    if (m_pluginList->count() > 0) {
        if (m_selectedKey.isEmpty())
            m_selectedKey =
                m_pluginList->item(0)->data(Qt::UserRole).toString();
        for (int i = 0; i < m_pluginList->count(); ++i) {
            if (m_pluginList->item(i)->data(Qt::UserRole).toString() ==
                m_selectedKey) {
                m_pluginList->setCurrentRow(i);
                break;
            }
        }
    } else {
        m_selectedKey.clear();
    }
    refreshPluginDetail();
}

void SuiteMainWindow::togglePluginEnabled(const QUuid &pluginId) {
    if (!m_pluginManager || pluginId.isNull())
        return;

    WPlugin *plugin = m_pluginManager->getPluginById(pluginId);
    if (!plugin)
        return;

    if (plugin->enabled()) {
        // 停用会立即卸载插件，界面不可用，因此先确认。
        const auto ret = QMessageBox::question(
            this, QStringLiteral("停用插件"),
            QStringLiteral("停用「%1」后将立即卸载它，相关界面也会关闭。确定停用？")
                .arg(plugin->name()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ret != QMessageBox::Yes)
            return;
        // 卸载后插件页面控件会被销毁，先把标签页与侧栏中的引用摘掉，
        // 避免切换标签时访问已释放的页面。
        QWidget *page = nullptr;
        const QList<Entry> entries = collectEntries();
        for (const Entry &entry : entries) {
            if (entry.pluginId == pluginId) {
                page = entry.page;
                break;
            }
        }
        if (page) {
            const int tabIndex = m_tabs ? m_tabs->indexOf(page) : -1;
            if (tabIndex > 0)
                m_tabs->removeTab(tabIndex);
            if (m_homeStack && m_homeStack->indexOf(page) >= 0)
                m_homeStack->removeWidget(page);
            m_sidebarPages.removeAll(page);
            if (m_activeSidebarPage == page)
                m_activeSidebarPage = nullptr;
        }
        m_pluginManager->setPluginEnabled(plugin, false);
    } else {
        const QStringList missing = m_pluginManager->missingDependencies(plugin);
        if (!missing.isEmpty()) {
            QMessageBox::warning(
                this, QStringLiteral("启用插件"),
                QStringLiteral("无法启用「%1」：缺少依赖 %2。")
                    .arg(plugin->name(), missing.join(QStringLiteral("、"))));
            return;
        }
        m_pluginManager->setPluginEnabled(plugin, true);
        m_pluginManager->loadPlugin(plugin);
        m_pluginManager->initPlugin(plugin);
    }

    // 页面服务随插件启用状态变化，重建磁贴与插件列表。
    rebuildPages();
    rebuildPluginManager();
}

void SuiteMainWindow::refreshPluginDetail() {
    if (!m_pluginName || !m_pluginActions || !m_pluginTabs)
        return;

    // 清空旧的行动行，保留末尾的 stretch。
    while (m_pluginActions->count() > 1) {
        QLayoutItem *item = m_pluginActions->takeAt(0);
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }

    Entry current;
    bool found = false;
    const QList<Entry> entries = collectManagerEntries();
    for (const Entry &entry : entries) {
        if (entry.key == m_selectedKey) {
            current = entry;
            found = true;
            break;
        }
    }

    if (!found) {
        m_pluginIcon->clear();
        m_pluginName->setText(QStringLiteral("未选择插件"));
        m_pluginMeta->clear();
        if (m_pluginInfo)
            m_pluginInfo->clear();
        m_pluginIntro->setMarkdown(QStringLiteral("尚未选择插件。"));
        if (m_refreshReadmeButton)
            m_refreshReadmeButton->setVisible(false);
        m_openDetachedButton->setEnabled(false);
        return;
    }

    // 图标只画一次：先清空，避免与占位字符叠加显示。
    m_pluginIcon->clear();
    if (!current.icon.isNull())
        m_pluginIcon->setPixmap(current.icon.pixmap(56, 56));
    m_pluginName->setText(current.title);
    m_pluginMeta->setText(current.desc.isEmpty()
                              ? QStringLiteral("暂无描述")
                              : current.desc);
    // 没有页面贡献（如已停用）时无法打开独立窗口。
    m_openDetachedButton->setEnabled(current.page != nullptr);

    // 作者 / 版本 / 状态 / 主页（主页仅插件提供时显示）。
    QStringList infoParts;
    if (!current.author.isEmpty())
        infoParts << QStringLiteral("作者 %1").arg(current.author.toHtmlEscaped());
    if (!current.version.isEmpty())
        infoParts << QStringLiteral("版本 %1").arg(current.version.toHtmlEscaped());
    infoParts << QStringLiteral("状态 %1")
                     .arg(current.enabled ? QStringLiteral("已启用")
                                          : QStringLiteral("已停用"));
    QString infoHtml = infoParts.join(QStringLiteral("　·　"));
    if (!current.homepage.isEmpty())
        infoHtml += QStringLiteral("<br/>主页：<a href=\"%1\">%2</a>")
                        .arg(current.homepage.toHtmlEscaped(),
                             current.homepage.toHtmlEscaped());
    m_pluginInfo->setText(infoHtml);

    // 介绍页：插件提供 README 本地路径或 GitHub 等外链，渲染由外壳负责。
    showReadme(current);

    // 管理页：插件标识。插件固定 UUID 由插件自身声明，本地 UUID 由框架在
    // 注册实例时分配（数据目录名即本地 UUID）。
    auto addUuidRow = [this](const QString &label, const QString &value) {
        auto *row = new QWidget;
        row->setObjectName(QStringLiteral("suiteManagerAction"));
        auto *lay = new QHBoxLayout(row);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(10);

        auto *name = new QLabel(label, row);
        name->setObjectName(QStringLiteral("suiteManagerActionName"));
        name->setFixedWidth(72);
        lay->addWidget(name, 0, Qt::AlignVCenter);

        auto *uuidLabel = new QLabel(
            value.isEmpty() ? QStringLiteral("—") : value, row);
        uuidLabel->setObjectName(QStringLiteral("suiteManagerUrl"));
        uuidLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        uuidLabel->setWordWrap(true);
        // Ignored 水平策略让标签可以被压到任意可用宽度并触发换行，
        // 否则长路径/长 URL 的最小宽度会把右侧按钮挤出视口。
        uuidLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        uuidLabel->setToolTip(uuidLabel->text());
        lay->addWidget(uuidLabel, 1, Qt::AlignVCenter);

        m_pluginActions->insertWidget(m_pluginActions->count() - 1, row);
    };
    addUuidRow(QStringLiteral("插件UUID"), current.uuid);
    addUuidRow(QStringLiteral("本地UUID"), current.localUuid);

    // 管理页：数据目录。只展示 data/data（插件业务数据）；日志、临时文件、
    // 配置与资源目录属于运行期数据，不参与导入导出。
    WPlugin *dataPlugin = (m_pluginManager && !current.pluginId.isNull())
                              ? m_pluginManager->getPluginById(current.pluginId)
                              : nullptr;
    const QString dataPath =
        dataPlugin ? dataPlugin->dataDir().absolutePath() : QString();

    auto *dataRow = new QWidget;
    dataRow->setObjectName(QStringLiteral("suiteManagerAction"));
    auto *dataLayout = new QHBoxLayout(dataRow);
    dataLayout->setContentsMargins(0, 0, 0, 0);
    dataLayout->setSpacing(10);

    auto *dataName = new QLabel(QStringLiteral("数据目录"), dataRow);
    dataName->setObjectName(QStringLiteral("suiteManagerActionName"));
    dataName->setFixedWidth(72);
    dataLayout->addWidget(dataName, 0, Qt::AlignVCenter);

    auto *dataLabel = new QLabel(
        dataPath.isEmpty() ? QStringLiteral("—")
                           : QDir::toNativeSeparators(dataPath),
        dataRow);
    dataLabel->setObjectName(QStringLiteral("suiteManagerUrl"));
    dataLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    dataLabel->setWordWrap(true);
    dataLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    dataLabel->setToolTip(dataLabel->text());
    dataLayout->addWidget(dataLabel, 1, Qt::AlignVCenter);

    auto *openDataButton = new QPushButton(QStringLiteral("打开"), dataRow);
    openDataButton->setObjectName(QStringLiteral("suiteManagerButton"));
    connect(openDataButton, &QPushButton::clicked, this,
            [this, dataPath]() {
                if (dataPath.isEmpty())
                    return;
                QDir().mkpath(dataPath);
                QDesktopServices::openUrl(QUrl::fromLocalFile(dataPath));
            });
    dataLayout->addWidget(openDataButton, 0, Qt::AlignVCenter);

    auto *importDataButton = new QPushButton(QStringLiteral("导入"), dataRow);
    importDataButton->setObjectName(QStringLiteral("suiteManagerButton"));
    connect(importDataButton, &QPushButton::clicked, this,
            [this, dataPath, title = current.title]() {
                importPluginData(dataPath, title);
            });
    dataLayout->addWidget(importDataButton, 0, Qt::AlignVCenter);

    auto *exportDataButton = new QPushButton(QStringLiteral("导出"), dataRow);
    exportDataButton->setObjectName(QStringLiteral("suiteManagerButton"));
    connect(exportDataButton, &QPushButton::clicked, this,
            [this, dataPath, title = current.title]() {
                exportPluginData(dataPath, title);
            });
    dataLayout->addWidget(exportDataButton, 0, Qt::AlignVCenter);

    // 没有插件实例（理论上不会发生）时无从定位数据目录，禁用整行操作。
    if (dataPath.isEmpty()) {
        openDataButton->setEnabled(false);
        importDataButton->setEnabled(false);
        exportDataButton->setEnabled(false);
    }

    m_pluginActions->insertWidget(m_pluginActions->count() - 1, dataRow);

    // 管理页：启用/停用。停用会立即卸载插件并关闭其界面，启用会立即
    // 重新加载并初始化，无需重启程序。
    if (m_pluginManager && !current.pluginId.isNull()) {
        auto *toggleRow = new QWidget;
        toggleRow->setObjectName(QStringLiteral("suiteManagerAction"));
        auto *toggleLayout = new QHBoxLayout(toggleRow);
        toggleLayout->setContentsMargins(0, 0, 0, 0);
        toggleLayout->setSpacing(10);

        auto *toggleName = new QLabel(QStringLiteral("启用"), toggleRow);
        toggleName->setObjectName(QStringLiteral("suiteManagerActionName"));
        toggleName->setFixedWidth(72);
        toggleLayout->addWidget(toggleName, 0, Qt::AlignVCenter);

        auto *toggleButton = new QPushButton(
            current.enabled ? QStringLiteral("停用插件")
                            : QStringLiteral("启用插件"),
            toggleRow);
        toggleButton->setObjectName(QStringLiteral("suiteManagerButton"));
        connect(toggleButton, &QPushButton::clicked, this,
                [this, id = current.pluginId]() { togglePluginEnabled(id); });
        // ClassSuite 是外壳主体，停用等同于卸载自身，外壳会随之失效。
        const bool isSuiteSelf =
            current.title.compare(QStringLiteral("ClassSuite"),
                                  Qt::CaseInsensitive) == 0;
        if (isSuiteSelf) {
            toggleButton->setEnabled(false);
            toggleButton->setToolTip(
                QStringLiteral("ClassSuite 主程序不能停用或卸载自身"));
        }
        toggleLayout->addWidget(toggleButton, 0, Qt::AlignVCenter);
        toggleLayout->addStretch(1);

        m_pluginActions->insertWidget(m_pluginActions->count() - 1,
                                      toggleRow);
    }

    // ClassSuite 自身的插件配置区：集中提供外部工具与磁贴显隐管理入口。
    if (current.title.compare(QStringLiteral("ClassSuite"),
                              Qt::CaseInsensitive) == 0) {
        auto *suiteRow = new QWidget;
        suiteRow->setObjectName(QStringLiteral("suiteManagerAction"));
        auto *suiteLayout = new QHBoxLayout(suiteRow);
        suiteLayout->setContentsMargins(0, 0, 0, 0);
        suiteLayout->setSpacing(10);

        auto *suiteName = new QLabel(QStringLiteral("扩展"), suiteRow);
        suiteName->setObjectName(QStringLiteral("suiteManagerActionName"));
        suiteName->setFixedWidth(72);
        suiteLayout->addWidget(suiteName, 0, Qt::AlignVCenter);

        auto *suiteHint = new QLabel(
            QStringLiteral("外部工具启动项与主界面磁贴的显示/隐藏"), suiteRow);
        suiteHint->setObjectName(QStringLiteral("suiteManagerUrl"));
        suiteLayout->addWidget(suiteHint, 1, Qt::AlignVCenter);

        auto *toolsButton =
            new QPushButton(QStringLiteral("管理外部工具"), suiteRow);
        toolsButton->setObjectName(QStringLiteral("suiteManagerButton"));
        connect(toolsButton, &QPushButton::clicked, this,
                &SuiteMainWindow::openExternalToolManager);
        suiteLayout->addWidget(toolsButton, 0, Qt::AlignVCenter);

        auto *tilesButton =
            new QPushButton(QStringLiteral("管理磁贴"), suiteRow);
        tilesButton->setObjectName(QStringLiteral("suiteManagerButton"));
        connect(tilesButton, &QPushButton::clicked, this,
                &SuiteMainWindow::openTileManagerDialog);
        suiteLayout->addWidget(tilesButton, 0, Qt::AlignVCenter);

        m_pluginActions->insertWidget(m_pluginActions->count() - 1, suiteRow);
    }

    // 管理页：每个行动对应一个 URL，可直接创建快捷方式。
    // 无页面贡献（如已停用）的插件没有可打开的界面，跳过这部分。
    auto addAction = [this, &current](const QString &action, const QUrl &url) {
        if (!url.isValid())
            return;
        auto *row = new QWidget;
        row->setObjectName(QStringLiteral("suiteManagerAction"));
        auto *lay = new QHBoxLayout(row);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(10);

        auto *name = new QLabel(action, row);
        name->setObjectName(QStringLiteral("suiteManagerActionName"));
        name->setFixedWidth(72);
        lay->addWidget(name, 0, Qt::AlignVCenter);

        auto *urlLabel = new QLabel(url.toString(), row);
        urlLabel->setObjectName(QStringLiteral("suiteManagerUrl"));
        urlLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        urlLabel->setWordWrap(true);
        urlLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        urlLabel->setToolTip(url.toString());
        lay->addWidget(urlLabel, 1, Qt::AlignVCenter);

        auto *button = new QPushButton(QStringLiteral("创建快捷方式"), row);
        button->setObjectName(QStringLiteral("suiteManagerButton"));
        // 快捷方式名称使用插件自己的中文标题；动作名附加在其后（如「抽签 - 小窗」），
        // 「独立窗口」直接沿用插件标题。图标沿用插件自身图标，key 作为 .ico 缓存名。
        QString shortcutName = current.title.trimmed();
        if (!action.isEmpty() && action != QStringLiteral("独立窗口"))
            shortcutName = shortcutName.isEmpty()
                               ? action
                               : shortcutName + QStringLiteral(" - ") + action;
        connect(button, &QPushButton::clicked, this,
                [this, url, shortcutName, icon = current.icon,
                 key = current.key]() {
                    createShortcutFor(url, shortcutName, icon, key);
                });
        lay->addWidget(button, 0, Qt::AlignVCenter);

        m_pluginActions->insertWidget(m_pluginActions->count() - 1, row);
    };

    if (current.page) {
        QUrlQuery pageQuery;
        pageQuery.addQueryItem(QStringLiteral("key"), current.key);
        addAction(QStringLiteral("独立窗口"),
                  makeRouteUrl(QStringLiteral("page"), pageQuery));

        if (current.title.compare(QStringLiteral("抽签"), Qt::CaseInsensitive) == 0) {
            addAction(QStringLiteral("主窗口"),
                      makeRouteUrl(QStringLiteral("sortition")));
            QUrlQuery miniQuery;
            miniQuery.addQueryItem(QStringLiteral("mode"), QStringLiteral("mini"));
            addAction(QStringLiteral("小窗"),
                      makeRouteUrl(QStringLiteral("sortition"), miniQuery));
            QUrlQuery ballQuery;
            ballQuery.addQueryItem(QStringLiteral("mode"), QStringLiteral("ball"));
            addAction(QStringLiteral("悬浮球"),
                      makeRouteUrl(QStringLiteral("sortition"), ballQuery));
        }

        // 计时器：页面之外还有独立小窗入口，便于直接创建课堂快捷方式。
        if (current.key.compare(QStringLiteral("timer"),
                                Qt::CaseInsensitive) == 0 ||
            current.title.compare(QStringLiteral("计时器"),
                                  Qt::CaseInsensitive) == 0) {
            QUrlQuery miniQuery;
            miniQuery.addQueryItem(QStringLiteral("mode"), QStringLiteral("mini"));
            addAction(QStringLiteral("小窗"),
                      makeRouteUrl(QStringLiteral("timer"), miniQuery));
        }
    }
}

// ---- 磁贴显示/隐藏管理 ----
QString SuiteMainWindow::tileVisibilityPath() const {
    QString dir = m_dataDir;
    if (dir.isEmpty()) {
        dir = QDir(QStandardPaths::writableLocation(
                       QStandardPaths::AppDataLocation))
                  .filePath(QStringLiteral("ClassSuite"));
    }
    return QDir(dir).filePath(QStringLiteral("tile_visibility.json"));
}

void SuiteMainWindow::loadTileVisibility() {
    m_hiddenTiles.clear();
    QFile file(tileVisibilityPath());
    if (!file.open(QIODevice::ReadOnly))
        return;
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return;
    const QJsonObject obj = doc.object();
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        if (it.value().toBool())
            m_hiddenTiles.insert(it.key(), true);
    }
}

void SuiteMainWindow::saveTileVisibility() const {
    QJsonObject obj;
    for (auto it = m_hiddenTiles.constBegin(); it != m_hiddenTiles.constEnd();
         ++it) {
        if (it.value())
            obj.insert(it.key(), true);
    }
    const QString path = tileVisibilityPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning() << "Suite: failed to save tile visibility" << path;
        return;
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
}

bool SuiteMainWindow::isTileHidden(const QString &key) const {
    return m_hiddenTiles.value(key, false);
}

void SuiteMainWindow::setTileHidden(const QString &key, bool hidden) {
    if (key.isEmpty())
        return;
    if (hidden)
        m_hiddenTiles.insert(key, true);
    else
        m_hiddenTiles.remove(key);
    saveTileVisibility();
}

void SuiteMainWindow::openTileManagerDialog() {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("管理磁贴"));
    dialog.resize(580, 560);

    auto *root = new QVBoxLayout(&dialog);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(10);

    auto *hint = new QLabel(
        QStringLiteral("单击右侧按钮即可切换磁贴的显示/隐藏；隐藏的磁贴不再出现在"
                       "主界面，但仍可从插件管理或外部工具管理中打开。"),
        &dialog);
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto *scroll = new QScrollArea(&dialog);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget(scroll);
    auto *rows = new QVBoxLayout(content);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(8);

    struct TileItem {
        QString key;
        QString title;
        QString desc;
        QIcon icon;
    };
    QList<TileItem> items;
    const QList<Entry> entries = collectEntries();
    for (const Entry &entry : entries) {
        if (entry.sidebar)
            continue;
        items.append({entry.key, entry.title, entry.desc, entry.icon});
    }
    for (const ExternalTool &tool : std::as_const(m_externalTools)) {
        TileItem item;
        item.key = QStringLiteral("tool:") + tool.id;
        item.title = tool.name.trimmed();
        if (item.title.isEmpty())
            item.title = QFileInfo(tool.target.trimmed()).fileName();
        if (item.title.isEmpty())
            item.title = tool.target.trimmed();
        item.desc = tool.description.isEmpty()
                        ? QStringLiteral("外部工具")
                        : tool.description;
        item.icon = externalToolIcon(tool);
        items.append(item);
    }

    if (items.isEmpty()) {
        auto *empty = new QLabel(QStringLiteral("当前没有可管理的磁贴。"),
                                 content);
        empty->setAlignment(Qt::AlignCenter);
        rows->addWidget(empty);
    }

    for (const TileItem &item : items) {
        auto *row = new QFrame(content);
        row->setObjectName(QStringLiteral("suiteTileManageRow"));
        auto *lay = new QHBoxLayout(row);
        lay->setContentsMargins(10, 8, 10, 8);
        lay->setSpacing(10);

        auto *iconLabel = new QLabel(row);
        iconLabel->setFixedSize(32, 32);
        iconLabel->setAlignment(Qt::AlignCenter);
        if (!item.icon.isNull())
            iconLabel->setPixmap(item.icon.pixmap(32, 32));
        lay->addWidget(iconLabel, 0, Qt::AlignVCenter);

        auto *textCol = new QVBoxLayout;
        textCol->setContentsMargins(0, 0, 0, 0);
        textCol->setSpacing(1);
        auto *name = new QLabel(item.title, row);
        name->setObjectName(QStringLiteral("suitePluginRowName"));
        textCol->addWidget(name);
        if (!item.desc.isEmpty()) {
            auto *desc = new QLabel(item.desc, row);
            desc->setObjectName(QStringLiteral("suitePluginRowDesc"));
            desc->setWordWrap(true);
            textCol->addWidget(desc);
        }
        lay->addLayout(textCol, 1);

        auto *toggle = new QPushButton(row);
        toggle->setObjectName(QStringLiteral("suiteManagerButton"));
        toggle->setCheckable(true);
        const bool visible = !isTileHidden(item.key);
        toggle->setChecked(visible);
        auto updateToggleText = [toggle](bool shown) {
            toggle->setText(shown ? QStringLiteral("显示")
                                  : QStringLiteral("隐藏"));
            toggle->setToolTip(shown ? QStringLiteral("点击隐藏此磁贴")
                                     : QStringLiteral("点击显示此磁贴"));
        };
        updateToggleText(visible);
        // 单击立即切换并持久化，随后重建主界面磁贴。
        connect(toggle, &QPushButton::clicked, this,
                [this, key = item.key, updateToggleText](bool checked) {
                    setTileHidden(key, !checked);
                    updateToggleText(checked);
                    rebuildPages();
                });
        lay->addWidget(toggle, 0, Qt::AlignVCenter);

        rows->addWidget(row);
    }
    rows->addStretch(1);
    scroll->setWidget(content);
    root->addWidget(scroll, 1);

    auto *closeButton = new QPushButton(QStringLiteral("关闭"), &dialog);
    closeButton->setObjectName(QStringLiteral("suiteManagerButton"));
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    root->addWidget(closeButton, 0, Qt::AlignRight);

    dialog.exec();
}

// ---- 外部工具（文件 / 命令 / URL 启动器） ----
QString SuiteMainWindow::externalToolsPath() const {
    QString dir = m_dataDir;
    if (dir.isEmpty()) {
        dir = QDir(QStandardPaths::writableLocation(
                       QStandardPaths::AppDataLocation))
                  .filePath(QStringLiteral("ClassSuite"));
    }
    return QDir(dir).filePath(QStringLiteral("external_tools.json"));
}

QJsonObject
SuiteMainWindow::externalToolToJson(const ExternalTool &tool) const {
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), tool.id);
    obj.insert(QStringLiteral("name"), tool.name);
    obj.insert(QStringLiteral("description"), tool.description);
    obj.insert(QStringLiteral("target"), tool.target);
    obj.insert(QStringLiteral("arguments"), tool.arguments);
    obj.insert(QStringLiteral("workingDir"), tool.workingDir);
    obj.insert(QStringLiteral("showMode"), tool.showMode);
    obj.insert(QStringLiteral("iconPath"), tool.iconPath);
    obj.insert(QStringLiteral("homepage"), tool.homepage);
    QJsonArray urlTriggers;
    for (const QString &trigger : tool.urlTriggers) {
        if (!trigger.trimmed().isEmpty())
            urlTriggers.append(trigger.trimmed());
    }
    obj.insert(QStringLiteral("urlTriggers"), urlTriggers);
    obj.insert(QStringLiteral("triggerOnClick"), tool.triggerOnClick);
    obj.insert(QStringLiteral("confirmOnClick"), tool.confirmOnClick);
    obj.insert(QStringLiteral("triggerOnAutostart"), tool.triggerOnAutostart);
    obj.insert(QStringLiteral("triggerOnStartup"), tool.triggerOnStartup);
    return obj;
}

SuiteMainWindow::ExternalTool
SuiteMainWindow::externalToolFromJson(const QJsonObject &obj) const {
    ExternalTool tool;
    tool.id = obj.value(QStringLiteral("id")).toString().trimmed();
    if (tool.id.isEmpty())
        tool.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    tool.name = obj.value(QStringLiteral("name")).toString();
    tool.description = obj.value(QStringLiteral("description")).toString();
    tool.target = obj.value(QStringLiteral("target")).toString();
    tool.arguments = obj.value(QStringLiteral("arguments")).toString();
    tool.workingDir = obj.value(QStringLiteral("workingDir")).toString();
    const int showMode = obj.value(QStringLiteral("showMode")).toInt(1);
    tool.showMode = (showMode >= 0 && showMode <= 10) ? showMode : 1;
    tool.iconPath = obj.value(QStringLiteral("iconPath")).toString();
    tool.homepage = obj.value(QStringLiteral("homepage")).toString();
    const QJsonValue triggers = obj.value(QStringLiteral("urlTriggers"));
    if (triggers.isArray()) {
        for (const QJsonValue &value : triggers.toArray()) {
            const QString trigger = value.toString().trimmed();
            if (!trigger.isEmpty())
                tool.urlTriggers.append(trigger);
        }
    }
    tool.triggerOnClick =
        obj.value(QStringLiteral("triggerOnClick")).toBool(true);
    tool.confirmOnClick =
        obj.value(QStringLiteral("confirmOnClick")).toBool(false);
    tool.triggerOnAutostart =
        obj.value(QStringLiteral("triggerOnAutostart")).toBool(false);
    tool.triggerOnStartup =
        obj.value(QStringLiteral("triggerOnStartup")).toBool(false);
    return tool;
}

void SuiteMainWindow::loadExternalTools() {
    m_externalTools.clear();
    QFile file(externalToolsPath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return;
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isArray()) {
        qWarning() << "Suite: invalid external_tools.json";
        return;
    }
    QSet<QString> seen;
    for (const QJsonValue &value : doc.array()) {
        if (!value.isObject())
            continue;
        ExternalTool tool = externalToolFromJson(value.toObject());
        if (seen.contains(tool.id)) {
            tool.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        }
        seen.insert(tool.id);
        m_externalTools.append(tool);
    }
}

void SuiteMainWindow::saveExternalTools() const {
    QJsonArray array;
    for (const ExternalTool &tool : m_externalTools)
        array.append(externalToolToJson(tool));
    const QString path = externalToolsPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning() << "Suite: failed to save external tools" << path;
        return;
    }
    file.write(QJsonDocument(array).toJson(QJsonDocument::Indented));
}

QIcon SuiteMainWindow::externalToolIcon(const ExternalTool &tool) const {
    // 优先使用用户设置的自定义图标。
    const QString custom = tool.iconPath.trimmed();
    if (!custom.isEmpty()) {
        QIcon icon(custom);
        if (!icon.isNull())
            return icon;
    }
    // 目标是 EXE 且未设置自定义图标时，读取可执行文件自身图标。
    const QString target = tool.target.trimmed();
    const QFileInfo info(target);
    if (!target.isEmpty() && info.exists() && info.isFile() &&
        info.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) == 0) {
        QFileIconProvider provider;
        const QIcon icon = provider.icon(info);
        if (!icon.isNull())
            return icon;
    }
    return QIcon(QStringLiteral(":/suite/icons/plugins.svg"));
}

void SuiteMainWindow::launchExternalTool(const ExternalTool &tool) {
    const QString target = tool.target.trimmed();
    if (target.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("启动外部工具"),
                             QStringLiteral("该外部工具没有设置目标。"));
        return;
    }
    const QString args = tool.arguments.trimmed();
    const QString workDir = tool.workingDir.trimmed();

    // URL：交给系统默认浏览器打开。
    const QUrl targetUrl(target);
    const QString scheme = targetUrl.scheme().toLower();
    if (scheme == QStringLiteral("http") ||
        scheme == QStringLiteral("https")) {
        if (!QDesktopServices::openUrl(targetUrl)) {
            QMessageBox::warning(
                this, QStringLiteral("启动外部工具"),
                QStringLiteral("无法打开「%1」。").arg(tool.name.isEmpty()
                                                           ? target
                                                           : tool.name));
        }
        return;
    }

    // 目标为相对路径且在工作目录下真实存在时，先解析为绝对路径。
    QString effectiveTarget = target;
    if (!workDir.isEmpty() && QDir::isRelativePath(target)) {
        const QString candidate = QDir(workDir).filePath(target);
        if (QFileInfo::exists(candidate))
            effectiveTarget = candidate;
    }
    const QString lower = effectiveTarget.toLower();
    const QFileInfo targetInfo(effectiveTarget);
    const bool cmdOnly = lower == QStringLiteral("cmd") ||
                         lower == QStringLiteral("cmd.exe");
    const bool exeSuffix =
        lower.endsWith(QStringLiteral(".exe"));
    const bool shellTarget = targetInfo.exists() || exeSuffix;

    if (!cmdOnly && shellTarget) {
        // 可执行文件 / 已有文件：走 ShellExecuteEx，支持参数、工作目录与显示模式。
#ifdef Q_OS_WIN
        QString filePath = targetInfo.exists()
                               ? targetInfo.absoluteFilePath()
                               : effectiveTarget;
        const QString nativeDir = workDir.isEmpty()
                                      ? QString()
                                      : QDir::toNativeSeparators(workDir);
        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.lpVerb = L"open";
        sei.lpFile = reinterpret_cast<LPCWSTR>(filePath.utf16());
        sei.lpParameters =
            args.isEmpty() ? nullptr : reinterpret_cast<LPCWSTR>(args.utf16());
        sei.lpDirectory = nativeDir.isEmpty()
                              ? nullptr
                              : reinterpret_cast<LPCWSTR>(nativeDir.utf16());
        const int nShow =
            (tool.showMode >= 0 && tool.showMode <= 10) ? tool.showMode : 1;
        sei.nShow = nShow;
        if (!ShellExecuteExW(&sei)) {
            const unsigned long code = static_cast<unsigned long>(GetLastError());
            QMessageBox::warning(
                this, QStringLiteral("启动外部工具"),
                QStringLiteral("无法启动「%1」：\n%2\n系统错误码：%3")
                    .arg(tool.name.isEmpty() ? target : tool.name, filePath,
                         QString::number(code)));
            return;
        }
        if (sei.hProcess)
            CloseHandle(sei.hProcess);
#else
        if (!QProcess::startDetached(effectiveTarget,
                                     QProcess::splitCommand(args), workDir)) {
            QMessageBox::warning(
                this, QStringLiteral("启动外部工具"),
                QStringLiteral("无法启动「%1」。").arg(effectiveTarget));
        }
#endif
        return;
    }

    // 命令模式：cmd /c <command>，工作目录由 QProcess 指定。
    QString command;
    if (cmdOnly)
        command = args;
    else
        command = args.isEmpty()
                      ? effectiveTarget
                      : effectiveTarget + QLatin1Char(' ') + args;
    if (!QProcess::startDetached(QStringLiteral("cmd.exe"),
                                 QStringList() << QStringLiteral("/c")
                                               << command,
                                 workDir)) {
        QMessageBox::warning(
            this, QStringLiteral("启动外部工具"),
            QStringLiteral("无法执行命令「%1」。").arg(command));
    }
}

int SuiteMainWindow::matchExternalToolAction(const QUrl &url) const {
    const QString route = routeOf(url);
    if (route.isEmpty())
        return -1;
    const QUrlQuery incoming(url);
    for (int i = 0; i < m_externalTools.size(); ++i) {
        const ExternalTool &tool = m_externalTools.at(i);
        for (const QString &rawTrigger : tool.urlTriggers) {
            const QString action = rawTrigger.trimmed();
            if (action.isEmpty())
                continue;
            QUrl actionUrl;
            if (action.contains(QStringLiteral("://"))) {
                actionUrl = QUrl(action);
            } else {
                QString body = action;
                while (body.startsWith(QLatin1Char('/')))
                    body.remove(0, 1);
                actionUrl = QUrl(QStringLiteral("suiteaction://") + body);
            }
            if (!actionUrl.isValid())
                continue;
            const QString actionRoute =
                actionUrl.scheme().compare(QStringLiteral("suiteaction"),
                                           Qt::CaseInsensitive) == 0
                    ? actionUrl.host()
                    : routeOf(actionUrl);
            if (actionRoute.compare(route, Qt::CaseInsensitive) != 0)
                continue;
            const QUrlQuery actionQuery(actionUrl);
            bool matched = true;
            const auto items = actionQuery.queryItems(QUrl::FullyDecoded);
            for (const auto &kv : items) {
                if (incoming.queryItemValue(kv.first, QUrl::FullyDecoded) !=
                    kv.second) {
                    matched = false;
                    break;
                }
            }
            if (matched)
                return i;
        }
    }
    return -1;
}

void SuiteMainWindow::triggerExternalToolOnClick(const ExternalTool &tool) {
    if (tool.confirmOnClick) {
        QString label = tool.name.trimmed();
        if (label.isEmpty())
            label = tool.target.trimmed();
        const auto reply = QMessageBox::question(
            this, QStringLiteral("执行外部工具"),
            QStringLiteral("确定要执行外部工具「%1」吗？").arg(label),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (reply != QMessageBox::Yes)
            return;
    }
    launchExternalTool(tool);
}

void SuiteMainWindow::runStartupExternalTools() {
    for (const ExternalTool &tool : std::as_const(m_externalTools)) {
        const bool byStartup = tool.triggerOnStartup;
        const bool byAutostart = m_autostartLaunch && tool.triggerOnAutostart;
        if (byStartup || byAutostart)
            launchExternalTool(tool);
    }
}

bool SuiteMainWindow::runExternalToolDialog(ExternalTool &tool,
                                            QWidget *parent) {
    QDialog dialog(parent);
    dialog.setWindowTitle(tool.name.trimmed().isEmpty()
                              ? QStringLiteral("添加外部工具")
                              : QStringLiteral("编辑外部工具"));
    dialog.resize(660, 680);

    auto *root = new QVBoxLayout(&dialog);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(10);

    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(8);

    auto *nameEdit = new QLineEdit(tool.name, &dialog);
    nameEdit->setPlaceholderText(QStringLiteral("主界面磁贴与快捷方式使用的名称"));
    form->addRow(QStringLiteral("名称："), nameEdit);

    auto *descEdit = new QLineEdit(tool.description, &dialog);
    descEdit->setPlaceholderText(QStringLiteral("显示在磁贴名称下方的简短描述"));
    form->addRow(QStringLiteral("描述："), descEdit);

    auto *targetEdit = new QLineEdit(tool.target, &dialog);
    targetEdit->setPlaceholderText(
        QStringLiteral("文件路径 / 命令（如 cmd 或 dir） / http(s):// 网址"));
    auto *targetBrowse = new QPushButton(QStringLiteral("浏览…"), &dialog);
    auto *targetRow = new QHBoxLayout;
    targetRow->setContentsMargins(0, 0, 0, 0);
    targetRow->setSpacing(6);
    targetRow->addWidget(targetEdit, 1);
    targetRow->addWidget(targetBrowse, 0);
    connect(targetBrowse, &QPushButton::clicked, &dialog,
            [&dialog, targetEdit]() {
                const QString current = targetEdit->text().trimmed();
                const QString startDir =
                    QFileInfo::exists(current) ? current : QString();
                const QString path = QFileDialog::getOpenFileName(
                    &dialog, QStringLiteral("选择目标文件"), startDir,
                    QStringLiteral("所有文件 (*.*)"));
                if (!path.isEmpty())
                    targetEdit->setText(QDir::toNativeSeparators(path));
            });
    form->addRow(QStringLiteral("目标："), targetRow);

    auto *argsEdit = new QLineEdit(tool.arguments, &dialog);
    argsEdit->setPlaceholderText(
        QStringLiteral("传递给目标程序/命令的参数（可留空）"));
    form->addRow(QStringLiteral("参数："), argsEdit);

    auto *workEdit = new QLineEdit(tool.workingDir, &dialog);
    workEdit->setPlaceholderText(QStringLiteral("启动时的工作目录（可留空）"));
    auto *workBrowse = new QPushButton(QStringLiteral("浏览…"), &dialog);
    auto *workRow = new QHBoxLayout;
    workRow->setContentsMargins(0, 0, 0, 0);
    workRow->setSpacing(6);
    workRow->addWidget(workEdit, 1);
    workRow->addWidget(workBrowse, 0);
    connect(workBrowse, &QPushButton::clicked, &dialog,
            [&dialog, workEdit]() {
                const QString dir = QFileDialog::getExistingDirectory(
                    &dialog, QStringLiteral("选择工作目录"), workEdit->text());
                if (!dir.isEmpty())
                    workEdit->setText(QDir::toNativeSeparators(dir));
            });
    form->addRow(QStringLiteral("工作目录："), workRow);

    auto *modeCombo = new QComboBox(&dialog);
    modeCombo->addItem(QStringLiteral("隐藏 (SW_HIDE)"), 0);
    modeCombo->addItem(QStringLiteral("普通 (SW_NORMAL)"), 1);
    modeCombo->addItem(QStringLiteral("最小化 (SW_SHOWMINIMIZED)"), 2);
    modeCombo->addItem(QStringLiteral("最大化 (SW_SHOWMAXIMIZED)"), 3);
    modeCombo->addItem(QStringLiteral("显示但不激活 (SW_SHOWNOACTIVATE)"), 4);
    modeCombo->addItem(QStringLiteral("最小化但不激活 (SW_SHOWMINNOACTIVE)"), 7);
    modeCombo->addItem(QStringLiteral("不激活显示 (SW_SHOWNA)"), 8);
    modeCombo->addItem(QStringLiteral("按最近状态显示 (SW_SHOWDEFAULT)"), 10);
    int modeIndex = modeCombo->findData(tool.showMode);
    if (modeIndex < 0)
        modeIndex = modeCombo->findData(1);
    modeCombo->setCurrentIndex(modeIndex);
    form->addRow(QStringLiteral("显示模式："), modeCombo);

    auto *iconEdit = new QLineEdit(tool.iconPath, &dialog);
    iconEdit->setPlaceholderText(
        QStringLiteral("可选；留空时 EXE 自动读取图标，其余使用默认图标"));
    auto *iconBrowse = new QPushButton(QStringLiteral("浏览…"), &dialog);
    auto *iconRow = new QHBoxLayout;
    iconRow->setContentsMargins(0, 0, 0, 0);
    iconRow->setSpacing(6);
    iconRow->addWidget(iconEdit, 1);
    iconRow->addWidget(iconBrowse, 0);
    connect(iconBrowse, &QPushButton::clicked, &dialog,
            [&dialog, iconEdit]() {
                const QString path = QFileDialog::getOpenFileName(
                    &dialog, QStringLiteral("选择图标"), iconEdit->text(),
                    QStringLiteral(
                        "图标/图片 (*.ico *.png *.svg *.jpg *.jpeg *.bmp);;"
                        "所有文件 (*.*)"));
                if (!path.isEmpty())
                    iconEdit->setText(QDir::toNativeSeparators(path));
            });
    form->addRow(QStringLiteral("自定义图标："), iconRow);

    auto *homeEdit = new QLineEdit(tool.homepage, &dialog);
    homeEdit->setPlaceholderText(QStringLiteral("可选，例如 https://example.com"));
    form->addRow(QStringLiteral("主页："), homeEdit);

    // 触发器：可同时启用多个，但只对应下面这一个启动动作。
    auto *triggerWidget = new QWidget(&dialog);
    auto *triggerLayout = new QVBoxLayout(triggerWidget);
    triggerLayout->setContentsMargins(0, 0, 0, 0);
    triggerLayout->setSpacing(6);

    auto *urlTriggerCheck =
        new QCheckBox(QStringLiteral("URL 响应"), triggerWidget);
    urlTriggerCheck->setChecked(!tool.urlTriggers.isEmpty());
    urlTriggerCheck->setToolTip(QStringLiteral(
        "收到对应 URL 路由/查询参数时自动启动本工具；"
        "也可通过 tool?id=<id> 路由直接调用。"));
    triggerLayout->addWidget(urlTriggerCheck);
    auto *urlTriggerEdit = new QPlainTextEdit(triggerWidget);
    urlTriggerEdit->setPlaceholderText(
        QStringLiteral("每行一个触发路由，例如 my-tool 或 my-tool?mode=mini"));
    urlTriggerEdit->setPlainText(tool.urlTriggers.join(QLatin1Char('\n')));
    urlTriggerEdit->setMaximumHeight(74);
    urlTriggerEdit->setEnabled(urlTriggerCheck->isChecked());
    connect(urlTriggerCheck, &QCheckBox::toggled, urlTriggerEdit,
            &QWidget::setEnabled);
    triggerLayout->addWidget(urlTriggerEdit);

    auto *clickTriggerCheck =
        new QCheckBox(QStringLiteral("在主界面点击执行"), triggerWidget);
    clickTriggerCheck->setChecked(tool.triggerOnClick);
    clickTriggerCheck->setToolTip(
        QStringLiteral("勾选后该工具作为磁贴显示在主界面，点击时执行"));
    triggerLayout->addWidget(clickTriggerCheck);
    auto *confirmClickCheck =
        new QCheckBox(QStringLiteral("点击执行前弹出确认询问"), triggerWidget);
    confirmClickCheck->setChecked(tool.confirmOnClick);
    confirmClickCheck->setEnabled(clickTriggerCheck->isChecked());
    connect(clickTriggerCheck, &QCheckBox::toggled, confirmClickCheck,
            &QWidget::setEnabled);
    triggerLayout->addWidget(confirmClickCheck);

    auto *autostartTriggerCheck =
        new QCheckBox(QStringLiteral("开机自启时执行"), triggerWidget);
    autostartTriggerCheck->setChecked(tool.triggerOnAutostart);
    autostartTriggerCheck->setToolTip(
        QStringLiteral("仅当程序由登录时的自启动任务拉起时执行"));
    triggerLayout->addWidget(autostartTriggerCheck);

    auto *startupTriggerCheck =
        new QCheckBox(QStringLiteral("软件启动时执行"), triggerWidget);
    startupTriggerCheck->setChecked(tool.triggerOnStartup);
    startupTriggerCheck->setToolTip(QStringLiteral("每次程序启动时执行"));
    triggerLayout->addWidget(startupTriggerCheck);

    form->addRow(QStringLiteral("触发器："), triggerWidget);

    root->addLayout(form);

    auto *notes = new QLabel(
        QStringLiteral("提示：目标为 http/https 网址时用浏览器打开；为已存在的文件/"
                       "EXE 时以 ShellExecute 启动；否则按 CMD 命令执行。"),
        &dialog);
    notes->setWordWrap(true);
    root->addWidget(notes);

    auto *buttonRow = new QHBoxLayout;
    buttonRow->addStretch(1);
    auto *cancelButton = new QPushButton(QStringLiteral("取消"), &dialog);
    auto *okButton = new QPushButton(QStringLiteral("确定"), &dialog);
    okButton->setDefault(true);
    buttonRow->addWidget(cancelButton);
    buttonRow->addWidget(okButton);
    root->addLayout(buttonRow);

    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(okButton, &QPushButton::clicked, &dialog, [&dialog, targetEdit]() {
        if (targetEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dialog, QStringLiteral("外部工具"),
                                 QStringLiteral(
                                     "请填写目标（文件路径、命令或 URL）。"));
            return;
        }
        dialog.accept();
    });

    if (dialog.exec() != QDialog::Accepted)
        return false;

    tool.target = targetEdit->text().trimmed();
    tool.name = nameEdit->text().trimmed();
    if (tool.name.isEmpty()) {
        const QUrl url(tool.target);
        const QString scheme = url.scheme().toLower();
        if ((scheme == QStringLiteral("http") ||
             scheme == QStringLiteral("https")) &&
            !url.host().isEmpty()) {
            tool.name = url.host();
        } else {
            tool.name = QFileInfo(tool.target).fileName();
            if (tool.name.isEmpty())
                tool.name = tool.target;
        }
    }
    tool.description = descEdit->text().trimmed();
    tool.arguments = argsEdit->text();
    tool.workingDir = workEdit->text().trimmed();
    tool.showMode = modeCombo->currentData().toInt();
    tool.iconPath = iconEdit->text().trimmed();
    tool.homepage = homeEdit->text().trimmed();
    tool.urlTriggers.clear();
    if (urlTriggerCheck->isChecked()) {
        const QStringList lines = urlTriggerEdit->toPlainText().split(
            QRegularExpression(QStringLiteral("[\\r\\n]")));
        for (const QString &line : lines) {
            const QString trigger = line.trimmed();
            if (!trigger.isEmpty() && !tool.urlTriggers.contains(trigger))
                tool.urlTriggers.append(trigger);
        }
    }
    tool.triggerOnClick = clickTriggerCheck->isChecked();
    tool.confirmOnClick = clickTriggerCheck->isChecked() &&
                          confirmClickCheck->isChecked();
    tool.triggerOnAutostart = autostartTriggerCheck->isChecked();
    tool.triggerOnStartup = startupTriggerCheck->isChecked();
    if (tool.id.trimmed().isEmpty())
        tool.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return true;
}

void SuiteMainWindow::createExternalToolShortcut(const ExternalTool &tool) {
    if (tool.id.trimmed().isEmpty())
        return;
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("id"), tool.id.trimmed());
    QString name = tool.name.trimmed();
    if (name.isEmpty()) {
        name = QFileInfo(tool.target.trimmed()).fileName();
        if (name.isEmpty())
            name = tool.target.trimmed();
    }
    createShortcutFor(makeRouteUrl(QStringLiteral("tool"), query), name,
                      externalToolIcon(tool),
                      QStringLiteral("tool_") + tool.id.trimmed());
}

void SuiteMainWindow::openExternalToolManager() {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("外部工具管理"));
    dialog.resize(900, 580);

    auto *root = new QVBoxLayout(&dialog);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(10);

    auto *hint = new QLabel(
        QStringLiteral("外部工具会作为磁贴显示在主界面；可启动任意文件、CMD 命令或"
                       " URL，并支持导入/导出 JSON 与创建快捷方式。"),
        &dialog);
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto *table = new QTableWidget(&dialog);
    table->setColumnCount(4);
    table->setHorizontalHeaderLabels(
        {QStringLiteral("名称"), QStringLiteral("目标"),
         QStringLiteral("显示模式"), QStringLiteral("触发器")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setSectionResizeMode(0,
                                                    QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(
        2, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(
        3, QHeaderView::ResizeToContents);
    root->addWidget(table, 1);

    auto triggerSummary = [](const ExternalTool &tool) {
        QStringList parts;
        if (!tool.urlTriggers.isEmpty())
            parts << QStringLiteral("URL 响应（%1）").arg(tool.urlTriggers.size());
        if (tool.triggerOnClick)
            parts << (tool.confirmOnClick ? QStringLiteral("点击（询问）")
                                          : QStringLiteral("点击"));
        if (tool.triggerOnAutostart)
            parts << QStringLiteral("开机自启");
        if (tool.triggerOnStartup)
            parts << QStringLiteral("软件启动");
        return parts.join(QStringLiteral("、"));
    };

    auto refreshTable = [this, table, triggerSummary]() {
        table->setRowCount(m_externalTools.size());
        for (int i = 0; i < m_externalTools.size(); ++i) {
            const ExternalTool &tool = m_externalTools.at(i);
            QString displayName = tool.name.trimmed();
            if (displayName.isEmpty())
                displayName = QFileInfo(tool.target.trimmed()).fileName();
            if (displayName.isEmpty())
                displayName = tool.target.trimmed();
            auto *nameItem = new QTableWidgetItem(displayName);
            nameItem->setIcon(externalToolIcon(tool));
            nameItem->setData(Qt::UserRole, tool.id);
            table->setItem(i, 0, nameItem);
            QString targetDisplay = tool.target.trimmed();
            if (!tool.arguments.trimmed().isEmpty()) {
                targetDisplay += QLatin1Char(' ') + tool.arguments.trimmed();
            }
            table->setItem(i, 1, new QTableWidgetItem(targetDisplay));
            table->setItem(
                i, 2, new QTableWidgetItem(showModeLabel(tool.showMode)));
            table->setItem(i, 3,
                           new QTableWidgetItem(triggerSummary(tool)));
        }
        if (table->rowCount() > 0 && table->currentRow() < 0)
            table->selectRow(0);
    };

    auto selectedIndex = [table]() -> int {
        const QModelIndexList selected = table->selectionModel()
                                             ? table->selectionModel()
                                                   ->selectedRows()
                                             : QModelIndexList();
        if (selected.isEmpty())
            return table->currentRow();
        return selected.first().row();
    };

    auto *buttonRow = new QHBoxLayout;
    buttonRow->setSpacing(8);

    auto *addButton = new QPushButton(QStringLiteral("添加"), &dialog);
    auto *editButton = new QPushButton(QStringLiteral("编辑"), &dialog);
    auto *deleteButton = new QPushButton(QStringLiteral("删除"), &dialog);
    auto *importButton = new QPushButton(QStringLiteral("导入"), &dialog);
    auto *exportButton = new QPushButton(QStringLiteral("导出"), &dialog);
    auto *shortcutButton =
        new QPushButton(QStringLiteral("创建快捷方式"), &dialog);
    for (QPushButton *b : {addButton, editButton, deleteButton, importButton,
                           exportButton, shortcutButton}) {
        b->setObjectName(QStringLiteral("suiteManagerButton"));
        buttonRow->addWidget(b);
    }
    buttonRow->addStretch(1);
    auto *closeButton = new QPushButton(QStringLiteral("关闭"), &dialog);
    closeButton->setObjectName(QStringLiteral("suiteManagerButton"));
    buttonRow->addWidget(closeButton);
    root->addLayout(buttonRow);

    connect(addButton, &QPushButton::clicked, &dialog,
            [this, refreshTable]() {
                ExternalTool tool;
                tool.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                tool.showMode = 1;
                if (!runExternalToolDialog(tool, this))
                    return;
                m_externalTools.append(tool);
                saveExternalTools();
                rebuildPages();
                refreshTable();
            });
    connect(editButton, &QPushButton::clicked, &dialog,
            [this, selectedIndex, refreshTable]() {
                const int row = selectedIndex();
                if (row < 0 || row >= m_externalTools.size())
                    return;
                ExternalTool updated = m_externalTools.at(row);
                if (!runExternalToolDialog(updated, this))
                    return;
                m_externalTools[row] = updated;
                saveExternalTools();
                rebuildPages();
                refreshTable();
            });
    connect(table, &QTableWidget::cellDoubleClicked, &dialog,
            [editButton](int, int) { editButton->click(); });
    connect(deleteButton, &QPushButton::clicked, &dialog,
            [this, selectedIndex, refreshTable]() {
                const int row = selectedIndex();
                if (row < 0 || row >= m_externalTools.size())
                    return;
                const ExternalTool &tool = m_externalTools.at(row);
                const QString label = tool.name.trimmed().isEmpty()
                                          ? tool.target.trimmed()
                                          : tool.name.trimmed();
                if (QMessageBox::question(
                        this, QStringLiteral("删除外部工具"),
                        QStringLiteral("确定删除外部工具「%1」？").arg(label),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) !=
                    QMessageBox::Yes) {
                    return;
                }
                m_externalTools.removeAt(row);
                saveExternalTools();
                rebuildPages();
                refreshTable();
            });
    connect(importButton, &QPushButton::clicked, &dialog,
            [this, refreshTable]() {
                importExternalTools();
                refreshTable();
            });
    connect(exportButton, &QPushButton::clicked, &dialog,
            [this]() { exportExternalTools(); });
    connect(shortcutButton, &QPushButton::clicked, &dialog,
            [this, selectedIndex]() {
                const int row = selectedIndex();
                if (row < 0 || row >= m_externalTools.size())
                    return;
                createExternalToolShortcut(m_externalTools.at(row));
            });
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);

    refreshTable();
    dialog.exec();
}

void SuiteMainWindow::importExternalTools() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入外部工具"), QString(),
        QStringLiteral("JSON 文件 (*.json);;所有文件 (*.*)"));
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(
            this, QStringLiteral("导入外部工具"),
            QStringLiteral("无法读取文件：\n%1")
                .arg(QDir::toNativeSeparators(path)));
        return;
    }
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isArray()) {
        QMessageBox::warning(
            this, QStringLiteral("导入外部工具"),
            QStringLiteral("文件不是有效的外部工具 JSON 数组。"));
        return;
    }
    QList<ExternalTool> imported;
    QSet<QString> seen;
    for (const QJsonValue &value : doc.array()) {
        if (!value.isObject())
            continue;
        ExternalTool tool = externalToolFromJson(value.toObject());
        if (seen.contains(tool.id))
            tool.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        seen.insert(tool.id);
        imported.append(tool);
    }
    if (QMessageBox::question(
            this, QStringLiteral("导入外部工具"),
            QStringLiteral("导入将覆盖现有 %1 个外部工具，共导入 %2 个，确定继续？")
                .arg(m_externalTools.size())
                .arg(imported.size()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) !=
        QMessageBox::Yes) {
        return;
    }
    m_externalTools = imported;
    saveExternalTools();
    rebuildPages();
    QMessageBox::information(
        this, QStringLiteral("导入外部工具"),
        QStringLiteral("已导入 %1 个外部工具。").arg(imported.size()));
}

void SuiteMainWindow::exportExternalTools() {
    const QString defaultName =
        QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) +
        QStringLiteral("/external-tools.json");
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出外部工具"), defaultName,
        QStringLiteral("JSON 文件 (*.json)"));
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().compare(QStringLiteral("json"),
                                         Qt::CaseInsensitive) != 0)
        path += QStringLiteral(".json");

    QJsonArray array;
    for (const ExternalTool &tool : m_externalTools)
        array.append(externalToolToJson(tool));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(
            this, QStringLiteral("导出外部工具"),
            QStringLiteral("无法写入文件：\n%1")
                .arg(QDir::toNativeSeparators(path)));
        return;
    }
    file.write(QJsonDocument(array).toJson(QJsonDocument::Indented));
    file.close();
    QMessageBox::information(
        this, QStringLiteral("导出外部工具"),
        QStringLiteral("已导出 %1 个外部工具到：\n%2")
            .arg(QString::number(m_externalTools.size()),
                 QDir::toNativeSeparators(path)));
}

QUrl SuiteMainWindow::makeRouteUrl(const QString &route,
                                   const QUrlQuery &query) const {
    if (route.trimmed().isEmpty())
        return QUrl();

    QString scheme;
    if (WE::inst() && WE::inst()->getWEClass()) {
        if (auto *urlScheme = WE::inst()->getWEClass()->urlScheme())
            scheme = urlScheme->preferredScheme();
    }

    QUrl url;
    if (!scheme.isEmpty()) {
        url = QUrl(scheme + QStringLiteral("://") + route.trimmed());
    } else if (WE::inst() && WE::inst()->getWEClass()) {
        if (auto *server = WE::inst()->getWEClass()->localServer())
            url = QUrl(QStringLiteral("http://127.0.0.1:%1/%2")
                           .arg(server->port())
                           .arg(route.trimmed()));
    }
    if (url.isValid() && !query.isEmpty())
        url.setQuery(query);
    return url;
}

namespace {

// 文件名安全化：只保留字母数字与 -/_，其余替换成下划线。
QString safeFileStem(const QString &text) {
    QString safe;
    safe.reserve(text.size());
    for (const QChar ch : text) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('-') ||
            ch == QLatin1Char('_'))
            safe.append(ch);
        else
            safe.append(QLatin1Char('_'));
    }
    return safe.isEmpty() ? QStringLiteral("icon") : safe;
}

// 把 QIcon 写成单帧 ICO（PNG 压缩，Windows Vista 及以上支持）。
// 不依赖 Qt 是否随包发布 ICO 写入插件；失败时返回空串，由调用方回退到
// 可执行文件自身图标。
QString writeShortcutIcon(const QString &dirPath, const QIcon &icon,
                          const QString &stem) {
    if (dirPath.isEmpty() || icon.isNull())
        return QString();

    // 明确要求 1 倍缩放，避免高分屏下拿到 512 等超出 ICO 目录项表达范围的位图。
    QPixmap pixmap = icon.pixmap(QSize(256, 256), 1.0);
    if (pixmap.isNull())
        return QString();
    QImage image = pixmap.toImage();
    if (image.isNull())
        return QString();
    if (image.width() > 256 || image.height() > 256)
        image = image.scaled(256, 256, Qt::KeepAspectRatio,
                             Qt::SmoothTransformation);

    QByteArray png;
    QBuffer buffer(&png);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG"))
        return QString();
    buffer.close();

    // ICO 目录项中 0 表示 256 像素，其余按实际边长填写。
    const quint8 widthByte =
        image.width() >= 256 ? quint8(0) : quint8(image.width());
    const quint8 heightByte =
        image.height() >= 256 ? quint8(0) : quint8(image.height());

    QByteArray ico;
    QDataStream out(&ico, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out << quint16(0) << quint16(1) << quint16(1); // ICONDIR：图标类型、数量
    out << widthByte << heightByte << quint8(0) << quint8(0); // 尺寸、无调色板
    out << quint16(1) << quint16(32);            // 色彩平面、位深
    out << quint32(static_cast<quint32>(png.size()))
        << quint32(22);                          // PNG 数据长度、数据偏移
    out.writeRawData(png.constData(), static_cast<int>(png.size()));

    QDir().mkpath(dirPath);
    const QString path =
        QDir(dirPath).filePath(safeFileStem(stem) + QStringLiteral(".ico"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return QString();
    file.write(ico);
    file.close();
    return QFileInfo(path).absoluteFilePath();
}

// ---- 插件数据目录（data/data）导入导出 ----
// 只打包/还原插件业务数据目录本身，其同级的 config、logs、temp、resource
// 都属于运行期数据，不进入备份，避免把日志与临时文件带到另一台机器上。

// 把 @p dirPath 下的文件按相对 @p root 的路径递归写入压缩包。
bool addDataDirectoryToZip(QZipWriter &writer, const QDir &root,
                           const QString &dirPath, QString *error) {
    const QFileInfoList entries = QDir(dirPath).entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo &info : entries) {
        if (info.isDir()) {
            // 空目录也写入条目，导入后目录结构保持一致。
            writer.addDirectory(
                root.relativeFilePath(info.absoluteFilePath()) + QLatin1Char('/'));
            if (!addDataDirectoryToZip(writer, root, info.absoluteFilePath(),
                                       error))
                return false;
            continue;
        }
        QFile file(info.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            if (error)
                *error = QStringLiteral("无法读取「%1」。")
                             .arg(info.absoluteFilePath());
            return false;
        }
        writer.addFile(root.relativeFilePath(info.absoluteFilePath()),
                       file.readAll());
        file.close();
    }
    return true;
}

// 把 @p dataPath 的内容打包到 @p zipFile；失败时删除残缺的压缩包。
bool archiveDataDirectory(const QString &dataPath, const QString &zipFile,
                          QString *error) {
    QZipWriter writer(zipFile);
    if (writer.status() != QZipWriter::NoError) {
        if (error)
            *error = QStringLiteral("无法写入「%1」。").arg(zipFile);
        return false;
    }
    writer.setCompressionPolicy(QZipWriter::AutoCompress);
    if (!addDataDirectoryToZip(writer, QDir(dataPath), dataPath, error)) {
        writer.close();
        QFile::remove(zipFile);
        return false;
    }
    writer.close();
    if (writer.status() != QZipWriter::NoError) {
        if (error)
            *error = QStringLiteral("压缩包「%1」写入不完整。").arg(zipFile);
        QFile::remove(zipFile);
        return false;
    }
    return true;
}

// 压缩包内的条目是否落在目标目录内（拒绝绝对路径与 .. 越界）。
bool isSafeArchivePath(const QString &path) {
    const QString cleaned = QDir::cleanPath(path);
    return !cleaned.isEmpty() && !QDir::isAbsolutePath(cleaned) &&
           cleaned != QStringLiteral("..") &&
           !cleaned.startsWith(QStringLiteral("../"));
}

// 把 @p zipFile 解压到 @p dataPath，同名文件覆盖。
bool extractDataArchive(const QString &zipFile, const QString &dataPath,
                        QString *error) {
    QZipReader reader(zipFile);
    if (!reader.isReadable()) {
        if (error)
            *error = QStringLiteral("无法读取「%1」。").arg(zipFile);
        return false;
    }

    const QDir target(dataPath);
    for (const QZipReader::FileInfo &entry : reader.fileInfoList()) {
        if (entry.isSymLink)
            continue; // 永不重建链接，它可能指向任意位置。
        const QString relative = QDir::cleanPath(entry.filePath);
        if (!isSafeArchivePath(relative)) {
            if (error)
                *error = QStringLiteral("「%1」超出了数据目录范围。")
                             .arg(entry.filePath);
            reader.close();
            return false;
        }
        const QString outPath = target.filePath(relative);
        if (entry.isDir) {
            QDir().mkpath(outPath);
            continue;
        }
        const QString parent = QFileInfo(outPath).absolutePath();
        if (!QDir().mkpath(parent)) {
            if (error)
                *error = QStringLiteral("无法创建目录「%1」。").arg(parent);
            reader.close();
            return false;
        }
        QFile out(outPath);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (error)
                *error = QStringLiteral("无法写入「%1」。").arg(outPath);
            reader.close();
            return false;
        }
        out.write(reader.fileData(entry.filePath));
        out.close();
    }
    reader.close();
    return true;
}

// 把 GitHub 仓库/文件页地址转换为可拉取的原始 Markdown 候选地址，回退顺序与
// 「工具市场」一致：raw.githubusercontent.com 优先，cdn.jsdelivr.net 兜底。
// 支持：
//   https://github.com/<owner>/<repo>            → .../HEAD/README.md
//   https://github.com/<owner>/<repo>/blob/<ref>/<path> → .../<ref>/<path>
QList<QUrl> githubReadmeUrls(const QUrl &input) {
    QUrl url = input;
    if (url.host().compare(QStringLiteral("github.com"), Qt::CaseInsensitive) !=
        0)
        return {url};

    const QStringList parts = url.path().split(QLatin1Char('/'),
                                               Qt::SkipEmptyParts);
    if (parts.size() < 2)
        return {url};

    const QString owner = parts.at(0);
    const QString repo = parts.at(1);
    QString ref;
    QString path;
    if (parts.size() == 2) {
        ref = QStringLiteral("HEAD");
        path = QStringLiteral("README.md");
    } else if (parts.size() > 4 && parts.at(2) == QStringLiteral("blob")) {
        ref = parts.at(3);
        path = parts.mid(4).join(QLatin1Char('/'));
    } else {
        return {url};
    }

    QUrl raw = url;
    raw.setHost(QStringLiteral("raw.githubusercontent.com"));
    raw.setPath(QStringLiteral("/%1/%2/%3/%4").arg(owner, repo, ref, path));

    QUrl cdn = url;
    cdn.setScheme(QStringLiteral("https"));
    cdn.setHost(QStringLiteral("cdn.jsdelivr.net"));
    cdn.setPath(
        QStringLiteral("/gh/%1/%2@%3/%4").arg(owner, repo, ref, path));

    return {raw, cdn};
}

// 解析介绍页来源：优先插件声明的 readme（本地路径或外链），
// 没有时回退到插件主页中的 GitHub 地址；GitHub 地址展开为多个候选。
QList<QUrl> resolveReadmeSources(const QString &readme,
                                 const QString &homepage) {
    QUrl url(readme);
    const QString scheme = url.scheme().toLower();
    if (scheme != QStringLiteral("http") && scheme != QStringLiteral("https")) {
        const QUrl home(homepage);
        const QString homeScheme = home.scheme().toLower();
        if (homeScheme == QStringLiteral("http") ||
            homeScheme == QStringLiteral("https"))
            url = home;
    }
    if (url.host().compare(QStringLiteral("github.com"), Qt::CaseInsensitive) ==
        0)
        return githubReadmeUrls(url);
    return {url};
}

} // namespace

QString SuiteMainWindow::readmeCachePath(const QString &key) const {
    if (m_readmeCacheDir.isEmpty())
        return QString();
    QString safe;
    safe.reserve(key.size());
    for (const QChar ch : key) {
        safe.append((ch.isLetterOrNumber() || ch == QLatin1Char('-') ||
                     ch == QLatin1Char('_'))
                        ? ch
                        : QLatin1Char('_'));
    }
    if (safe.isEmpty())
        safe = QStringLiteral("readme");
    return QDir(m_readmeCacheDir).filePath(safe + QStringLiteral(".md"));
}

void SuiteMainWindow::setReadmeSource(const QString &text) {
    if (!m_readmeSourceLabel)
        return;
    m_readmeSourceLabel->setText(text);
    m_readmeSourceLabel->setVisible(!text.isEmpty());
}

void SuiteMainWindow::showReadme(const Entry &entry) {
    const QList<QUrl> urls = resolveReadmeSources(entry.readme, entry.homepage);
    const QUrl url = urls.isEmpty() ? QUrl() : urls.first();
    const QString scheme = url.scheme().toLower();
    const bool external = scheme == QStringLiteral("http") ||
                          scheme == QStringLiteral("https");
    // 「刷新」只对外链 README 有意义，插件自带的本地 README 不需要。
    if (m_refreshReadmeButton)
        m_refreshReadmeButton->setVisible(external);
    if (!external)
        setReadmeSource(QString());

    if (!external) {
        QString markdown;
        if (!entry.readme.isEmpty()) {
            QFile file(entry.readme);
            if (file.open(QIODevice::ReadOnly | QIODevice::Text))
                markdown = QString::fromUtf8(file.readAll());
        }
        if (markdown.trimmed().isEmpty())
            m_pluginIntro->clear();
        else
            m_pluginIntro->setMarkdown(markdown);
        return;
    }

    // 外链 README：优先使用本地缓存，只有手动点击「刷新」才会重新拉取。
    const QString cache = readmeCachePath(entry.key);
    if (!cache.isEmpty()) {
        QFile cached(cache);
        if (cached.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString markdown = QString::fromUtf8(cached.readAll());
            if (!markdown.trimmed().isEmpty()) {
                const QFileInfo info(cache);
                setReadmeSource(
                    QStringLiteral("本地缓存 · %1（点「刷新」重新拉取）")
                        .arg(info.lastModified().toString(
                            QStringLiteral("yyyy-MM-dd HH:mm"))));
                m_pluginIntro->setMarkdown(markdown);
                return;
            }
        }
    }
    setReadmeSource(QStringLiteral("正在实时拉取…"));
    m_pluginIntro->setPlainText(QStringLiteral("正在获取插件介绍…"));
    fetchReadme(entry.key, urls);
}

void SuiteMainWindow::fetchReadme(const QString &key, const QList<QUrl> &urls) {
    if (m_readmeReplies.contains(key) || urls.isEmpty())
        return;
    if (!m_network)
        m_network = new QNetworkAccessManager(this);
    requestReadme(key, urls, 0);
}

void SuiteMainWindow::requestReadme(const QString &key,
                                    const QList<QUrl> &urls, int index) {
    if (index < 0 || index >= urls.size())
        return;

    QNetworkRequest request(urls.at(index));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_network->get(request);
    m_readmeReplies.insert(key, reply);

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, key, urls, index]() {
                m_readmeReplies.remove(key);
                const QByteArray data = reply->readAll();
                const QString error = reply->errorString();
                if (reply->error() == QNetworkReply::NoError &&
                    !data.trimmed().isEmpty()) {
                    // 缓存到 ClassSuite 数据目录，后续显示直接读缓存。
                    const QString cache = readmeCachePath(key);
                    if (!cache.isEmpty()) {
                        QFile file(cache);
                        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
                            file.write(data);
                    }
                    if (key == m_selectedKey) {
                        if (m_pluginIntro)
                            m_pluginIntro->setMarkdown(QString::fromUtf8(data));
                        setReadmeSource(
                            QStringLiteral("实时拉取 · %1")
                                .arg(QDateTime::currentDateTime().toString(
                                    QStringLiteral("yyyy-MM-dd HH:mm"))));
                    }
                    reply->deleteLater();
                    return;
                }
                reply->deleteLater();
                // 主地址失败时回退到下一个候选（jsDelivr），全部失败再提示。
                if (index + 1 < urls.size()) {
                    requestReadme(key, urls, index + 1);
                    return;
                }
                if (key == m_selectedKey) {
                    if (m_pluginIntro)
                        m_pluginIntro->setPlainText(
                            QStringLiteral("获取插件介绍失败：%1").arg(error));
                    setReadmeSource(QStringLiteral("实时拉取失败"));
                }
            });
}

QString SuiteMainWindow::currentAutoStartMode() const {
    if (!m_config)
        return QString();
    return m_config->value(QStringLiteral("AutoStart/Mode")).toString();
}

void SuiteMainWindow::openSettingsPage() {
    if (!m_tabs)
        return;

    // 自启状态以任务计划程序里的真实任务为准：任务被外部删除、重建或指向别的
    // 程序（含自定义任务名）时，打开设置页前先刷新，避免显示上次保存的值。
    if (m_config)
        we::config::WCoreSettings::syncAutoStart(m_config);
    // 记下打开设置页时的自启模式与样式：保存时只有它们发生变化才需要处理。
    m_lastAutoStartMode = currentAutoStartMode();
    if (m_config)
        m_lastStyleValues = m_config->valueMap(we::Consts::Config::Style);

    // 惰性创建内嵌设置页：把框架的 WConfigWidget 作为普通控件放进内容堆栈，
    // 未点击「设置」磁贴前不创建。
    if (!m_settingsWidget) {
        if (!m_config) {
            qWarning() << "Suite: global WConfig unavailable, settings skipped";
            return;
        }
        m_settingsWidget = new we::config::WConfigWidget(m_config, m_tabs);
        m_settingsWidget->setWindowFlags(Qt::Widget);
        // 保存后立刻重新应用样式（设置里可能改了 Style 段），与 LightWidget 一致。
        connect(m_settingsWidget, &QDialog::accepted, m_settingsWidget, [this] {
            if (!m_config)
                return;
            // 「开机自启」只在模式真的变了时才写入 Windows 任务计划程序：每次
            // 保存都调用 schtasks 既慢，管理员模式还会反复触发 UAC。失败时
            // WECore 会提示并把配置回退到任务的实际状态，这里重新记录。
            if (currentAutoStartMode() != m_lastAutoStartMode) {
                we::config::WCoreSettings::applyAutoStart(m_config, this);
                m_lastAutoStartMode = currentAutoStartMode();
            }
            const QVariantMap styleValues =
                m_config->valueMap(we::Consts::Config::Style);
            if (styleValues != m_lastStyleValues) {
                if (auto *style = we::style::WStyle::active())
                    style->applyFromValues(styleValues);
                m_lastStyleValues = styleValues;
            }

            // 实例协议号与别名立即生效；失败时说明原因并回退到当前有效值。
            auto *app = we::WE::inst();
            auto *urlScheme =
                (app && app->getWEClass()) ? app->getWEClass()->urlScheme()
                                           : nullptr;
            if (!urlScheme)
                return;

            QStringList errors;
            // 协议号是自定义配置类型：value() 返回的是编辑器值（纯数字），
            // 只有文档序列化结果才是 "we-12345"，因此这里读存储形态。
            const QVariantMap storedValues =
                m_config->document()->toVariant().toMap();
            // 基础配置位于 Config::Basic 子目录。
            const QString schemePath = we::config::WCoreSettings::path(
                we::Consts::Config::UrlScheme);
            const QString aliasPath = we::config::WCoreSettings::path(
                we::Consts::Config::CustomUrlScheme);
            const QString schemeValue =
                storedValues.value(schemePath).toString().trimmed();
            if (!schemeValue.isEmpty() &&
                schemeValue.compare(urlScheme->instanceScheme(),
                                    Qt::CaseInsensitive) != 0) {
                QString error;
                if (!urlScheme->setInstanceScheme(schemeValue, &error))
                    errors << error;
            }

            const QString aliasValue =
                storedValues.value(aliasPath).toString().trimmed();
            if (aliasValue.compare(urlScheme->customScheme(),
                                   Qt::CaseInsensitive) != 0) {
                QString error;
                if (!urlScheme->setCustomScheme(aliasValue, &error))
                    errors << error;
            }

            if (!errors.isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("URL 协议"),
                                     errors.join(QStringLiteral("\n")));
                // 不把不可用的值留在配置里。自定义类型 setValue() 接收编辑器值，
                // 所以这里回写数字而不是 "we-12345"。
                QString currentScheme = urlScheme->instanceScheme();
                if (currentScheme.startsWith(QStringLiteral("we-"),
                                             Qt::CaseInsensitive))
                    currentScheme = currentScheme.mid(3);
                m_config->setValue(schemePath, currentScheme.toInt());
                m_config->setValue(aliasPath, urlScheme->customScheme());
                m_config->save();
            }
        });
        m_tabs->addTab(m_settingsWidget, QStringLiteral("设置"));
    }

    // 设置页可能已被关闭（从标签栏移除），此处按需重新挂回。
    int index = m_tabs->indexOf(m_settingsWidget);
    if (index < 0)
        index = m_tabs->addTab(m_settingsWidget, QStringLiteral("设置"));
    m_tabs->setCurrentIndex(index);
}

void SuiteMainWindow::openHelpPage() {
    if (!m_tabs || !m_homeStack || !m_sidebar)
        return;
    const int homeIndex = m_tabs->indexOf(m_home);
    if (homeIndex >= 0)
        m_tabs->setCurrentIndex(homeIndex);

    if (!m_helpPage) {
        auto *help = new WHelp(m_homeStack);
        help->addPage(QStringLiteral("关于简介"), QStringLiteral(R"(
            <h2>关于班集</h2>
            <p>班集是课堂工具的集中管理外壳：以磁贴方式启动各工具，并可管理插件、快捷方式与外部工具。</p>
            <h3>适用场景</h3>
            <ul>
              <li>一台电脑上整合多个课堂工具（投票、计时、排座、抽签、量化、名单等），统一入口启动。</li>
              <li>需要为常用工具页面或动作创建桌面/开始菜单快捷方式。</li>
              <li>需要把常用文件、命令或网址作为磁贴集中启动。</li>
            </ul>
            <h3>主要功能</h3>
            <ul>
              <li>主界面磁贴启动工具；磁贴右上「···」进入插件管理。</li>
              <li>管理磁贴显示/隐藏、管理外部工具与触发器、创建快捷方式。</li>
              <li>插件启用/停用、介绍与本地数据管理。</li>
              <li>框架设置：开机自启、URL 协议、界面风格、缩放、语言与字体等。</li>
            </ul>
        )"));
        help->addPage(QStringLiteral("快速入门"), QStringLiteral(R"(
            <h2>快速入门</h2>
            <p>第一次使用建议按下面的顺序操作：</p>
            <ol>
              <li><b>打开工具</b>：在主界面点击工具磁贴即可打开对应插件；点击磁贴右上角「···」可进入插件管理，查看介绍、启用或停用插件，并管理插件数据的导入导出与本地 UUID。</li>
              <li><b>整理主界面</b>：点击「管理磁贴」选择要显示或隐藏的工具磁贴，单击即可切换并自动保存。</li>
              <li><b>添加外部工具</b>：点击「管理外部工具」，添加任意文件、CMD 命令或 URL 作为启动项，可设置参数、工作目录、显示模式、名称、自定义图标、描述与主页。</li>
              <li><b>创建快捷方式</b>：为插件页面或工具动作创建快捷方式，按需选择 <code>.lnk</code> 或 <code>.url</code> 格式（<code>.url</code> 可选 port 或 custom，port 方式必须在程序运行时才可用）。</li>
              <li><b>调整设置</b>：在底部「设置」页配置开机自启、URL 协议、界面风格（Fluent / Windows 11 / Sky / Cloud / Custom QSS 等）、缩放、语言与字体等框架选项。</li>
            </ol>
        )"));
        help->addPage(QStringLiteral("功能详解"), QStringLiteral(R"(
            <h2>功能详解</h2>
            <h3>外部工具触发器</h3>
            <p>每个外部工具只有一个启动动作，但可以同时启用多个触发器：</p>
            <ul>
              <li><b>URL 响应</b>：每行一个触发路由/查询参数，收到对应 URL 时自动启动。</li>
              <li><b>在主界面点击执行</b>：勾选后作为磁贴显示在主界面；可再勾选「点击执行前弹出确认询问」。</li>
              <li><b>开机自启时执行</b>：仅当程序由登录时的自启动任务（命令行带 <code>--autostart</code>）拉起时执行。</li>
              <li><b>软件启动时执行</b>：每次程序启动时执行。</li>
            </ul>
            <h3>快捷方式格式</h3>
            <ul>
              <li><b>.lnk</b>：Windows 快捷方式，直接启动程序并传入对应路由参数。</li>
              <li><b>.url - port</b>：通过本地 HTTP 端口打开，<b>必须在程序运行时才可用</b>。</li>
              <li><b>.url - custom</b>：通过 <code>classsuite://</code> 自定义协议打开，程序未运行时由系统拉起。</li>
            </ul>
            <h3>其他</h3>
            <p>「重启」按钮可重新启动班集。主界面与插件详情中的更多信息以界面提示为准。</p>
        )"));
        m_helpPage = help;
        m_homeStack->addWidget(m_helpPage);
    }
    m_homeStack->setCurrentWidget(m_helpPage);
    m_activeSidebarPage = nullptr;
    m_sidebar->setCurrentIndex(2 + m_sidebarPages.size());
}

void SuiteMainWindow::closeTab(int index) {
    if (!m_tabs || index <= 0 || index >= m_tabs->count())
        return; // 索引 0 是主界面，不可关闭

    // 只移除不销毁：工具页归插件所有，删掉会让插件持有悬空指针；设置页保留实例，
    // 下次从导航栏底部「设置」入口直接挂回（其 hide/show 会触发数据重载，避免过时）。
    m_tabs->removeTab(index);
}

bool SuiteMainWindow::handlesUrl(const QUrl &url) const {
    const QString route = routeOf(url);
    if (route.isEmpty() ||
        route.compare(QStringLiteral("suite"), Qt::CaseInsensitive) == 0 ||
        route.compare(QStringLiteral("page"), Qt::CaseInsensitive) == 0 ||
        route.compare(QStringLiteral("sortition"), Qt::CaseInsensitive) == 0 ||
        route.compare(QStringLiteral("tool"), Qt::CaseInsensitive) == 0)
        return true;
    // 外部工具绑定的内部路由/URL 触发串也由外壳处理。
    return matchExternalToolAction(url) >= 0;
}

void SuiteMainWindow::showFromUrl(const QUrl &url) {
    const QString route = routeOf(url);
    const QUrlQuery query(url);

    // 页面型插件独立窗口：只显示该页面的独立窗口，不弹主窗口。
    if (route.compare(QStringLiteral("page"), Qt::CaseInsensitive) == 0) {
        QString key = query.queryItemValue(QStringLiteral("key"));
        if (key.isEmpty())
            key = url.path().section(QLatin1Char('/'), 2, 2);
        openPageDetached(key);
        return;
    }

    // Sortition：主窗口形态由外壳以独立页面窗口呈现（外壳存在时 Sortition
    // 不是主控件，其主窗口内容区已交给外壳）；小窗/悬浮球由 Sortition 自己处理。
    if (route.compare(QStringLiteral("sortition"), Qt::CaseInsensitive) == 0) {
        const QString mode =
            query.queryItemValue(QStringLiteral("mode")).trimmed().toLower();
        if (mode.isEmpty() || mode == QStringLiteral("main"))
            openPageDetached(QStringLiteral("抽签"));
        return;
    }

    // 外部工具：tool?id=<id> 按 id 启动；未指定或找不到时回落到显示主窗口。
    if (route.compare(QStringLiteral("tool"), Qt::CaseInsensitive) == 0) {
        QString id = query.queryItemValue(QStringLiteral("id")).trimmed();
        if (id.isEmpty())
            id = url.path().section(QLatin1Char('/'), 2, 2).trimmed();
        if (!id.isEmpty()) {
            for (const ExternalTool &tool : std::as_const(m_externalTools)) {
                if (tool.id.compare(id, Qt::CaseInsensitive) == 0) {
                    launchExternalTool(tool);
                    return;
                }
            }
        }
    } else {
        // 外部工具绑定的路由/URL 触发串：匹配时启动对应工具。
        const int boundTool = matchExternalToolAction(url);
        if (boundTool >= 0 && boundTool < m_externalTools.size()) {
            launchExternalTool(m_externalTools.at(boundTool));
            return;
        }
    }

    if (isMinimized())
        showNormal();
    else
        show();
    raise();
    activateWindow();

    // 目标名：空或 suite → 只显示主窗口；query 中带 key/page 时切到对应页面。
    if (route.isEmpty() ||
        route.compare(QStringLiteral("suite"), Qt::CaseInsensitive) == 0) {
        QString key = query.queryItemValue(QStringLiteral("key"));
        if (key.isEmpty())
            key = query.queryItemValue(QStringLiteral("page"));
        if (!key.isEmpty()) {
            const QList<Entry> entries = collectEntries();
            for (const Entry &entry : entries) {
                if (entry.key.compare(key, Qt::CaseInsensitive) == 0) {
                    openPage(entry);
                    return;
                }
            }
            for (const Entry &entry : entries) {
                if (entry.title.compare(key, Qt::CaseInsensitive) == 0) {
                    openPage(entry);
                    return;
                }
            }
        }
        return;
    }
}

void SuiteMainWindow::setCloseToTray(bool enabled) { m_closeToTray = enabled; }

void SuiteMainWindow::closeEvent(QCloseEvent *event) {
    // 有托盘时关闭只隐藏，程序继续在托盘中运行；退出由托盘菜单触发。
    if (m_closeToTray) {
        event->ignore();
        hide();
        return;
    }
    QMainWindow::closeEvent(event);
}

void SuiteMainWindow::restartApplication() {
    auto *app = we::WE::inst();
    auto *widgetManager = (app && app->getWEClass())
                              ? app->getWEClass()->widgetManager()
                              : nullptr;
    if (!widgetManager) {
        QMessageBox::warning(this, QStringLiteral("重启"),
                             QStringLiteral("当前宿主不支持重启。"));
        return;
    }
    // 重启会关闭所有工具页，先询问用户，避免误触丢失未保存的修改。
    const auto ret = QMessageBox::question(
        this, QStringLiteral("重启"),
        QStringLiteral("确定要重启班集吗？未保存的修改将会丢失。"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes)
        return;
    // 由宿主（src/main.cpp）负责释放单实例锁并拉起新进程，避免 QLockFile /
    // 本地服务名仍被占用而导致第二次启动被当作重复实例直接退出。
    WEvent event(QStringLiteral("we.application.restart"));
    widgetManager->publish(event);
}

void SuiteMainWindow::createShortcut() {
    createShortcutFor(makeRouteUrl(QStringLiteral("suite")), QString(),
                      windowIcon(), QStringLiteral("classsuite"));
}

void SuiteMainWindow::createShortcutFor(const QUrl &url,
                                        const QString &suggestedName,
                                        const QIcon &icon,
                                        const QString &iconKey) {
    if (!url.isValid()) {
        QMessageBox::warning(this, QStringLiteral("创建快捷方式"),
                             QStringLiteral("当前实例没有可用的 URL 入口。"));
        return;
    }

    // 准备 .url 的两种目标地址：port（本地 HTTP）与 custom（自定义协议）。
    auto *weInst = WE::inst();
    auto *urlScheme = (weInst && weInst->getWEClass())
                          ? weInst->getWEClass()->urlScheme()
                          : nullptr;
    auto *localServer = (weInst && weInst->getWEClass())
                            ? weInst->getWEClass()->localServer()
                            : nullptr;
    const QString customScheme =
        urlScheme ? urlScheme->customScheme() : QString();

    // 从当前路由 URL 提取路由名（自定义协议放在 host，HTTP 放在 path）。
    QString route = url.host();
    if (route.isEmpty()) {
        route = url.path();
        while (route.startsWith(QLatin1Char('/')))
            route.remove(0, 1);
    }
    QUrl portUrl;
    if (localServer && localServer->port() > 0 && !route.isEmpty()) {
        portUrl = QUrl(QStringLiteral("http://127.0.0.1:%1/%2")
                           .arg(localServer->port())
                           .arg(route));
        if (!url.query().isEmpty())
            portUrl.setQuery(url.query(QUrl::FullyEncoded), QUrl::StrictMode);
    }
    QUrl customUrl;
    if (!customScheme.isEmpty() && !route.isEmpty()) {
        customUrl = QUrl(customScheme + QStringLiteral("://") + route);
        if (!url.query().isEmpty())
            customUrl.setQuery(url.query(QUrl::FullyEncoded), QUrl::StrictMode);
    }

    // 一个窗口直接展示三种方式：.lnk、.url(port)、.url(custom)。
    QDialog typeDialog(this);
    typeDialog.setWindowTitle(QStringLiteral("创建快捷方式"));
    auto *typeLayout = new QVBoxLayout(&typeDialog);
    typeLayout->setContentsMargins(18, 16, 18, 16);
    typeLayout->setSpacing(8);
    typeLayout->addWidget(new QLabel(QStringLiteral("请选择快捷方式类型："),
                                     &typeDialog));

    auto *lnkRadio = new QRadioButton(
        QStringLiteral(".lnk（Windows 快捷方式）"), &typeDialog);
    lnkRadio->setToolTip(
        QStringLiteral("直接启动程序并传入对应路由参数"));
    typeLayout->addWidget(lnkRadio);
    auto *lnkHint = new QLabel(
        QStringLiteral("直接启动程序并传入对应路由参数"), &typeDialog);
    lnkHint->setStyleSheet(QStringLiteral("color:#6B7280;"));
    lnkHint->setContentsMargins(22, 0, 0, 6);
    typeLayout->addWidget(lnkHint);

    auto *portRow = new QHBoxLayout;
    auto *portRadio = new QRadioButton(
        QStringLiteral(".url - port（本地 HTTP 端口）"), &typeDialog);
    auto *portHint = new QLabel(
        QStringLiteral("必须在程序运行时才可用"), &typeDialog);
    portHint->setStyleSheet(QStringLiteral("color:#B45309;"));
    const QString portTip =
        QStringLiteral("通过 http://127.0.0.1:端口/ 打开，必须在程序运行时才可用");
    portRadio->setToolTip(portTip);
    portHint->setToolTip(portTip);
    portRadio->setEnabled(portUrl.isValid());
    portRow->addWidget(portRadio);
    portRow->addWidget(portHint);
    portRow->addStretch(1);
    typeLayout->addLayout(portRow);
    if (portUrl.isValid()) {
        auto *detail = new QLabel(portUrl.toString(), &typeDialog);
        detail->setStyleSheet(QStringLiteral("color:#6B7280;"));
        detail->setContentsMargins(22, 0, 0, 6);
        detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
        typeLayout->addWidget(detail);
    }

    auto *customRow = new QHBoxLayout;
    auto *customRadio = new QRadioButton(
        QStringLiteral(".url - custom（自定义协议）"), &typeDialog);
    customRadio->setToolTip(
        QStringLiteral("通过 %1:// 打开，程序未运行时由系统拉起")
            .arg(customScheme));
    customRadio->setEnabled(customUrl.isValid());
    customRow->addWidget(customRadio);
    customRow->addStretch(1);
    typeLayout->addLayout(customRow);
    if (customUrl.isValid()) {
        auto *detail = new QLabel(customUrl.toString(), &typeDialog);
        detail->setStyleSheet(QStringLiteral("color:#6B7280;"));
        detail->setContentsMargins(22, 0, 0, 6);
        detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
        typeLayout->addWidget(detail);
    }

    lnkRadio->setChecked(true);

    auto *choiceRow = new QHBoxLayout;
    choiceRow->addStretch(1);
    auto *cancelChoice = new QPushButton(QStringLiteral("取消"), &typeDialog);
    auto *okChoice = new QPushButton(QStringLiteral("确定"), &typeDialog);
    okChoice->setDefault(true);
    choiceRow->addWidget(cancelChoice);
    choiceRow->addWidget(okChoice);
    typeLayout->addLayout(choiceRow);
    connect(cancelChoice, &QPushButton::clicked, &typeDialog, &QDialog::reject);
    connect(okChoice, &QPushButton::clicked, &typeDialog, &QDialog::accept);
    if (typeDialog.exec() != QDialog::Accepted)
        return;

    const bool asUrl = portRadio->isChecked() || customRadio->isChecked();
    const QUrl finalUrl =
        portRadio->isChecked() ? portUrl
        : customRadio->isChecked() ? customUrl
                                   : url;

    // 快捷方式名称：动作快捷方式传入插件自己的中文名（可带动作后缀），
    // 不再加「班集 - 」前缀；仅根应用快捷方式（无建议名）使用程序名。
    const QString base = suggestedName.trimmed();
    const QString displayName =
        base.isEmpty() ? QStringLiteral("班集") : base;
    const QString suffix = asUrl ? QStringLiteral("url") : QStringLiteral("lnk");
    const QString defaultName =
        QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) +
        QLatin1Char('/') + displayName + QLatin1Char('.') + suffix;
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("创建快捷方式"), defaultName,
        asUrl ? QStringLiteral("Internet 快捷方式 (*.url)")
              : QStringLiteral("Windows 快捷方式 (*.lnk)"));
    if (path.isEmpty())
        return;
    QFileInfo pathInfo(path);
    if (pathInfo.suffix().compare(suffix, Qt::CaseInsensitive) != 0)
        pathInfo.setFile(path + QLatin1Char('.') + suffix);
    const QString finalPath = pathInfo.absoluteFilePath();

    // 图标：优先使用插件自己的图标，写到数据目录后由快捷方式引用。
    const QString iconDir =
        m_dataDir.isEmpty()
            ? QDir(QStandardPaths::writableLocation(
                       QStandardPaths::TempLocation))
                  .filePath(QStringLiteral("classsuite-shortcut-icons"))
            : QDir(m_dataDir).filePath(QStringLiteral("shortcut-icons"));
    const QString iconPath =
        writeShortcutIcon(iconDir, icon,
                          iconKey.isEmpty() ? suggestedName : iconKey);

    QString error;
    const bool ok =
        asUrl ? WShortcut::createInternetShortcut(finalPath, finalUrl, iconPath,
                                                  0, &error)
              : WShortcut::createUrlLink(finalPath, url, displayName, iconPath,
                                         0, &error);
    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("创建快捷方式"),
                             QStringLiteral("创建失败：%1").arg(error));
        return;
    }
    QMessageBox::information(
        this, QStringLiteral("创建快捷方式"),
        QStringLiteral("已创建快捷方式：\n%1").arg(finalPath));
}

void SuiteMainWindow::exportPluginData(const QString &dataPath,
                                       const QString &pluginName) {
    if (dataPath.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("导出数据"),
                             QStringLiteral("该插件没有可用的数据目录。"));
        return;
    }
    if (!QFileInfo(dataPath).isDir()) {
        QMessageBox::information(
            this, QStringLiteral("导出数据"),
            QStringLiteral("数据目录尚未创建：\n%1")
                .arg(QDir::toNativeSeparators(dataPath)));
        return;
    }

    const QString defaultName =
        QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) +
        QLatin1Char('/') + safeFileStem(pluginName) + QStringLiteral("-data.zip");
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出插件数据"), defaultName,
        QStringLiteral("Zip 压缩包 (*.zip)"));
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().compare(QStringLiteral("zip"),
                                         Qt::CaseInsensitive) != 0)
        path += QStringLiteral(".zip");

    QString error;
    if (!archiveDataDirectory(dataPath, path, &error)) {
        QMessageBox::warning(
            this, QStringLiteral("导出数据"),
            QStringLiteral("导出失败：%1").arg(error));
        return;
    }
    QMessageBox::information(
        this, QStringLiteral("导出数据"),
        QStringLiteral("数据已导出到：\n%1").arg(QDir::toNativeSeparators(path)));
}

void SuiteMainWindow::importPluginData(const QString &dataPath,
                                       const QString &pluginName) {
    if (dataPath.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("导入数据"),
                             QStringLiteral("该插件没有可用的数据目录。"));
        return;
    }

    const QString zipFile = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入插件数据"), QString(),
        QStringLiteral("Zip 压缩包 (*.zip)"));
    if (zipFile.isEmpty())
        return;

    const auto ret = QMessageBox::question(
        this, QStringLiteral("导入数据"),
        QStringLiteral("将把压缩包内容导入到「%1」的数据目录：\n%2\n\n"
                       "同名文件会被覆盖，确定继续？")
            .arg(pluginName, QDir::toNativeSeparators(dataPath)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes)
        return;

    if (!QDir().mkpath(dataPath)) {
        QMessageBox::warning(
            this, QStringLiteral("导入数据"),
            QStringLiteral("无法创建目录：\n%1")
                .arg(QDir::toNativeSeparators(dataPath)));
        return;
    }

    QString error;
    if (!extractDataArchive(zipFile, dataPath, &error)) {
        QMessageBox::warning(
            this, QStringLiteral("导入数据"),
            QStringLiteral("导入失败：%1").arg(error));
        return;
    }
    QMessageBox::information(this, QStringLiteral("导入数据"),
                             QStringLiteral("数据已导入。"));
}

