# DNote QML 全量 UI 重写架构方案

> 状态：已确认（2026-12-28）
>
> 基线分支：`cross`（`de132c9`，版本 `0.6.64`）
>
> 施工分支：`feat/qml-ui`（从 `cross` 切出）
>
> 关系分支：`note-ex` 冻结为 WebEngine 迁移参考，不合并进本方案
>
> 本轮目标：确定全量 QML 重写 UI 的边界、分层、关键接口、分期和验收门槛。

## 1. 目标与非目标

### 1.1 目标

1. **全部可见应用界面使用 QML**：便签窗口、编辑器外壳与编辑界面、边缘收纳胶囊、预览浮层、便签库、偏好设置/功能中心、回忆窗口、AI 结果浮窗、提醒浮层、Toast、位置选择/确认/导出等对话框最终都由 QML 承载。
2. **利用 QML 场景图能力实现 Widgets + QSS 做不到的视觉效果**：半透明/玻璃质感、模糊与阴影、渐变与高光、形变动画、转场编排、粒子/着色器效果等。
3. **业务核心保持一套 C++ 代码**：`src/model`、`src/controller`、`src/ai`、`src/memory`、`src/sync`、`src/update`、`src/util` 不重写；`src/platform` 只做窗口接口泛化和必要的平台适配。
4. **Linux X11 与 Windows 10/11 行为对齐**：透明无边框、跨虚拟桌面、跳过任务栏、置顶、非激活覆盖层、输入法、托盘与全局快捷键在两端可用；平台差异继续收敛在 `src/platform`。
5. **数据契约不变**：SQLite schema、便签 `contentHtml`/`layoutVersion`、附件目录、设置键名、AI 选择文件、云同步格式保持兼容，不在 UI 重写中改变存储格式。
6. **建立统一 QML 设计系统与组件库**：主题 token、基础组件、动效规范集中维护，后续窗口不再各自堆积样式。

### 1.2 非目标

- 不做 macOS 与 Linux Wayland 原生支持（沿用现有平台边界）。
- 不引入 Qt WebEngine/Chromium；`note-ex` 方案冻结，不与 QML 双栈并行作为主界面。
- 不重写 AI、记忆、云同步、联网更新业务逻辑。
- 不在本轮改变便签产品语义与交互流程；视觉和动效升级以对齐现有功能为前提。
- 托盘 SNI/DBusMenu、原生文件选择器、更新安装脚本等系统设施在过渡期保留 C++/Widgets 基础设施；可见的应用对话框与浮层最终迁到 QML。

## 2. 现状与关键约束

依据 `de132c9` 工作区只读统计：

| 现状 | 事实 | 对 QML 重写的影响 |
| --- | --- | --- |
| UI 规模 | `src/ui/` 41 个文件，约 17,526 行；`src/` 141 个文件，约 35,660 行 | 全量 UI 重写是 L4 架构级改造，必须分期并保留回退路径 |
| 核心编辑器 | `src/ui/NoteEditor.h:23`：`class NoteEditor : public QTextEdit`；`NoteEditor.cpp` 6,274 行 | QML 必须通过原生 `QQuickItem` 重建 QTextDocument 渲染与输入交互，不能直接用 QML `TextEdit` 替代 |
| 窗口集成 | `src/platform/WindowIntegration.h` 公开接口参数是 `QWidget*`；Linux `X11WindowIntegration.cpp`、Windows `Win32WindowIntegration.cpp` 依赖 QWidget::winId | 需新增/泛化 `QWindow*` 接口，在 `QQuickWindow` 上重新验证 EWMH/Win32 时序 |
| 业务依赖 Widgets | `NoteManager` 持有 `NoteWindow`、`DockRail`、`PreferencesWindow`、`LibraryWindow`、`RecallWindow`、`Toast` 等类型，并直接调用 `QMessageBox` / `QFileDialog` / `QInputDialog` | 需引入 shell/viewmodel 适配层和对话框服务，逐步解耦 controller 与具体 Widgets 类 |
| 测试耦合 | 15 个 ctest 中多个直接实例化 Widgets 类并操作 QWidget（`tst_editor`、`tst_transfer`、`tst_notemanager`、`tst_dock`、`tst_tray`） | Widgets UI 测试在替换时需迁移；核心非 UI 测试保持通过 |
| 平台环境 | Linux 本机 Qt 6.8、GCC 12.3、xcb/dxcb；已有 `qml6-module-qtquick-*` 运行时 | Phase 0 必须实测 QQuickWindow 透明/窗口状态/GPU 后端/CPU 内存 |

历史评估结论：纯 QML 无 Chromium 多进程，小工具本机参照 RSS 34–53 MB、PSS 8–23 MB；DNote 单窗迁 QML 预计与 Widgets 同量级（每窗约 +5–15 MB），适合把 QML 作为全量 UI 底座。此前 `note-ex` 已完成 WebEngine 迁移，本方案不继承该实现，仅保留其 TipTap/交互经验作冻结参考。

## 3. 架构与分层

### 3.1 依赖方向

```text
+------------------------------------------------------------------+
| src/qml  (QML 视图/组件/主题/动效)                                  |
|  - 只绑定类型化 C++ 属性、信号、Q_INVOKABLE；不访问数据库/文件/平台 API |
+------------------------------^-----------------------------------+
                               | typed properties / signals / invokables
+------------------------------v-----------------------------------+
| src/shell  (QML 运行时与适配层)                                     |
|  - QQuickWindow/QML Window 宿主、窗口工厂                             |
|  - Note/Dock/Library/Preferences/Recall/AI/Update/Cloud ViewModel  |
|  - QAbstractListModel、QmlDialogService（替代 QMessageBox 等）         |
+------------------------------^-----------------------------------+
                               |
+------------------------------v-----------------------------------+
| src/controller + src/model/ai/memory/sync/update/util              |
|  - 现有 C++ 业务核心，逐步去掉具体 Widgets 类型依赖                   |
+------------------------------^-----------------------------------+
                               |
+------------------------------v-----------------------------------+
| src/platform  (平台能力接口)                                        |
|  WindowIntegration(QWindow*) | GlobalHotkey | TrayBackend | ...     |
+------------------------------------------------------------------+
编译期选择 linux/X11 或 windows 后端
```

