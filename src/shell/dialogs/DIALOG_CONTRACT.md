# QML 对话框模块接线契约

本目录（`src/shell/dialogs/`）与 `src/qml/windows/dialogs/*.qml` 构成 Phase 1 对话框模块。
所有宿主均为非阻塞 QQuickView 包装（旧的 `QDialog::exec()` / `QMessageBox` / `QFileDialog`
同步调用需要改为事件驱动）；本模块 shell 库不链接 QtWidgets，也不直接访问文件/数据库/网络，
模型与主题数据直接复用 CMake 链接的 `dnote_model`/`dnote_theme` 正式实现
（`normalizeNoteLocation`、`Note::displayTitle`、`Theme::notePalette`）。

## 通用异步宿主模式

- `open()` / `show()` 显示并居中 QML 窗口，不阻塞事件循环。
- 操作完成时通过 `accepted()` / `rejected()` / `finished(bool accepted)` 或专用信号通知；
  调用方应在 `finished` / `rejected` 后 `deleteLater()`，并在打开期间保留自己的防重入守卫。
- 各宿主通过事件过滤器把 Alt+F4/WM 关闭（`QEvent::Close`）映射到对应语义：对话框走
  reject/finished(false)/closed；Transfer 发 `closeRequested()`；DialogService 按当前请求 kind
  解析并继续 FIFO；Recall 加载中取消并发 `cancelRequested()`、非加载隐藏。
- `view()` 返回 `QQuickView *`，`loadErrors()` 汇总 QML 引擎 warnings 与加载 errors（测试要求为空）。
- QML URL 前缀：`qrc:/qt/qml/DNote/Ui/Dialogs/`。

## `QmlNewNoteLocationDialog`

- 构造：`QmlNewNoteLocationDialog(const QList<Note> &notes, QObject *parent = nullptr)`
- 旧行为：`selectedLocation()`（空串=未分类）、静态 `existingLocations(const QList<Note>&)`。
- 可测试/可绑定接口：
  - 属性：`inputText`、`suggestionItems`、`selectedLocation`、`promptVisible`、`promptKind`、`promptTitle`、`promptMessage`
  - 触发：`setInputText`、`completeInput`、`chooseSuggestion(int)`、`submit()` / `confirmSelection()`、`confirmMissing(bool create)`、`dismissWarning()`、`dismissPrompt()`、`cancel()` / `reject()`
  - 信号：`inputTextChanged`、`suggestionsChanged`、`selectedLocationChanged`、`promptChanged`、`accepted`、`rejected`、`finished(bool)`
- `Tab`：唯一匹配补全完整路径；多匹配先补最长公共前缀，在已处于公共前缀/候选上再次 Tab 时循环候选（相对旧类的扩展）。
  输入变化会过滤建议列表；点击建议沿用旧 `QSignalBlocker` 行为，只回填输入不重建列表。
- 不存在路径在 QML 对话框内确认（`promptKind == "question"`）：`confirmMissing(true)` 接受并返回路径，
  `confirmMissing(false)` / `dismissPrompt()` 留窗；含 `..` 路径在 QML 内给出 warning，`dismissWarning()` 留窗。
- 输入框/根对象在有效输入按 Enter 触发 `submit()`；prompt 打开时由全屏 blocker 拦截鼠标/滚轮/键盘并禁用
  底层输入、建议列表与按钮，焦点切到 prompt；WM 关闭按 reject/finished(false) 收口。
- 旧 `showNewNoteDialog()` 接线参考：
  ```cpp
  auto *dialog = new QmlNewNoteLocationDialog(m_notes, this);
  connect(dialog, &QmlNewNoteLocationDialog::finished, this,
          [this, dialog, color](bool accepted) {
              const QString location = dialog->selectedLocation();
              m_creatingNote = false;
              dialog->deleteLater();
              if (accepted)
                  createNote(color, location);
          });
  m_creatingNote = true;
  dialog->open();
  ```

## `QmlExportSelectionDialog`

- 构造：`QmlExportSelectionDialog(const QList<Note> &notes, QObject *parent = nullptr)`
- 旧行为：`selectedNoteIds()`（显示顺序）、`selectedCount()`、`setNoteSelected(int,bool)`、
  `selectAllNotes(bool)`、信号 `exportRequested(QStringList)`。
- 额外接口：`rows`/`rowCount`（静态 DTO：index/id/title/timeText/stored/colorHex）、
  `selectedIds`、`allSelected`、`exportButtonText`、`exportButtonEnabled`、`selectAllButtonText`；
  `toggleRow`、`toggleSelectAll`、`requestExport()`；`cancel()` / `reject()`；`accepted`/`rejected`/`finished(bool)`。
- `requestExport()` 在非空选择时先发 `exportRequested(ids)`，隐藏窗口，再发 `accepted()`/`finished(true)`；
  空选择或无选中时按钮禁用且 `requestExport()` 不动作；终结后再次调用被 `m_finishedDialog` 抑制，
  信号之间带 QPointer guard。WM 关闭走 `rejected()`/`finished(false)`。旧 `showExportMarkdownDialog()`
  可在 `exportRequested` 中接后续 `selectDirectory` 回调。

## `QmlTransferProgressDialog`

- 构造：`QmlTransferProgressDialog(Kind kind, QStringList fileNames, QObject *parent=nullptr)`，
  `Kind::{Import,Export}`、`Status::{Pending,Processing,Success,Failed}`。
