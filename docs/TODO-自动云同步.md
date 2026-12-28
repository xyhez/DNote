# TODO-自动云同步

## 当前进度

- 已完成：需求确认（双向安全同步、登录后默认开启）、架构指导文档、Phase 1–3 代码/测试/文档修改（待编译与实测验证）。
- 未完成：编译、运行测试、真实多设备/弱网人工验证。
- 已知风险：自动恢复会整库覆盖并重建窗口，仅在本地无未同步修改时触发；冲突/网络错误只暂停或提示，不阻塞本地编辑。
- 本轮范围：`CloudSyncState`、`CloudSyncService`、`NoteManager`、功能中心云同步页/ViewModel/Host 适配器、测试与云同步文档。

## Phase 1：协议与状态基础

- [x] Phase 1.1：`CloudSyncSettings` 增加持久化字段
  - 目标：新增 `autoSync`（默认 true）与 `localDirty`（默认 true，旧配置缺省兼容），`clearSession()` 保留偏好。
  - 修改文件：`src/sync/CloudSyncState.h`、`src/sync/CloudSyncState.cpp`。
  - 验收标准：保存/读取往返保留两个字段；旧 JSON 缺字段时默认 true；清会话不丢偏好。
  - 测试流程：`tst_cloud syncStateRoundtripAndPermissions` 断言新字段缺省与持久化。
  - Commit message：`feat: persist cloud auto sync preferences and dirty state`

- [x] Phase 1.2：`CloudSyncService` 增加云端状态查询
  - 目标：新增 `checkStatus()` 与 `statusFinished(bool, CloudSnapshotStatus, CloudError)`，复用现有 `GET /api/v1/sync/status` 解析。
  - 修改文件：`src/sync/CloudTypes.h`、`src/sync/CloudSyncService.h`、`src/sync/CloudSyncService.cpp`。
  - 验收标准：成功返回 revision/hasSnapshot/计数；未授权、服务器错误、取消返回对应 `CloudError`；工作线程不阻塞 UI。
  - 测试流程：`tst_cloud` 新增 status 查询用例（成功、无快照、错误 token）。
  - Commit message：`feat: add cloud sync status query API`

## Phase 2：NoteManager 自动同步状态机

- [x] Phase 2.1：本地脏标记与定时器
  - 目标：启动/登录/本地修改防抖/周期轮询；`markLocalCloudDirty()` 统一处理保存、删除、附件、记忆变化并维护变更代数。
  - 修改文件：`src/controller/NoteManager.h`、`src/controller/NoteManager.cpp`。
  - 验收标准：未登录或关闭开关时不定时/不发请求；本地修改约 3 秒后触发一次状态检查；退出/隐藏自动同步时停止定时器。
  - 测试流程：集成测试设置 `autoSync=true` 后修改便签，等待云端版本自增；关闭开关后修改不再上传。
  - Commit message：`feat: schedule automatic cloud sync on local changes`

- [x] Phase 2.2：双向安全同步状态机
  - 目标：
    - 云端无快照 → 自动上传；
    - 云端版本 == lastRevision → 本地脏则自动上传；
    - 云端版本 > lastRevision 且本地干净 → 自动恢复；本地脏 → 暂停并提示冲突；
    - 云端版本 < lastRevision → 暂停并提示版本不一致；
    - 自动上传冲突/令牌失效 → 暂停自动同步并提示，不弹覆盖确认。
  - 修改文件：`src/controller/NoteManager.h`、`src/controller/NoteManager.cpp`。
  - 验收标准：上传期间的新编辑不会被误标记为已同步；冲突后不再自动发上传/恢复请求，手动成功或重新开启开关后恢复。
  - 测试流程：`tst_qml_integration` 覆盖本地修改自动上传、另一设备更新且本地干净自动恢复、本地脏+远端新版本冲突暂停、手动恢复/上传后恢复自动同步。
  - Commit message：`feat: implement safe bidirectional auto cloud sync`

## Phase 3：功能中心 UI 与文档

- [x] Phase 3.1：云同步页自动同步开关
  - 目标：CloudPage 增加 `cloudAutoSyncCheckbox`；ViewModel 增加 `cloudAutoSync` 属性、setter、`toggleCloudAutoSync()` 与 `cloudAutoSyncChanged`；窗口/Adapter/NoteManager 连通并持久化。
  - 修改文件：`src/qml/windows/preferences/CloudPage.qml`、`src/shell/preferences/PreferencesViewModel.{h,cpp}`、`src/shell/preferences/QmlPreferencesWindow.{h,cpp}`、`src/shell/QmlAppRuntime.cpp`、`src/controller/NoteManager.{h,cpp}`。
  - 验收标准：默认选中；busy 时禁用；点击发出信号并更新开关；外部 `setCloudAutoSync(false)` 回显；切换立即保存并启停定时器。
  - 测试流程：`tst_qml_preferences` 覆盖默认值、点击信号、状态回显；`tst_qml_integration` 验证切换持久化到 `cloud.json`。
  - Commit message：`feat: add auto cloud sync toggle to preferences`

- [x] Phase 3.2：文档更新与静态检查
  - 目标：更新 `docs/云同步方案.md`、`README.md` 中“手动全量、不做后台自动上传”的描述，记录自动同步规则与冲突策略。
  - 修改文件：`docs/云同步方案.md`、`README.md`、`docs/自动云同步架构指导.md`、`docs/TODO-自动云同步.md`。
  - 验收标准：文档与实现一致；`git diff --check` 无空白错误；无未跟踪临时文件。
  - 测试流程：静态检查命令：`git diff --check -- <修改文件>`、`git status --short -- <相关文件>`、`rg -n "autoSync|localDirty|checkStatus|cloudAutoSync" src tests`。
  - Commit message：`docs: document automatic cloud sync behavior`

## 风险与沟通点

- 自动恢复的触发条件必须严格限制为 `localDirty == false`，否则可能覆盖本地未上传修改。
- 旧 `cloud.json` 缺少 `localDirty` 时默认按脏处理，首次升级后最多触发一次安全上传或冲突提示。
- 按开发规范本轮默认只做静态检查，不主动编译/打包；如需构建与实机验证请另行确认。