依赖规则：
- `src/qml` 不直接依赖 `platform/linux`、`platform/windows`、SQLite、文件路径或网络接口。
- `src/shell` 可以依赖现有 controller/model 与 platform 公开门面；不反向把 QML 类型暴露进业务核心。
- `src/model`、`ai`、`memory`、`sync`、`update` 不依赖 QtWidgets/QtQuick。
- 不允许通用 `invoke(cmd, args)` 桥接；每个窗口使用明确命名的方法、属性、信号和 DTO。
- 系统托盘 DBusMenu、原生文件对话框、更新安装器属于平台/系统设施，按平台保留在 C++ 层。

### 3.2 目录结构

```text
src/
  qml/
    theme/
      Theme.qml              # 颜色/字体/圆角/阴影/动效曲线 token 单例
    components/              # DNoteCard, IconButton, PillButton, Toast 等
    windows/
      NoteWindow.qml
      PreferencesWindow.qml
      LibraryWindow.qml
      RecallWindow.qml
      ...
    effects/                 # 可复用阴影/模糊/玻璃/过渡特效组件
  shell/
    QmlAppRuntime.*          # QQmlApplicationEngine、资源与类型注册
    NoteWindowHost.*         # QQuickWindow 生命周期与几何/置顶/跨桌面状态
    DockHost.* / OverlayHost.*
    NoteWindowModel.* / DockModel.* / LibraryModel.*
    PreferencesModel.* / RecallModel.* / AiPopupModel.* / UpdateModel.*
    QmlDialogService.*       # 确认/警告/文件选择/文本输入桥接
    ...
  platform/
    WindowIntegration.h      # 过渡期保留 QWidget 重载，新增 QWindow 重载
    linux/X11WindowIntegration.cpp
    windows/Win32WindowIntegration.cpp
  ui/                        # 旧 Widgets UI，过渡期保留，Phase 4 删除
resources/
  dnote.qrc                  # 既有字体/图标
  qml.qrc 或 qt_add_qml_module 资源
tests/
  tst_qml_*.cpp + QML smoke
```

QML 资源组织使用 Qt 6 `qt_add_qml_module`（目标 URI `DNote.Ui`，版本 1.0）统一注册 QML 文件和 C++ 类型，保留 `qmlcachegen` 编译优化和 Windows `windeployqt` QML 模块收集能力。

> 注：以上为全量完成后的目标目录与 URI（历史阶段记录）。Phase 0 当时落地在 `src/qml/Theme.qml`、`src/qml/ProbeWindow.qml`、`src/qml/components/GlassCard.qml`，临时模块 URI 为 `DNote.Phase0`；Phase 1 已整理为 `theme/windows` 分层与 `DNote.Ui`。当前目录中 `src/ui/` 已由 Phase 4B 删除，实际应用代码位于 `src/qml/`、`src/shell/`、`src/editor/`、`src/theme/`；`ProbeWindow.qml` 已于 Phase 4C 移至 `src/qml-probe/ProbeWindow.qml` 并归入独立模块 `DNote.Probe`，不进入 `DNote.Ui` 生产模块。

### 3.3 视图模型与桥接契约

每个界面通过专门的模型/桥接对象暴露数据与动作，避免把所有业务塞进 JS：

- `NoteWindowModel`：笔记 id、颜色/自定义色、`contentHtml`、标题提示、置顶、提醒状态、保存状态、收纳状态；动作 `save`、`store`、`collapse`、`hide`、`togglePinned`、`setReminder`、`clearReminder`、`requestDelete` 等；信号 `contentChanged`、`savedStateChanged`、`geometryChanged`。
- `DockModel`：边缘条集合（边、几何、可见性、标签列表）与悬浮预览数据；信号更新与动画事件。
- `LibraryModel`：文件夹树与便签列表 `QAbstractListModel`，`view`/`restore`/`delete` 双向动作。
- `PreferencesModel`：快捷键、字体、通用开关、AI/记忆/云同步/联网更新设置，异步操作状态与错误文本。
- `RecallModel` / `AiPopupModel`：请求输入、结果、取消、替换选区、复制。
- `QmlDialogService`：QML 对话框请求（确认/警告/输入/文件选择）与结果回调，替代控制器里直接弹窗。
- 编辑器相关：`NoteDocumentModel` 暴露文档内容、格式化状态、选区与编辑动作；`NoteEditorItem` 作为 QML 中的原生文本编辑 item。

### 3.4 主题与视觉体系

- 统一 token：便签四色/自定义色、纸张/文本/次文本透明度、圆角、阴影层数、间距、字号/行高、动效时长与曲线。
- 基础组件：卡片、玻璃胶囊、圆角按钮、图标按钮、圆角输入框、分段控件、列表行、Toast、菜单、对话框外壳。
- 高级特效：
  - `MultiEffect` 阴影/模糊/亮度/饱和度，用于卡片浮层、玻璃胶囊和背景模糊。
  - `ShaderEffect` 用于渐变高光、流光、玻璃折射等无法用 QSS 表达的视觉。
  - `QtQuick.Particles`、`Shape`、`PathAnimation` 用于轻量粒子、形状动画和转场。
  - 所有特效必须支持无 GPU/软件渲染回退并纳入性能门槛，避免为了视觉拖垮低配设备。

## 4. 编辑器方案（原生 QQuickItem + QTextDocument）

### 4.1 选型

采用**原生 QML：`QQuickItem` + `QTextDocument`/`QTextLayout` 自绘编辑器**。不选 QML 原生 `TextEdit`（富文本能力不足）和 WebEngine 内嵌 TipTap（避免重新引入 Chromium 包体与多进程内存，也不与冻结的 `note-ex` 路线并用）。

### 4.2 迁移策略

1. **文档核心与 Widget 交互解耦**：从 `NoteEditor` 抽出纯文档/格式/折叠/HTML 往返逻辑（不依赖 QWidget 事件），保留 `contentHtml` 契约和 `layoutVersion`。
2. **自定义 `QQuickItem`**：
   - 使用 `QTextDocument`/`QTextLayout` 绘制文本块、行内代码、列表、待办勾选框、引用、分隔线、图片附件。
   - 自行处理鼠标命中、选区、拖拽选择、图片/缩放手柄、滚动视口、剪贴板、拖放、快捷键、`QInputMethod` 预编辑与输入法提交。
   - 保持与现有 `NoteEditor` 一致的编辑语义：折叠待办、行内代码保护空格、Markdown 快捷输入、slash 菜单、查找高亮、选区 AI 工具条。
