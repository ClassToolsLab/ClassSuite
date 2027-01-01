# ClassSuite 班集

ClassSuite 是面向中小学课堂的桌面软件合集：把教学常用的几个工具放进同一个窗口，随用随切，不必分别打开多个程序。安装后即可离线使用，数据保存在本机。

## 包含哪些工具

| 工具 | 能做什么 | 说明 |
| --- | --- | --- |
| [ClassPoints](https://github.com/ClassToolsLab/ClassPoints) | 课堂量化评分、加减分、成绩与记录统计 | 支持量化规则、模板与数据加密 |
| [QuickVote](https://github.com/ClassToolsLab/QuickVote) | 创建投票、收集选票、统计结果 | 支持单选/多选、匿名、截止时间 |
| [Timerly](https://github.com/ClassToolsLab/Timerly) | 计时器、倒计时、秒表、时钟 | 支持投屏与迷你窗口 |
| [PlainSeat](https://github.com/ClassToolsLab/PlainSeat) | 名单、分组、教室布局与换座 | 排座与换座方案管理 |
| [Sortition](https://github.com/ClassToolsLab/Sortition) | 抽取人员、抽取奖品、分份数 | 支持公平模式、权重与历史记录 |
| [UniRoster](https://github.com/ClassToolsLab/UniRoster) | 统一名单管理 | 一份名单在各工具间共享 |
| [OnDuty](https://github.com/ClassToolsLab/OnDuty) | 值日排班、值日名单与成员值日统计 | 支持多配置合并展示、日历分步编辑与独立名单 |
| [ClassroomToolsMarket](https://github.com/ClassToolsLab/ClassroomToolsMarket) | 浏览并获取更多课堂工具 | 需要联网，可选使用 |

## 与 ClassIsland 联动

安装 [SuiteIsland](https://github.com/ClassToolsLab/SuiteIsland) 插件后，可在 [ClassIsland](https://github.com/ClassIsland/ClassIsland) 中查看与 ClassSuite 的连接状态、重启 ClassSuite，并使用来自 ClassSuite 的联动内容。

## 主要特点

- **一个窗口，统一入口**：所有工具从左侧边栏切换，设置与帮助固定在侧边栏底部。
- **各工具独立**：每个工具拥有自己的数据与设置，某个工具出错或停用不影响其他工具。
- **统一外观**：语言、缩放、字体与主题跟随框架设置，切换后界面立即生效。
- **插件式加载**：工具以插件形式安装，可启用、停用，也可以单独更新。
- **本地优先**：除“课堂工具市场”外，日常使用不需要网络。

## 快速开始

1. 下载并解压发行包。
2. 首次启动会自动创建数据目录，并从默认设置开始。
3. 点击侧边栏底部的“设置”可修改全局与当前工具的设置。

## 许可证

ClassSuite 宿主程序及 ClassSuite 主界面插件（Suite）采用 Apache License 2.0 许可证，详情参见 [LICENSE](LICENSE) 文件。其余工具插件采用 LGPLv3 许可证。

第三方许可证：

- WECore: [Apache License 2.0](licenses/Apache-2.0.txt)
- WidgetExplorer: [Apache License 2.0](licenses/Apache-2.0.txt)
- Qt: [LGPLv3 许可证](licenses/LGPL-3.0.txt)、[GPLv3 许可证](licenses/GPL-3.0.txt)
- 字体采用 HarmonyOS_Sans_SC_Light: [HarmonyOS-Sans-LICENSE](src/fonts/HarmonyOS-Sans-LICENSE.txt)