- 旧行为：`kind()`、`count()`、`statusAt`、`statusTextAt`、`detailAt`、`titleText`、`footerText`、
  `setStatus(index,status,detail)`、`finish()`、`isFinished()`、`isViewButtonVisible()`、
  `successCount()`、`failureCount()`；信号 `viewRequested()`、`closeRequested()`。
- 额外接口：`requestView()`（仅查看按钮逻辑可见时发信号）、`requestClose()`、`footerState()`（0–3 当前状态码）；
  QML 对象名沿用旧类（`transferProgressDialog`、`transferTitle`、`transferRow_N`、`transferFileName_N`、
  `transferStatus_N`、`transferFooterLabel`、`transferViewButton`、`transferCloseButton` 等）。
- `isViewButtonVisible()` 为逻辑可见性（`finished && successCount() > 0`），不依赖窗口是否已经 show；
  旧 QWidget 版本未 show 时可能返回 false。
- QML 根对象 `Esc`、关闭按钮与 QWindow 关闭事件都会发 `closeRequested()`；QWindow 关闭（WM/Alt+F4）
  同时隐藏窗口，Esc/关闭按钮不自动隐藏/销毁，由控制器走旧的 `cancelTransfer` / `closeTransferDialog` 路径。

## `QmlAboutDialog`

- 构造：`QmlAboutDialog(QObject *parent = nullptr)`；版本取 `QCoreApplication::applicationVersion()`
  （main 已设置为 `DNOTE_VERSION`），可用 `setVersion()` 覆盖。
- 文案：`关于 DNote`、`DNote <version>`、
  `DSticky 风格的跨平台桌面便签。`、`Qt 6 · 数据全部保存在本机。`（Phase 4C 改为 QML/中性描述）。
- 接口：`open()`/`show()`、`requestClose()`/`close()`、信号 `closeRequested()`/`closed()`；
  `titleText()`、`headingText()`、`descriptionText()`、`dataText()`、`aboutText()`。
  `requestClose()` 在发信号前更新 `m_open=false`，使用 `m_closing` 重入守卫与 QPointer guard；
  WM 关闭走同一路径。

## `QmlDialogService`

- 可见 UI 由单个 QML 窗口 `MessageDialog.qml` 承载（标题/消息/确认/取消/文本输入）。
- 请求接口（返回请求 id）：
  - `confirm(title, message, callback)` / `confirm(title, message, acceptText, rejectText, callback)`
  - `warning(title, message, callback)`、`information(title, message, callback)`
  - `inputText(title, label, initialText, callback)`：接受返回 `(ok=true, 原文)`，取消返回 `(false, "")`
  - `selectOpenFile(title, directory, filter, callback)`、`selectOpenFiles(title, directory, filter, callback)`、`selectDirectory(title, directory, callback)`
- 结果同时以显式信号发出：`confirmResolved(id,bool)`、`warningResolved(id)`、`informationResolved(id)`、
  `inputResolved(id,bool,QString)`、`openFileResolved(id,QString)`、`openFilesResolved(id,QStringList)`、`directoryResolved(id,QString)`；
  可选回调与信号都会触发。活动请求期间的新请求 FIFO 排队；`accept()`/`cancel()` 供 QML 按钮与 Esc 调用。
  解析时先置 `m_resolving=true` 再发 `currentChanged`，保证在 `currentChanged` 或回调中重入的新请求排在
  当前请求信号/回调之后。非文本输入框 Enter 走 accept，文本输入 Enter 接受输入；WM 关闭按当前 kind
  cancel/resolve（confirm/input 为 false，warning/information 各自 resolved）并继续 FIFO。
- `QMessageBox` 同步用法改为回调/信号：
  - 删除确认 → `confirm(..., [this,id](bool ok){ if (ok) ... })`；取消继续原流程。
  - 云端版本冲突 / 从云端恢复 → `confirm` 回调中继续上传 / 恢复，否则保持原状态。
  - 删除失败 / 导入失败 / 导出失败 → `warning`；便签库无 Markdown / 无可导出便签 → `information`。
  - NoteEditor 添加链接 → `inputText("添加链接", "链接地址", "https://", ...)`。
- 文件/目录选择的分层：本服务不链接 QtWidgets、不直接 `QFileDialog`；由主程序/平台门面注入
  `setOpenFileProvider(...)`（单选，例如 `QFileDialog::getOpenFileName`）、
  `setOpenFilesProvider(...)`（多选，例如 `QFileDialog::getOpenFileNames`）、
  `setDirectoryProvider(...)`（目录，例如 `QFileDialog::getExistingDirectory`）
  （原生系统对话框或后续 QML FileDialog 实现）；三类 provider 相互独立，未注入时各自立即以空结果
  （取消）解析，便于测试与无文件系统依赖运行。图片替换只接受单个路径，必须走单选 `selectOpenFile`；
  图片插入、Markdown 批量导入继续走多选 `selectOpenFiles`。
- `NoteManager` 现有使用点映射：`显示新建便签` 用 `QmlNewNoteLocationDialog`；`导出便签选择` 用
  `QmlExportSelectionDialog`；传输进度用 `QmlTransferProgressDialog`；其余 `QMessageBox`/`QFileDialog`/
  `QInputDialog` 走本服务；`QMessageBox::about` 用 `QmlAboutDialog`。