3. **验证优先级**：中文输入法（读入/预编辑/上屏）、长文滚动、按 Enter 视口保持、粘贴 Markdown/富文本、图片插入缩放、折叠待办、撤销重做、导出/复制 Markdown。
4. **测试迁移**：把 `tst_editor`、`tst_transfer` 以及 `SmokeTest` 中的编辑器部分迁移为 QML item 测试/离屏渲染测试；原 Widgets 测试在旧 UI 删除前保持通过。

## 5. 窗口与平台层改造

### 5.1 `Platform::Window` 泛化

- 目标公开接口改为 `QWindow*`：

```cpp
namespace Platform::Window {
void prepare(QWindow *window, Role role);
void scheduleRefresh(QWindow *window, Role role, bool pinned = false);
void setPinned(QWindow *window, bool pinned);
bool supports(Capability capability);
}
```

- 过渡期保留现有 `QWidget*` 重载（内部转同一个 WId 逻辑），保证旧 Widgets UI 与测试继续可用；Phase 4 删除旧 UI 后移除。（历史阶段安排；Phase 4B 已删除旧 UI 与 `QWidget*` 过渡重载。）
- Linux 后端继续复用 `X11Window` 的 EWMH 逻辑，`QWindow::winId()` 取得原生 XID；保留映射后 0ms/200ms 重发时序。
- Windows 后端对 QWindow 的原生 HWND 应用 `WS_EX_TOOLWINDOW`、`WS_EX_NOACTIVATE`、`HWND_TOPMOST`；不通过重建窗口切换置顶。

### 5.2 QQuickWindow 行为要点

- QML `Window` 设置 `flags: Qt.Window | Qt.FramelessWindowHint`，`color: "transparent"`，卡片阴影用 QML/Scene Graph 绘制而非 Widget 外边距占位。
- 便签窗口：跨虚拟桌面、跳过任务栏、非激活不抢焦点、置顶切换不重建原生窗口。
- 覆盖层/DockRail：透明、置顶、跳过任务栏、非激活/不抢焦点；现有 X11 覆盖层只做 EWMH 状态，QML 版需验证是否需要 `Qt::WindowTransparentForInput` 或命中区域控制，避免挡住桌面操作。
- 输入法：QML `TextInput`/自研编辑器 item 的 `QInputMethod` 事件路径需在 DDE xcb 与 Windows 下实测；不再假定 Widgets 行为。
- 系统主题/字体：主题 token 与内置字体加载迁至 QML/引擎初始化，保留 DDE 字体回退链。

## 6. 控制器解耦与生命周期

- `NoteManager` 最终不再包含具体 Widgets 窗口类指针，改为管理窗口模型/宿主接口：`createNote`、`showLibrary`、`showPreferences`、`showRecall`、`collapseNote`、`restoreNote` 等通过 shell 宿主完成；对话框调用改为 `QmlDialogService` 异步请求。
- 窗口宿主按便签 id 复用：隐藏/收纳窗口不销毁 context，按需创建；隐藏后可选择 `QQuickWindow::hide()` 保留场景图，性能门槛不达标时改用释放离屏资源策略。
- 应用入口最终可直接使用 `QGuiApplication`；托盘 SNI/DBusMenu 与原生文件对话框未迁 QML 前继续使用 `QApplication` 或对应平台原生设施。
- 过渡期旧 Widgets UI 与 QML UI 通过 CMake 开关（Phase 1 引入 `DNOTE_QML_UI`，默认 OFF，Phase 3 达到功能对齐后切 ON，Phase 4 删除 Widgets 分支）。`cross` 上的既有功能与修复不丢失。（历史阶段安排；`DNOTE_QML_UI` 与 Widgets 分支已由 Phase 4B 移除，当前 QML 是唯一应用 UI。）

## 7. 分期计划与验收

> 历史阶段计划说明（Phase 4C 后）：以下 Phase 0–3 计划保留原文；Phase 4B 已删除 `DNOTE_QML_UI` 开关、旧 `src/ui/` 与旧 Widgets UI 测试，Phase 4C 已完成探针模块/资源/文档/打包清理收口，实际落地与验收证据见 §11、§12。本节早期计划中的 `DNOTE_QML_UI`、`src/ui`、`tst_editor`/`tst_transfer`/`tst_notemanager` 等均为历史阶段名称。

### Phase 0：架构落盘 + QML 探针 + 窗口/性能前置验证

交付：
- 本方案文档；分支 `feat/qml-ui`。
- `src/qml/` 最小主题 token 与高级特效原型（玻璃卡片/阴影/模糊/动画示例）。
- `src/shell/` QML 探针程序与 `Platform::Window` 的 `QWindow*` 重载。
- ctest 中的 QML 离屏 smoke/渲染检查，以及 X11 真实窗口状态检查。
- Linux 本机 PSS/RSS/CPU 采样记录。

验收/门槛：
1. CMake 配置和构建通过；原有 15 个 ctest 不回归；`dnote-qml-probe --smoke` 离屏加载 QML 成功且能抓取非空渲染帧。
2. X11（KWin）实测 QQuickWindow：`_NET_WM_WINDOW_TYPE` 为 NORMAL、`_NET_WM_DESKTOP=0xFFFFFFFF`、`_NET_WM_STATE` 含 `SKIP_TASKBAR`/`SKIP_PAGER`；置顶开启/关闭时 `_NET_WM_STATE_ABOVE` 正确切换且 WID 不重建；Overlay 角色状态正确。
3. 性能门槛（Linux 单窗空闲采样）：PSS ≤ 80 MB、RSS ≤ 150 MB、空闲 CPU < 1.0%（2026-12-28 拍板修订，原 ≤ 70 MB 因 Mesa 驱动共享库计入 PSS 而调整；严格评估 QML 自身内存时按排除驱动共享库口径另测）；若有 GPU 场景图与软件后端差异需记录。超过门槛先调优/收窄特效范围，不进入 Phase 1。
4. 中文输入法预编辑与透明/焦点行为形成实测记录；Windows 端若本机不可执行，明确标记未验证并在可用 Windows 环境补验后确认 Phase 0 通过。
5. `./scripts/package.sh` 仍能通过（打包产物不包含探针程序）。

### Phase 1：QML 运行时/主题/组件库 + 非编辑器窗口迁移

- `DNOTE_QML_UI` 开关、QmlAppRuntime、设计系统与基础组件库。
- 迁 PreferencesWindow/功能中心、LibraryWindow、RecallWindow、AiResultPopup、Toast/ReminderPopup、位置/确认/导入导出对话框、About；`NoteManager` 对话框和窗口依赖开始解耦。
- 核心商业逻辑测试保持全绿；新增 QML 页面/canvas/交互回归；`./scripts/package.sh` 与 Windows 打包脚本可构建。

### Phase 2：便签窗口壳、DockRail/Overlay 与高级特效

- NoteWindow QML 壳（顶栏、颜色/透明度、圆角阴影、拖动缩放、几何保存、置顶/跨桌面）。
- DockRail/Overlay/预览 Toast/摩灯收拢动画等视觉高收益区域 QML 化，集中验证 X11/Windows 透明、置顶、输入 grab、普通窗口覆盖、GPU/软件回退与多窗资源。
- 仍未替换编辑器核心时可保留过渡兼容外壳；Phase 2 交付需通过视觉回归和性能采样。

### Phase 3：QTextDocument 原生 QML 编辑器与完整功能对齐

- `NoteEditorItem`（`QQuickItem` + `QTextDocument`）完整实现并通过输入法、富文本、图片、折叠待办、查找、AI 选区、Markdown 粘贴/复制、快捷键回归。
- 删除旧 Widgets NoteWindow/NoteEditor/DockRail/OverlayWindow 在默认路径的使用，QML 成为默认 UI。
- `tst_editor`/`tst_transfer`/`tst_notemanager` 相关用例迁移或替换；核心测试、smoke 与新 QML 测试全部通过。

### Phase 4：收口、清理与发布

- 删除旧 `src/ui` Widgets 应用界面代码与无用资源/样式，QML + C++ core/platform 为唯一主栈。
- 移除 `Platform::Window` 的 `QWidget*` 过渡重载及不需要的 Widgets 依赖（保留托盘/原生对话框必要部分）。
- Linux deb 依赖、Windows `windeployqt` QML 模块、`scripts/package.sh` / `package-windows.ps1`、文档与打包清单同步更新。
- 最终验收：Linux build/ctest/smoke/`package.sh`/安装包解包 smoke；Windows 可编译、可运行、核心流程实机回归；PSS/RSS/CPU 与动画性能达标；旧版本数据读取兼容。

## 8. 风险、回退与停止条件

| 风险 | 影响 | 应对/验证 |
| --- | --- | --- |
| QQuickWindow 在 DDE xcb/dxcb 下透明、窗口类型、输入法行为差异 | 高：便签窗口无法正常显示/输入/跨桌面 | Phase 0 探针先验证；保留 QWidget 重载与旧 UI 回退 |
| GPU/OpenGL 可用性差异（尤其 X11/软件渲染） | 中高：动画特效卡顿/CPU 升高 | Phase 0 采样；MultiEffect 降级、限制复杂 Shader/粒子的使用范围 |
| 编辑器 QQuickItem 重构工作量与功能回归 | 极高：核心体验受影响 | Phase 3 单独攻坚；文档核心解耦、测试逐项对齐、HTML 数据契约不变 |
| 测试迁移期间覆盖下降 | 高：回归漏网 | 旧 Widgets ctest 在未切换前保持；新增 QML/QtQuick 测试；视觉回归门禁 |
| Windows 环境无法在本机实时验证 | 中：跨平台行为滞后 | 平台层按接口编译通过 + 在 Windows 机器补跑探针/实机流程，未验证项显式记录 |
| 过渡期两套 UI 并存导致复杂度 | 中：主题/窗口/构建分裂 | Phase 1 即建立单一主题与 viewmodel 契约；旧 UI 仅回退用，不扩散新功能；Phase 4 删除 |
| 全量重写范围蔓延 | 高：交付延期 | 严格按阶段验收，每阶段可独立报告与回滚；不顺手改业务功能 |

**回退策略**：
- Phase 0 失败：保留 `feat/qml-ui` 探针与文档，`cross` 主线和旧 Widgets UI 不受影响；先解决窗口/性能/输入法问题再重试。
- Phase 1–3 窗口逐个迁移，通过 `DNOTE_QML_UI` 开关或单窗口运行时开关回退到旧 Widgets 实现；数据 schema 不变，附件/HTML 内容双向兼容。（历史阶段方案；`DNOTE_QML_UI` 与旧 Widgets 分支已由 Phase 4B 移除。）
- Phase 4 完成后如出现严重线上问题，按阶段提交逆序回滚或回退到 `cross` 版本，不改变存储格式。

## 9. 验证命令基线

```bash
# Release 构建与全量测试（沿用现有打包流程）
./scripts/package.sh

# QML 探针离屏 smoke
QT_QPA_PLATFORM=offscreen ./build-deb/dnote-qml-probe --smoke

# Linux X11 真实窗口状态探针（需 DISPLAY）
./build-deb/dnote-qml-probe --window-check

# Linux 性能采样示例（探针空闲驻留后读取）
./build-deb/dnote-qml-probe --stay-ms 3000 --no-anim &
pid=$!; sleep 2
grep -E 'VmRSS' /proc/$pid/status
grep -E '^Pss:' /proc/$pid/smaps_rollup
```

Phase 0 实际执行结果记录在本方案同目录的验收记录或后续提交说明中；未执行的 Windows 验证项必须显式标注“未验证”。

### Phase 1 并行模块分工（2026-12-28）

各子任务在 `feat/qml-ui` 工作区并行施工，文件所有权互不重叠；共享文件（`CMakeLists.txt`、`docs/`、`src/qml/theme/`、`src/qml/components/GlassCard.qml`、`src/shell/Recall*`、`src/platform/`、旧 `src/ui/`）由主 agent 持有，子任务不得修改。每个模块使用独立 QML 模块 URI 与独立 shell 静态库、独立测试目标，便于并行构建验收。

| 模块 | 子 agent 负责文件 | QML 模块 / shell 库 / 测试 | 对外契约（供后续 NoteManager/运行时接线） |
| --- | --- | --- | --- |
| 基础与回忆（主 agent） | `src/qml/theme/Theme.qml`、`components/GlassCard.qml`、`windows/RecallWindow.qml`、`shell/RecallViewModel.*`、`shell/QmlRecallWindow.*`、`QmlProbeMain.cpp`、`tests/tst_qml_recall.cpp` | `DNote.Ui` / `dnote_qml` / `dnote_qml_shell` / `tst_qml_recall` | 已通过：`QmlRecallWindow` 镜像旧 `RecallWindow` 方法/信号 |
| Preferences/功能中心 | `src/qml/windows/preferences/*.qml`、`src/shell/preferences/*`、`tests/tst_qml_preferences.cpp` | `DNote.Ui.Preferences` / `dnote_qml_preferences` + `_shell` / `tst_qml_preferences` | `QmlPreferencesWindow` 镜像 `src/ui/PreferencesWindow.h` 的公开方法、信号与状态文案；QML 根对象带旧 objectName（`featureNavButton*`、`updateStatusLabel` 等）便于回归测试 |
| 便签库 | `src/qml/windows/library/*.qml`、`src/shell/library/*`、`tests/tst_qml_library.cpp` | `DNote.Ui.Library` / `dnote_qml_library` + `_shell` / `tst_qml_library` | `QmlLibraryWindow` 镜像 `LibraryWindow.h`（含 embedded 模式）：`setNotes`/`updateNote`、`viewRequested`/`deleteRequested`；`LibraryPanel.qml` 可被 Preferences 复用 |
| 浮层与编辑器辅助浮窗 | `src/qml/windows/overlays/*.qml`、`src/shell/overlays/*`、`tests/tst_qml_overlays.cpp` | `DNote.Ui.Overlays` / `dnote_qml_overlays` + `_shell` / `tst_qml_overlays` | `QmlToast`、`QmlReminderPopup`、`QmlAiResultPopup` 镜像对应旧类公开方法/信号/objectName；加载 URL 前缀 `qrc:/qt/qml/DNote/Ui/Overlays/` |
| 对话框与对话框服务 | `src/qml/windows/dialogs/*.qml`、`src/shell/dialogs/*`、`tests/tst_qml_dialogs.cpp` | `DNote.Ui.Dialogs` / `dnote_qml_dialogs` + `_shell` / `tst_qml_dialogs` | `QmlNewNoteLocationDialog`、`QmlExportSelectionDialog`、`QmlTransferProgressDialog`、`QmlAboutDialog` 镜像旧类公开行为；`QmlDialogService` 提供确认/警告/信息/文本输入/文件选择异步桥接；加载 URL 前缀 `qrc:/qt/qml/DNote/Ui/Dialogs/` |

各模块验收最低要求（全部在独立测试目标上用 `QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software` 运行）：
- QML 加载零 warnings/errors；根对象与关键子对象 objectName 与旧实现一致。
- 覆盖旧类全部公开方法/信号的 QML 测试，关键状态切换、空输入/错误、取消/Esc、列表/选择/进度边界至少各一条断言。
- 不改变旧 `src/ui/*` Widgets 代码；不在子模块内直接访问 SQLite/文件/平台 API；业务数据来自传入的 model / DTO。
- 子任务回报后由主 agent 逐项核对并接线 `NoteManager`/`DNOTE_QML_UI`；全部模块完成后启动独立 Review 子 agent 复审，主 agent 按本文档统一验收。

### Phase 1 并行模块交付与审查记录（2026-12-28）

实现（4 个实现子 agent 并行，互不改共享文件）：

| 模块 | 实际交付 | 独立测试 |
| --- | --- | --- |
| 基础与回忆（主 agent） | `Theme.qml`/`GlassCard.qml`/`RecallWindow.qml`、`RecallViewModel`、`QmlRecallWindow`、`QmlProbeMain.cpp`、`dnote_qml` 静态模块与 `dnote_platform_window` | `tst_qml_recall` Passed |
| Preferences/功能中心 | 18 个 QML 文件（9 页面+组件）、`PreferencesViewModel`、`QmlPreferencesWindow`（镜像旧 35 信号/全部 public 方法）；嵌入 library 页复用 `DNote.Ui.Library` 的 `LibraryPanel`/`LibraryViewModel` | `tst_qml_preferences` Passed，QtTest 14 passed |
| 便签库 | `LibraryPanel.qml`/`LibraryWindow.qml`、`LibraryNoteRowsModel`、`LibraryViewModel`、`QmlLibraryWindow`（standalone/embedded、手动拖动回退、单行增量更新） | `tst_qml_library` Passed，QtTest 10 passed |
| 浮层 | `Toast.qml`/`ReminderPopup.qml`/`AiResultPopup.qml` 与 `QmlToast`/`QmlReminderPopup`/`QmlAiResultPopup` 宿主（含拖动/八向缩放/隐藏清理/门面） | `tst_qml_overlays` Passed，QtTest 8 passed |
| 对话框 | `NewNoteLocationDialog`/`ExportSelectionDialog`/`TransferProgressDialog`/`AboutDialog`/`MessageDialog.qml`、对应 `Qml*` 宿主与 `QmlDialogService`、`DIALOG_CONTRACT.md` | `tst_qml_dialogs` Passed，QtTest 22 passed |

独立审查（3 个 Review 子 agent 并行，首轮发现 2 个模块 REQUEST CHANGES，修复后复审）：

| 模块 | 首轮 | 修复阻断项 | 复审 |
| --- | --- | --- | --- |
| Preferences | REQUEST CHANGES 60/100（真实可见性/WM 关闭、PrefsCombo 叠层/滚动/生命周期、嵌入库重复、测试 gap） | 可见性信号/Close/Esc 分层、顶层可滚动 Combo、复用 LibraryPanel/LibraryViewModel、真实键盘/TextInput/鼠标测试 | APPROVED 98/100 |
| Dialogs+回忆+基础 | REQUEST CHANGES 72/100（WM 关闭生命周期、prompt 穿透与 Enter、model/theme 镜像重复、重入） | 6 个宿主关闭语义/FIFO/QPointer、prompt 全拦截+禁用底层、Enter 确认、改用正式 `normalizeNoteLocation`/`displayTitle`/`Theme::notePalette`、补测试 | APPROVED 97/100 |
| Library+Overlays+CMake | APPROVED 91/100 | AiResult 门面/隐藏同步、Library 手动拖动、data()/排序优化、Esc 单路径、去占位文件 | APPROVED 99/100 |

主 agent 实跑验收证据：
- `./scripts/package.sh`：21/21 ctest 通过（5 个新 QML 测试 + 原 15 ctest + QML probe smoke），smoke 与版本/desktop 校验通过；生成 `build-deb/dnote_0.6.64_amd64.deb`（1783800 字节，SHA256 `8319fd6f32e2375ee6868b647facf3647b76a0d71f741861dd7ab7832fb083fb`），QML 测试目标与探针未安装进包。
- `git diff --check` 通过；`src/qml/windows/preferences` 18 个 QML、其余窗口 15 个 QML/shell 文件均已落盘。

**Phase 1 整体验收结论（按本节清单）**：
- 已通过：QML 设计系统/组件基座、Preferences/功能中心、Library、Recall、Toast/ReminderPopup/AiResultPopup、位置/导出/进度/About 对话框与 DialogService 的 QML 模块实现、独立测试与独立复审；原核心 ctest、Linux 打包不回归；Platform::Window QWindow 接口与无 Widgets 平台库拆分。
- 未完成（Phase 1 尚不能整体宣告通过）：`QmlAppRuntime` 与 `DNOTE_QML_UI` 开关尚未实现（当前 QML 模块/测试仍由 `DNOTE_BUILD_QML_PROBE` 门控）；`NoteManager`/`AppController` 尚未接到新 QML 宿主与 `QmlDialogService`（当前运行默认仍是旧 Widgets UI，QML 仅以独立测试目标验证）；真实 X11/Windows 视觉/焦点/输入法与 Windows 打包验证未做。
- 下一步需新增“集成接线”模块（实现 `QmlAppRuntime`/`DNOTE_QML_UI`、NoteManager 异步对话框与窗口接线、兼容 OFF 回退、混合运行测试），完成后再进行独立复审并按本方案进入 Phase 1 最终验收。

## 10. Phase 0 实施与验收记录（2026-12-28）

### 10.1 已交付

- 方案文档 `docs/QML重写架构方案.md`；施工分支 `feat/qml-ui`（基线 `de132c9`）。
- `src/qml/`：`Theme.qml` 主题 token 单例、`components/GlassCard.qml` 玻璃卡片组件（MultiEffect 阴影 + 渐变高光）、`ProbeWindow.qml` 含模糊光晕、流体渐变球体和连续动画的特效原型。
- `src/shell/QmlProbeMain.cpp` + CMake 目标 `dnote-qml-probe`（`qt_add_qml_module` URI `DNote.Phase0`，资源前缀 `/qt/qml`，`DNOTE_BUILD_QML_PROBE` 开关默认 ON，探针不安装进 deb）。
- `Platform::Window` 新增 `QWindow*` 重载；拆分 `dnote_platform_window`（仅 Qt Gui/Core + X11/Win32，不含 Widgets）与 `dnote_platform`（保留过渡期 `QWidget*` 重载）；旧 Widgets UI 与测试仍链接完整平台库。
- ctest 新增 `tst_qml_probe`（离屏 software 后端，QML 加载 + grabWindow 非空渲染检查）。

### 10.2 功能/窗口/回归验收

| 检查 | 命令 | 结果 |
| --- | --- | --- |
| QML 离屏 smoke | `QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ./build-deb/dnote-qml-probe --smoke` | 通过：`QML PROBE OK 420x520 visiblePixels=13650 colors=224` |
| X11 note 未置顶→置顶 | `./build-deb/dnote-qml-probe --window-check` | 通过：NORMAL、allDesktops、SKIP_TASKBAR/PAGER 正确；切换 ABOVE 成功且 WID 不变 |
| X11 note 置顶→取消 | `./build-deb/dnote-qml-probe --window-check --pinned` | 通过：ABOVE 正确移除且 WID 不变 |
| X11 Overlay | `./build-deb/dnote-qml-probe --window-check --overlay` | 通过：NORMAL、allDesktops、SKIP_TASKBAR/PAGER、ABOVE 正确 |
| 透明视觉与焦点 | `xwininfo -id <wid>` + `xprop`（`--stay-ms --no-anim` 运行中） | note 窗口为 `Depth: 32`、`Visual Class: TrueColor`、`Map State: IsViewable`，显示后 `_NET_WM_STATE` 含 `_NET_WM_STATE_FOCUSED`（透明 ARGB visual 与便签可获焦点已确认） |
| 全量回归与打包 | `./scripts/package.sh` | 16/16 ctest 通过（含 `tst_qml_probe`）；smoke、desktop 校验通过；`build-deb/dnote_0.6.64_amd64.deb` 生成，探针未安装 |

### 10.3 性能采样（Linux X11，单窗，2026-12-28 本机）

| 运行方式 | RSS | PSS | 说明 |
| --- | --- | --- | --- |
| 默认 OpenGL 后端，动画关闭（`--stay-ms 5000 --no-anim`） | 135.9–138.1 MB | 74.2–77.6 MB | 空闲 CPU 0.0%；PSS 超出 ≤70 MB 门槛 4–8 MB |
| 默认 OpenGL 后端，特效动画运行 | 136.4 MB | 73.7 MB | CPU 采样 0.0% |
| `QT_QUICK_BACKEND=software`，动画关闭 | 69.4 MB | 26.1 MB | 空闲 CPU 0.5% |
| `QT_QUICK_BACKEND=software`，特效动画运行 | 71.3 MB | 28.2 MB | CPU 5.5%（全窗连续模糊/缩放原型） |

PSS 超标与驱动库占用（2026-12-28 更正）：本机实际有两块硬件 GPU（Intel UHD Graphics 630，`i915`；AMD Radeon Oland，`amdgpu`）。`glxinfo -B` 报告 `direct rendering: Yes`、`Accelerated: yes`、`OpenGL renderer: Mesa Intel(R) UHD Graphics 630 (CML GT2)`、OpenGL 4.6，说明默认 OpenGL 路径走硬件加速，**不是软件光栅渲染**。PSS 中 `libLLVM-17.so`（约 18.1 MB）与 `libgallium-24.3.0`（约 4.4 MB）是 Mesa 驱动/编译栈的共享库常驻页，仍按比例计入进程 PSS；QML 自身私有堆/匿名页约 20 MB，QtQuick/Qml 库合计约 4 MB。不能把该共享库成本当作“无硬件 GPU”。

### 10.4 Phase 0 结论与待拍板项

- 功能、窗口状态、离屏渲染、旧测试与打包门槛均通过。
- 性能门槛按原定 PSS ≤70 MB 在默认硬件 OpenGL 路径未通过（74.2–77.6 MB，其中 Mesa 驱动共享库 `libLLVM`+`libgallium` 约 22 MB 计入 PSS）；按 software 后端通过（PSS 26.1 MB、空闲 CPU 0.5%）。经确认修订为 ≤80 MB 后 Phase 0 通过。
- 未验证项：中文输入法预编辑/上屏尚未实机验证；Overlay 不抢焦点/点击穿透行为尚未在 X11/Windows 实测；Windows 端 QQuickWindow 状态与性能未验证（当前仅保证代码通过平台条件编译结构，未在 Windows 上编译运行）。
- 性能门槛已拍板（2026-12-28）：Phase 0 按修正后的单窗门槛 **PSS ≤80 MB、RSS ≤150 MB、空闲 CPU <1%** 通过（默认硬件 OpenGL 路径 PSS 74.2–77.6 MB，其中 Mesa 驱动共享库 `libLLVM`/`libgallium` 约 22 MB 计入 PSS；若需更严的 QML 自身内存门槛则按排除驱动共享页口径另测）。Phase 1 已启动。


## 11. Phase 4B 旧 Widgets UI 删除与收口记录（2026-12-28）

- 删除旧 `src/ui/` 下 41 个 Widgets 应用界面文件（窗口、编辑器、顶栏/工具栏、停靠栏、浮层、对话框、图标工厂等）；共享 `Theme` 迁至 `src/theme/Theme.h/.cpp`，所有引用与 `dnote_theme` 目标同步更新。
- 删除 `DNOTE_QML_UI` 选项与全部条件编译分支；`NoteManager`/`AppController`/`main.cpp`/`SmokeTest` 仅保留 QML 路径。`QmlNoteWindowShell` 等 QML 宿主成为唯一应用 UI，`SmokeTest` 改用 `NoteDocumentCore`。
- `MarkdownTransfer` 改用无 Widgets 依赖的 `NoteDocumentCore` 完成 Markdown/HTML 往返；`Platform::Window` 移除 `QWidget*` 过渡重载并删除 `X11WidgetWindowIntegration.*`/`Win32WidgetWindowIntegration.*`；`dnote_platform_window` 保持无 Widgets。
- 保留的 Widgets 平台设施：托盘 `QMenu`/`DBusMenu`/`TrayController`、系统托盘后端，以及经 `QmlDialogService` 注入的原生 `QFileDialog` 选择器；`dnote_platform` 继续链接 `Qt6::Widgets`，`DNote` 运行时因此链接 `libQt6Widgets`。
- 测试清理/迁移：删除旧 `tst_editor`/`tst_transfer`/`tst_dock`/`tst_notemanager`；MarkdownTransfer 核心用例迁至 `tst_markdown_transfer`（使用 `NoteDocumentCore`）；`tst_qml_integration` 增补空便签/陈旧附件入库删除、QML 编辑器 flush 后入库、便签库查看/恢复、文件夹导入保留层级与跳过坏图等核心断言。
- `scripts/package.sh`、`scripts/package-windows.ps1` 移除已删除的 `DNOTE_QML_UI`/`-QmlUi` 参数；Windows 脚本始终以 `--qmldir src/qml` 部署 QML 模块。
- 验收证据（本机 Linux）：fresh `build-phase4` 零额外选项配置构建通过，全量 ctest 22/22 通过；`DNote --version` 输出 `DNote 0.6.64`，`DNote --smoke-test` 输出 `SMOKE OK`；`./scripts/package.sh` 通过并生成 `build-deb/dnote_0.6.64_amd64.deb`，Depends 含 6 个 QML 模块包，解包后无探针/旧 UI 资源且版本与 smoke 校验通过。
- 未验证项：本机无 `pwsh`，Windows 脚本仅做文本/结构检查，Windows 实机编译与运行回归未执行；桌面视觉/输入法与性能复测仍按 Phase 4 最终验收在实机环境补验。

## 12. Phase 4C 清理与最终收口记录（2026-12-28）

### 12.1 清理与文档/打包变更

- **探针 QML 移出生产模块**：`src/qml/windows/ProbeWindow.qml` 迁至 `src/qml-probe/ProbeWindow.qml`，归入独立静态 QML 模块 `DNote.Probe`（目标 `dnote_qml_probe`，资源路径 `qrc:/qt/qml/DNote/Probe/ProbeWindow.qml`），仅由 CMake 目标 `dnote-qml-probe` 链接与加载（`tst_qml_probe` 是运行 `dnote-qml-probe --smoke` 的 ctest 用例，不单独链接模块）；`DNote.Ui`（`dnote_qml`）与 `DNote` 不再包含探针 QML。探针仍 `import DNote.Ui 1.0` 复用 `Theme`/`GlassCard`，并同时链接基础模块与探针模块。
- **未引用资源**：确认 QML `NoteIcon`/`iconName` 与全仓引用后，从 `resources/dnote.qrc` 移除 `icons/ui/file-markdown.svg` 与 21 个未被引用的 Lucide 图标（`align-center`、`align-left`、`align-right`、`archive`、`check`、`cloud`、`database`、`file-down`、`file-up`、`folder-open`、`grip`、`highlighter`、`keyboard`、`list-ordered`、`power`、`rotate-ccw`、`settings-2`、`sparkles`、`table-2`、`trash-2`、`x`）；对应文件移至 `/tmp/opencode/trash-phase4c/`（`file-markdown.svg` 与 `lucide-unused/`）并删除空目录 `resources/icons/ui/`；保留 23 个被 QML `iconName` 直接引用的 Lucide 图标及 app 图标/字体。
- **关于文案**：`QmlAboutDialog` 数据说明改为 `Qt 6 · 数据全部保存在本机。`，同步 `src/shell/dialogs/DIALOG_CONTRACT.md` 与 `tests/tst_qml_dialogs.cpp` 断言及注释。
- **窗口语义注释**：`src/platform/WindowIntegration.h` 的 `Role::Note` 注释由 current-desktop 改为 `shown on all desktops where supported`（Linux 跨虚拟桌面常驻；Windows 仍为当前虚拟桌面降级，见 `docs/README.md` 平台说明）。
- **构建与打包收口**：`CMakeLists.txt` 清理删除 `DNOTE_QML_UI` 条件块后遗留的 4 空格缩进（仅缩进，不改逻辑），`DNOTE_BUILD_QML_PROBE` 描述明确为独立探针目标与 `tst_qml_probe`；`scripts/package.sh` 增加可靠断言：`dpkg-deb -c` 不得出现 `usr/bin/dnote-qml-probe` 或 `usr/bin/tst_*`；源码 `resources/dnote.qrc` 不得再引用上述已移除资源；包内 `DNote` 二进制经 `strings -el`（rcc 资源路径为 UTF-16LE）检查不得含已移除资源路径段，并经 `strings`/`strings -el` 检查不得含 `ProbeWindow.qml`。
- **文档更新**：`docs/README.md` 区分 `dnote-qml-probe` CMake 目标与 `tst_qml_probe` ctest 用例、说明探针模块/选项与生产产物隔离，并注明打包脚本需 `binutils`（`strings`）；`docs/跨平台实现说明.md` 精确说明 `QmlDialogService` 的 `QFileDialog` provider 在 app 层由 `src/app/AppController.cpp` 的 `AppController::start()` 注入（`NoteManager` 仅通过注入的对话框 host 使用），探针同时链接 `dnote_qml`/`dnote_qmlplugin`，Widgets 例外仅限托盘与原生文件对话框等平台设施，并修正平台验证状态；`docs/QML重写架构方案.md` 修正 Phase 4B 删除文件数 `39 → 41`，对 §3.2/§6/§7 早期 `src/ui`/`DNOTE_QML_UI` 表述标注为历史阶段并已由 Phase 4B 移除/Phase 4C 清理；`docs/跨平台改造架构指导.md`、`docs/功能与实现计划.md`、`docs/TODO-跨平台改造.md`、`docs/TODO-联网更新.md`、`docs/更新功能架构指导.md` 更新旧 `src/ui`/`tst_editor`/`tst_transfer`/`tst_notemanager` 引用为当前 QML 路径/新测试或明确标注历史阶段说明；`docs/Git版本历史方案.md` 将历史版本对话框标为拟新增/当前未实现；`scripts/package-windows.ps1` 做静态核对（保持 `windeployqt --qmldir src/qml`，无 `DNOTE_QML_UI`/探针部署残留）。

### 12.2 本机实际验证证据（Linux，2026-12-28）

| 检查 | 命令 | 结果 |
| --- | --- | --- |
| fresh 配置与全目标构建 | `cmake -S . -B /tmp/opencode/build-phase4c -G Ninja -DCMAKE_BUILD_TYPE=Release` + `cmake --build /tmp/opencode/build-phase4c --parallel 6` | 通过，全部目标（含 `DNote`、`dnote-qml-probe`、全部 `tst_*`）链接成功 |
| 全量测试 | `ctest --test-dir /tmp/opencode/build-phase4c --output-on-failure` | 22/22 通过（含 `tst_qml_probe`、`tst_qml_integration`、`tst_qml_dialogs`；`tst_qml_dialogs` 23 passed） |
| 应用 smoke 与版本 | `QT_QPA_PLATFORM=offscreen /tmp/opencode/build-phase4c/DNote --version` / `--smoke-test` | 输出 `DNote 0.6.64`、`SMOKE OK` |
| 探针独立模块 | `QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software /tmp/opencode/build-phase4c/dnote-qml-probe --smoke` | 通过：`QML PROBE OK 420x520 visiblePixels=13650 colors=224`，无 QML warnings |
| 资源隔离 | `grep -Fq` 检查 `resources/dnote.qrc` 无已移除资源；`strings -el` 检查包内 `DNote` 无已移除资源路径段与 `ProbeWindow.qml`；`strings`/`strings -el` 检查 `dnote-qml-probe` 含 `ProbeWindow.qml`；检查 `libdnote_qml.a` 无探针 | 已移除的 `file-markdown.svg` 与 21 个未引用 Lucide 图标均不在 qrc 与生产二进制；`DNote` 无 `ProbeWindow.qml`，探针二进制/模块含探针；旧构建上 `strings -el` 可检出 `file-markdown.svg`，断言有效 |
| Linux 打包与解包断言 | `./scripts/package.sh` | 通过：构建内全量 ctest、smoke、版本、desktop 校验与新增解包断言全部通过；生成 `build-deb/dnote_0.6.64_amd64.deb`（包大小/SHA256 以当次脚本输出为准；`Depends` 含 `libqt6sql6-sqlite` 与 6 个 `qml6-module-*` 包）；`dpkg-deb -c` 仅含 `/usr/bin/DNote`（无探针/测试二进制），解包后版本与 smoke 校验通过；未安装 deb |

### 12.3 最终验收状态与未验证项

- 已由本机证据确认：Linux 全新目录配置/全目标构建、22/22 ctest、探针离屏 smoke、应用 `--version`/`--smoke-test`、探针/已移除资源隔离、`./scripts/package.sh` 打包/解包校验与 deb 依赖/大小/SHA256。
- **未验证（不得视为通过）**：
  - Windows 实机编译、运行、核心流程回归与 `scripts/package-windows.ps1` 打包/`windeployqt` QML 收集（本机无 `pwsh`/Windows，仅静态核对脚本与平台条件分支）。
  - 真实 X11 桌面环境下的窗口视觉/焦点/跨虚拟桌面/托盘交互回归（本轮仅离屏 smoke 与自动测试，未实机操控桌面；Phase 0 历史检查记录见 §10）。
  - 中文输入法（IME）预编辑与上屏。
  - 默认硬件 OpenGL/软件后端下的性能复测（PSS/RSS/空闲 CPU、动画帧率；Phase 0 采样见 §10，本轮未复测）。
  - 旧版本便签数据/设置/附件读取与迁移兼容。
  - deb 实际安装（`dpkg -i`/`apt install`）、升级与卸载流程。
