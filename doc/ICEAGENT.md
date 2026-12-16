# IceAgent —— IceWM 原生内置 AI Agent 集成规划

- Fork 上游：https://github.com/ice-wm/icewm
- 集成分支：`icewm-with-iceagent`
- 核心仓库（自有 fork）：https://github.com/siquxhe/iceagent-core（来源上游 jiefing/OLD-agent）
- 路线决策：**原生内置（In-process C++ applet + 原生 X11 窗口）**
- 状态：P0 骨架、P1 IPC 通路与最小聊天面板已落地；P1 收尾完成——活动会话跨重启恢复已打通（核心持久化 `activeSessionId` 到 `ui.json` 并在启动时找回，WM 启动后按 `app.info` 拉 `session.snapshot` 回放历史）。P2 交互闭环已落地：右键徽章菜单含会话切换、模型切换、停止运行、上下文压缩；工具审批经 `YMsgBox` 弹窗确认后 `approval.respond` 回复。WM 侧 Release 编译干净（Alpine x86_64 musl chroot 增量 + 强制重编均无 error/warning）；核心 stdio 握手在本机通过 `app.info` / `providers.list` / `sessions.list` 联调。当前 VM 无 X 显示、未配置提供商 API Key，端到端真实对话与审批/模型/压缩链路留待目标机验收。v3.0 复测两项缺陷已修：DEF-004（WM 侧响应读取循环与行解析分离，此前核心响应被整体丢弃）、DEF-005（核心无 `activeSessionId` 或其失效时回退到最新会话）。v4.0 复测修复消息重复渲染（DEF-006：用户消息本地回显与 core 完成事件去重，助手草稿定稿先移除草稿再落正式条目），并落地历史长文本按面板宽度自动换行、去除水平滚动（FEAT-001）；随后修复自绘历史列表的垂直滚动失效（DEF-007：补滚动条布局重算与滚轮转发）。剩余待做：新建会话 UI（`sessions.create` 需选 project/providerId/modelId）、P3 提供商/技能/MCP 配置面板。

## 1. 目标与边界

### 1.1 目标

在 IceWM 窗口管理器内内置一个 AI Agent 面板：任务栏状态入口 + 原生聊天面板（输入、历史、工具状态、审批弹窗），后端 Agent 核心作为本地子进程运行，经本地 IPC 对接。

### 1.2 路线决策

| 决策项 | 选择 | 说明 |
| --- | --- | --- |
| 界面形态 | IceWM 原生 C++ 控件 | 复用 IceWM 自带 Y* 工具包，不引入 Qt/GTK/EGUI |
| 窗口类型 | 原生 X11 窗口（`YWindow` / `YPopupWindow`） | 无 GPU 后端，不做 XEMBED 嵌入 GL 表面 |
| Agent 核心 | Node.js / TypeScript 子进程 | 复用 OLD-agent 的 Pi Coding Agent SDK + MCP SDK 与既有协议 |
| 前端技术栈 | 不进入 WM 构建 | 现有 Rust/egui 前端在本路线中弃用；WM 构建不混 Rust 工具链 |

### 1.3 非目标

- 不做 Wayland 合成（IceWM 为 X11 窗口管理器）。
- 不把 Rust/egui 窗口嵌入任务栏或托盘。
- 不在 WM 进程内直接调用模型 API；模型请求一律由核心子进程发出。
- 不向上游 IceWM 提交本专属 applet（上游合并预期见 §8）。

## 2. 总体架构

```
┌────────────────────────── icewm 进程（C++ / X11） ──────────────────────────┐
│                                                                              │
│  TaskBar                                                                     │
│   ├─ IceAgentPanel（IApplet 子类）                                           │
│   │    状态图标 / 未读提示 / 点击呼出面板 / 右键菜单                          │
│   └─ IceAgentView（原生聊天面板窗口）                                        │
│        ├─ YInputLine  输入框                                                  │
│        ├─ YListBox / YLabel 滚动历史（user / assistant / toolResult）         │
│        ├─ YMenu       会话切换、模型切换、上下文压缩                          │
│        └─ YMsgBox     工具调用审批弹窗                                        │
│                                                                              │
│  IceAgentCore（IPC 客户端）                                                   │
│   ├─ 自建 stdio 双向管道：fork/execvp 拉起核心进程（读 stdout / 写 stdin）    │
│   ├─ 行 JSON 帧：请求/响应按 id 关联，事件按 sessionId/runId 路由             │
│   └─ IceAgentJson：协议子集 JSON 解析（cJSON）                               │
└───────────────────────────────────────┬────────────────────────────────────┘
                                          │ stdio（行分隔 JSON）
┌───────────────────────────────────────▼────────────────────────────────────┐
│  核心子进程：node dist/stdio.js                                              │
│  ├─ Pi Coding Agent SDK / Pi AI                                             │
│  ├─ 提供商与模型、会话历史、上下文压缩、本地 Skills、MCP 服务接入             │
│  └─ 工具执行与审批记录（文件读写 / 命令执行 / MCP 工具）                      │
└────────────────────────────────────────────────────────────────────────────┘
```

### 2.1 数据流

1. 面板发送请求（如 `session.send`），核心返回 `runId`。
2. 核心通过事件流回灌：`text.delta` 流式片段 → `message.completed` 最终消息；`tool.started/completed`；`approval.requested/resolved`；`usage`；终态 `run.state`。
3. C++ 侧按事件终态替换流式草稿，不重复追加；运行结束后以快照为准。

## 3. 源码落点（对照上游）

### 3.1 新增文件（落地记录）

| 文件 | 职责 | P1 状态 |
| --- | --- | --- |
| `src/iceagent_panel.{h,cc}` | 任务栏 applet：持有 `IceAgentCore` 与 `IceAgentView`，点击徽章切换聊天窗；继承 `IApplet`（参照 `src/aclock.cc`、`src/amailbox.cc`） | 已落地 |
| `src/iceagent_view.{h,cc}` | 原生聊天面板：`YScrollView` + `YListBox` 历史、`YInputLine` 输入行；`text.delta` 拼草稿、`message.completed` 落条目；渲染审批/工具/压缩/错误事件 | 已落地 |
| `src/iceagent_core.{h,cc}` | IPC 客户端：自建 stdio 双向管道 + `fork/execvp` 拉起核心；请求/响应按 id 配对、事件分发、子进程回收（`YPidWaiter`） | 已落地 |
| `src/iceagent_json.{h,cc}` | cJSON 包装：行缓冲、帧解析（响应/事件分类）、请求序列化；vendoring cJSON 双源文件 | 已落地 |
| `src/cJSON.{h,c}` | vendored cJSON 1.7.19（MIT，MIT 许可头保留在源文件内） | 已落地 |

### 3.2 修改文件（落地记录）

| 文件 | 改动 |
| --- | --- |
| `CMakeLists.txt` | `PROJECT(ICEWM C CXX)` 启用 C 语言以编译 vendored `cJSON.c`；`ICEWM_SRCS` 加入新 `.cc` 与 `cJSON.c` |
| `src/CMakeLists.txt` | 同上，`ICEWM_SRCS` 清单加入 `iceagent_panel/iceagent_json/iceagent_core/iceagent_view.cc` 与 `cJSON.c` |
| `src/wmtaskbar.{h,cc}` | `initApplets()` 按 `taskBarShowIceAgent` 构造 `IceAgentPanel`；析构清理；`updateLayout()` 加入面板布局（P0） |
| `src/default.h` | 新增偏好 `iceagentAutoStart`(bool,1)、`iceagentCoreCommand`(string,空)；注册 `IceAgentAutoStart`、`IceAgentCoreCommand` |

### 3.3 复用的上游机制

- Applet 基类：`src/applet.h` 的 `IApplet : public YWindow`。
- IPC：`src/ypipereader.h`（`YPipeReader`，只读子进程 stdout，其子进程 stdin 接 `/dev/null`，不支持双向写入）；`src/ysocket.h`（`YSocket`，`socketpair` 双向）。P1 因需要向核心 stdin 写请求，`IceAgentCore` 自建 stdio 双向管道，未复用 `YPipeReader`。
- 控件：`YInputLine`、`YListBox`、`YLabel`、`YButton`、`YMenu`、`YPopupWindow`、`YMsgBox`、`YTooltip`。
- 命令拉起：`YSMListener::runCommandOnce / runCommand`（邮箱 applet 同款路径）。
- 定时器：`YTimer`（轮询/状态刷新，参照 `YClock::handleTimer`）。

## 4. 协议复用（来自 OLD-agent 核心）

帧格式：每行一个 JSON 对象；请求/响应以 `id` 关联；事件无请求 `id`，携带 `sessionId` 与 `runId`。

### 4.1 请求方法（实现顺序标注）

| 阶段 | 方法 | 说明 |
| --- | --- | --- |
| P1 | `app.info` | 版本、数据目录、活动会话/运行标识 |
| P1 | `providers.list` | 提供商配置与 hasApiKey（不含密钥） |
| P1 | `sessions.create` / `sessions.list` / `sessions.open` | 会话创建与切换 |
| P1 | `session.send` | 发送消息，返回 `runId` |
| P1 | `session.snapshot` | 完整历史快照（消息、压缩记录、用量、运行状态） |
| P2 | `session.model` | 切换活动会话模型 |
| P2 | `session.compact` | 上下文压缩（可选指令，可能产生模型费用） |
| P2 | `run.stop` | 停止当前运行 |
| P2 | `approval.respond` | 审批回复（`id`、`allowed`） |
| P3 | `providers.save` / `providers.remove` / `providers.test` | 提供商配置与连通性测试 |
| P3 | `skills.list` / `skills.import` / `skills.enable` / `skills.read` / `skills.remove` | 本地技能管理 |
| P3 | `mcp.list` / `mcp.save` / `mcp.import` / `mcp.enable` / `mcp.remove` / `mcp.test` | MCP 服务管理 |

### 4.2 事件类型

| 事件 | 用途 |
| --- | --- |
| `run.state` | `starting/running/compacting/stopping/completed/stopped/failed` |
| `text.delta` | 流式文本片段 |
| `message.completed` | 最终消息（替换对应流式草稿） |
| `tool.started` / `tool.completed` | 工具调用起止与结果 |
| `approval.requested` / `approval.resolved` | 审批请求与结果 |
| `usage` | 输入/输出/缓存读写/压缩用量（来源为上游 SDK 归一化统计） |
| `context.compacted` | 压缩结果/错误/中止 |
| `error` | 错误码与消息 |

### 4.3 错误码

`INVALID_INPUT`、`BUSY`、`PROVIDER_MISSING`、`NOT_FOUND`、`MODEL_ERROR`、`RUN_FAILED`、`SESSION_DATA_MISSING`、`DATA_LOCKED`、`CORE_ALREADY_OPEN`、`DATA_NOT_WRITABLE`、`METHOD_NOT_FOUND`。任务运行期间修改配置/切换会话返回 `BUSY`；停止与审批回复可随时处理。

## 5. 配置项规划（拟定）

| 偏好键 | 类型 | 默认值 | 说明 |
| --- | --- | --- | --- |
| `taskBarShowIceAgent` | bool | 0 | 任务栏是否显示 Agent 面板入口 |
| `iceagentCoreCommand` | string | （空） | 核心子进程启动命令与参数；为空时使用内置默认路径 |
| `iceagentAutoStart` | bool | 1 | 会话启动时自动拉起核心 |
| `iceagentPanelPosition` | enum | 任务栏右侧 | 面板/按钮在任务栏中的位置（左/右） |
| `iceagentMaxHistory` | int | 200 | 历史列表保留的最大消息数 |

凭据、加密密钥、会话历史与缓存一律由核心子进程保存到 XDG 目录（数据 `~/.local/share/iceagent/`，配置 `~/.config/iceagent/`，开发期可用环境变量覆盖）；WM 侧不单独持久化 API Key。

## 6. 分阶段路线

### P0 —— 地基

- 在 Linux 上从 fork 源码编译 IceWM 并可启动。
- 新增一个 hello-world applet：进入任务栏，受 `taskBarShowIceAgent` 开关控制，可在 `updateLayout()` 中正确定位。
- 验收：开关切换可显示/隐藏；析构无泄漏；`winoptions` 可按 `WM_CLASS` 匹配。

### P1 —— IPC 通路与最小聊天

**已落地（本地编译 + stdio 握手通过）**：

- cJSON vendoring 与帧解析层（行缓冲、响应/事件分类、请求序列化）。
- `IceAgentCore`：自建 stdio 双向管道，`fork/execvp` 拉起核心，事件驱动读、id 配对、`YPidWaiter` 回收子进程。
- `IceAgentView`：`YScrollView` + `YListBox` 历史、`YInputLine` 输入；`text.delta` 拼草稿，`message.completed` 落条目；`run.state`/`tool.*`/`error` 事件渲染到状态行或系统条目。
- 本机已跑通核心 `app.info`、`providers.list`、`sessions.list` 握手。

**遗留 / 待目标机验收**：

- 端到端真实对话：当前 VM 未配置提供商与 API Key，`session.send` 需先 `sessions.create`（project/providerId/modelId）；完整对话回复待目标机配置后验收。
- 历史列表自动滚动到底部；会话创建/切换、模型选择、`session.snapshot` 恢复留 P2 接入。
- 协议错误（`error` 帧 / 非 0 退出码）当前落到系统条目，错误码归类展示待 P2 细化。

### P2 —— 交互闭环

**已落地（WM 编译干净；链路待目标机配 Key 验收）**：

- 工具起止事件展示；审批弹窗（`YMsgBox`）与 `approval.respond` 回复；队列化处理待确认审批。
- 会话列表切换、模型切换（`models.list` → `session.model`）、上下文压缩（`session.compact`）、停止运行（`run.stop`）。
- 右键徽章主菜单：会话子菜单、模型子菜单、停止运行、压缩上下文。

**遗留 / 待验收**：

- 模型菜单未对当前模型做勾选高亮；停止/压缩菜单项未按 `run.state` 运行态动态禁用（当前仅状态行反映运行态）。
- 新建会话 UI 未做：`sessions.create` 仍需选 project/providerId/modelId，暂未提供原生表单。
- 验收：工具调用必须经审批弹窗确认；停止后清理本地任务；用量信息按事件更新。

### P3 —— 配置与外观

- 提供商/模型/代理配置面板；连通性测试；Skills 与 MCP 管理界面。
- 状态图标接入主题资源；面板配色跟随 IceWM 当前主题色，不硬编码复古灰。
- 验收：配置持久化到核心 `data/`；切换主题后面板配色跟随。

### P4 —— 打包与维护

- Node 运行时依赖说明（系统 Node >= 22.19 或随包携带）。
- WM 退出时核心子进程树的清理路径。
- 上游同步策略：新代码尽量收敛在独立文件，最小化对 `wmtaskbar.cc` 等上游文件的侵入，便于定期合并 `upstream/master`。
- **一键安装包**：独立于 WM 源码树，由 `pack.sh` 组装 tarball（WM 源码 + 核心负载 `dist/src/data 模板/node_modules` + `run.sh`）。目标机解压后执行 `run.sh`：识别 Alpine/Debian 并在线安装系统开发依赖 → CMake Release 编译（`ENABLE_NLS=off`、`CONFIG_FDO_MENUS=off`）→ `cmake --install` → 核心部署到 `${prefix}/share/iceagent/core` → 在 `~/.icewm/preferences` 写入 `taskBarShowIceAgent`/`iceagentAutoStart`/`iceagentCoreCommand` 三键。源码包不含系统库与 Node 运行时；核心 `node_modules` 已随包携带。

## 7. 已敲定决策（P1 前）

1. **核心源码接入**：独立外部仓库，不进 WM 构建树。核心位于自有 fork `siquxhe/iceagent-core`；WM 侧只通过 `iceagentCoreCommand` 偏好项配置入口命令/路径，不把 Node/TS 源码 vendoring 进 WM 仓库，也不用 git submodule。
2. **面板形态**：窄条状态徽章常驻任务栏（连接状态 / 会话数 / 待审批角标），点击呼出独立原生大窗承载聊天与审批；分两步实现。
3. **JSON 解析器**：vendoring 轻量 cJSON 双源文件进 WM 树；不用 nlohmann/json（模板重、编译慢、体积膨胀），也不手写全量 JSON 解析。
4. **数据目录**：遵循 XDG，数据 `~/.local/share/iceagent/`，配置 `~/.config/iceagent/`；WM spawn 核心时设定工作目录与 XDG 环境变量，路径可配置。
5. **控件复用**（实现层已定）：审批弹窗 `YMsgBox`，输入 `YInputLine`，历史列表 `YListBox` + `YScrollView`，大窗 `YPopupWindow` / 独立 `YWindow`。

## 8. 风险与约束

- **无现成 JSON 解析器**：上游 `src/` 内未包含 JSON 解析实现；按 §7 决策 vendoring 轻量 cJSON 双源文件，避免拉入重型模板依赖。
- **长期 fork 维护**：本 applet 为应用专属，上游不会接收；分支需定期跟踪 `upstream/master` 补丁并处理冲突。
- **运行时依赖**：目标机器需具备 Node.js >= 22.19；打包方案在 P4 确定。
- **审批安全**：工具调用不得在面板侧静默执行；命令执行权限以核心 `approvals` 流程为准。
- **进程生命周期**：IceWM 退出时必须回收核心子进程（参照现有托盘/会话清理路径），避免孤儿进程。
- **构建隔离**：WM 构建保持纯 C++/X11，不引入 Rust 工具链、不链接 GPU 后端。
- **X11 限定**：面板与 applet 均为 X11 原生窗口；不承诺 Wayland 会话下行为。

## 9. Alpine Linux 适配实测记录

### 9.1 实测环境

两轮 chroot 实测：

| 轮次 | 根文件系统 | 架构 | 工具链 | 结果 |
| --- | --- | --- | --- | --- |
| 第一轮 | Alpine 3.25.0 minirootfs | i386（32 位） | gcc 15.2.0 / cmake 4.3.4 / musl | WM 编译链接通过，`--version` 正常 |
| 第二轮 | Alpine 3.21.3 minirootfs | x86_64（64 位） | gcc 14.2.0 / cmake 3.31.1 / musl | WM 编译链接通过，`--version` 正常；核心 stdio 握手通过 |

WM 侧 IceAgent 全部新增文件（panel / json / core / view）与 vendored `cJSON.c` 在两轮 musl 环境均编译通过。

### 9.2 实测可装依赖（apk）

```sh
# 工具链
apk add build-base cmake pkgconf linux-headers git

# NLS 头文件（libintl.h）
apk add gettext-dev

# X11 开发头
apk add libx11-dev libxext-dev libxdamage-dev libxcomposite-dev \
        libxfixes-dev libxrandr-dev libxinerama-dev libxcursor-dev \
        libxpm-dev libxi-dev

# 图像 / 文本
apk add freetype-dev fontconfig-dev fribidi-dev imlib2-dev

# 核心运行时
apk add nodejs npm
```

### 9.3 实测遇到的问题与处理

| 问题 | 现象 | 处理 |
| --- | --- | --- |
| `pid_t` 未定义 | musl 不传递引入 `pid_t`，`iceagent_core.h` 编译报错 | 头文件显式 `#include <sys/types.h>`（已修复） |
| 缺 `libintl.h` | 编译期找不到 gettext 头 | 安装 `gettext-dev` |
| NLS 链接缺 `libintl_*` 符号 | Alpine 无 `intl.pc`，`find_package(Intl)` 的 `Intl::Intl` 目标未生效，链接失败 | 临时 `-DENABLE_NLS=off` 绕过；若需保留多语言，打包链接阶段手动追加 `-lintl` |
| 受限容器无 `/proc` | make 并行 job pipe 报 `Function not implemented` | 用 `make -j1` 单线程编译 |
| 受限容器代理自签证书 | `npm install` 报 `SELF_SIGNED_CERT_IN_CHAIN`，npm 崩溃 | 测试环境临时 `npm config set strict-ssl false`；正式打包需在系统 CA 中导入代理证书，不要关闭校验 |

### 9.4 核心 Node 侧实测（x86_64 musl）

- 运行时：Alpine 仓库 `nodejs` v22.23.5、`npm` 10.9.1，满足核心 engines `>=22.19`。
- 依赖安装：`npm install --omit=dev` 装上 240 个纯 JS 包。`pi-tui`（旧终端 TUI 前端组件）自带的 linux-x64/arm64 预编译 `.node` 为 glibc 链接，在 musl 下 `require`/`dlopen` 失败；其加载逻辑逐候选路径 `try/catch`，全失败后 `getNativeClipboard()` 返回 `undefined`，上层做空值容错，进程不崩溃。
- 影响边界：该原生模块仅为旧终端前端提供 X11 剪贴板读写（文本 `getText`、图片 `getImage`、文件路径 `getFilePaths`、写入 `setText`）。加载失败只导致旧 TUI 终端内无法走原生路径读写剪贴板；本项目 WM 面板由 Y 控件经 X11 selection 自行处理复制粘贴，不依赖该模块，不受此影响。
- stdio 握手：`app.info`、`providers.list`、`sessions.list` 三个只读方法均正常返回（空列表为未配置 Key 的预期结果）。

### 9.5 未覆盖项

- **ARM / RISC-V 架构未实测**：尝试在 x86_64 本机用 qemu-user-static 跨架构模拟 armhf / armv7 / aarch64 / riscv64 的 Alpine 3.21。宿主 qemu 为 6.2，与 Alpine 3.21 musl 二进制不兼容——shell 内建命令可运行，但外部原生程序（busybox applet、`apk`、`gcc`）一启动即段错误，无法装包或编译。这是模拟层兼容限制，非本项目代码问题。arm / aarch64 / riscv64 需在对应架构真机，或更新版 qemu（≥8）环境复核。
- 源码层面的架构无关性判断：WM 侧为纯 C++11/20 + Xlib/Xft，无 x86 内联汇编；vendored cJSON 为标准 C；本轮已修的可移植性点仅 `pid_t` 头文件。
- 真实模型对话链路（提供商 Key、MCP 工具调用、审批流）需在配好凭证的目标机验收；本轮仅验证核心启动与只读方法通路。

## 10. VM 实测缺陷修复记录

VirtualBox + Alpine 3.25 i686 真机测试暴露并修复以下问题：

| ID | 严重度 | 缺陷 | 修复 |
| --- | --- | --- | --- |
| DEF-001 | 阻塞 | `IceAgentView` 构造函数先 `setSize()` 触发 `configure()`，而 `fStatus/fScroll/fInput` 尚未创建，`configure()` 解引用空指针导致 IceWM SIGSEGV（退出码 139） | `setSize()` 移到三个子控件创建并 `show()` 之后；`configure()` 开头增加 `if (!fStatus || !fScroll || !fInput) return;` 防御 |
| DEF-002 | 高 | `run.sh` 写入小写偏好键（`taskBarShowIceAgent` 等），与 `default.h` 中 OBV/OSV 注册的 CamelCase 键不符，面板从未创建 | 偏好键改为 `TaskBarShowIceAgent`、`IceAgentAutoStart`、`IceAgentCoreCommand` |
| DEF-003 | 中 | 全新 Alpine minirootfs 缺 `bash`（脚本 shebang）与 `perl`（`pod2man` 生成 man 页），安装必然中断两次 | Alpine / Debian 依赖清单均补入 `bash`、`perl` |
| DEF-004 | 阻塞 | `IceAgentCore::drainRead()` 的 `while(true)` 非阻塞读循环在 `EAGAIN/EWOULDBLOCK` 时直接 `return`，缓冲区已读到的核心响应从未进入后续 `popLine` 行解析，`coreResponse()` 从不触发；表现为 WM 发出 `app.info`/`providers.list`/`sessions.list`/`models.list` 后核心正确回写，WM 却不拉 `session.snapshot`，会话菜单 `No sessions`、历史不回放、模型数据不落地 | 读取阶段与解析阶段分离：读循环排空缓冲（`EAGAIN`/`EWOULDBLOCK`/`EOF` 仅退出循环、不提前返回），退出后统一 `popLine` 解析全部累积完整行（含 EOF 前残余行），仅在 `eof` 时才上报核心关闭 |
| DEF-005 | 中 | 旧版本仅在调用 `ui.save` 时才写 `ui.json`，升级用户无 `activeSessionId`；旧核心此时不选任何会话，WM 落到空视图 | 核心 `AgentCore.create()` 找不到已保存的活动会话且 `sessions` 非空时，按 `updatedAt` 取最新一项作为回退会话，并落盘 `activeSessionId` |
| DEF-006 | 中 | `IceAgentView` 历史消息各渲染两次：用户消息由 `inputReturn()` 本地回显一次，core 随后 `message.completed(role=user)` 又追加一次；助手流式草稿条目在定稿时仅 `finishDraft()` 置空指针、未从列表移除，随后再追加正式条目。测试报告把该缺陷编号为 DEF-005，与本表既有"会话回退 DEF-005"重号，此处记为 DEF-006 | 用户消息保留本地回显，`message.completed` 中 `role=="user"` 跳过追加；助手定稿先从历史列表移除草稿条目，再落正式条目；相邻相同 System 提示去重（覆盖压缩失败时 `Compaction failed:` 与 `Error:` 双提示） |
| FEAT-001 | 特性 | 历史长文本此前在固定单行高的 `YListBox` 内按文本宽度撑出水平滚动，需左右拖动查看；要求长消息在面板宽度内自动折行、不出现水平滚动/左右移动文本框 | 历史列表替换为自绘多行控件 `IceAgentHistory`：按当前面板宽度做 UTF-8 感知的贪心折行，条目高度随行数自适应；内容宽度跟随视口，长消息在面板内折行显示，不产生水平滚动条 |
| DEF-007 | 中 | 自绘 `IceAgentHistory` 替换 `YListBox` 后垂直滚动失效：内容超出视口时无法上下滚动。根因：①`resetScrollBars()` 末尾未调 `YScrollView::layout()`，条目增高后垂直滚动条的显隐与几何不重算；②未覆写 `handleButton` 把鼠标滚轮（Button4/5）转发给垂直滚动条 | `resetScrollBars()` 末尾补 `fView->layout()` 重算滚动条显隐；新增 `handleButton()` 转发滚轮事件给垂直条；`fOffsetY` 在滚动/拖动后做上下边界 clamp |

复测（VirtualBox + Alpine 3.25 i686 真机，新 tarball）：编译部署通过，Xorg + IceWM + node 核心进程存活无 SIGSEGV；任务栏徽章出现、点击弹出 480×360 聊天窗、输入回车后历史区落条目并清空输入框；核心 `stdio.js` 自动启动。端到端真实对话已验证：LongCat（`openai-compatible`，`https://api.longcat.chat/openai`，模型 `LongCat-2.5`）经 `providers.save`/`providers.test` 配置，`session.send` 事件流 `starting → running → text.delta → message.completed → usage → completed` 完整，返回 `1+1=2`。

### 10.1 遗留限制（复测确认）

- **活动会话跨重启恢复（已修复）**：核心 `AgentCore` 把当前活动会话 id 持久化到 `ui.json`，启动时按 id 从 `sessions/index.json` 找回；创建/打开/切换模型后落盘，仅切换背景时保留该 id。WM 面板启动后由 `app.info` 取 `activeSessionId`，再拉 `session.snapshot` 回放历史。已在本机 x86_64 以临时数据目录跑通真实 stdio 重启握手（创建会话 → 退出 → 重启 → `app.info` 返回同一 `activeSessionId`）。
- **会话切换菜单（已落地）**：消费 `sessions.list` 填充会话列表；右键任务栏徽章弹出 `YMenu`，选中会话调用 `sessions.open`，响应快照回放历史。
- **P2 交互闭环（已落地）**：模型切换（`models.list` → `session.model`）、停止运行（`run.stop`）、上下文压缩（`session.compact`，`context.compacted` 事件回放）、审批弹窗（`approval.requested` → `YMsgBox` → `approval.respond`）均已接通 WM 侧。剩余限制：模型菜单无当前模型勾选高亮；停止/压缩菜单项未按运行态动态禁用；新建会话原生表单未做。真实审批流、模型切换与压缩效果需在配好凭证的目标机验收。
- **响应读取循环与会话回退（DEF-004 / DEF-005，已修复）**：v3.0 复测暴露的响应解析阻塞缺陷已在 WM 侧把读取阶段与行解析阶段分离；核心侧补齐无 `activeSessionId`（或已失效）时回退到最新会话的迁移路径。WM Release 编译干净，核心 `tsc` 构建通过；响应回放、会话菜单与历史落盘需在配好凭证的目标机复验。
- **历史消息自动换行（FEAT-001，本轮新增）**：历史列表由固定单行高的 `YListBox` 替换为自绘多行控件 `IceAgentHistory`，按当前面板宽度逐字符（UTF-8 感知）贪心折行，条目高度随行数自适应；内容宽度跟随视口，长消息在面板内折行显示，不产生水平滚动条。换行折行与长文本显示效果需在配好凭证的目标机端到端复验。
- **垂直滚动修复（DEF-007，本轮新增）**：历史列表内容超出视口后，补齐 `YScrollView::layout()` 重算垂直条显隐，并把鼠标滚轮转发给垂直滚动条；滚动偏移做上下边界 clamp。滚动条拖动、箭头翻页与滚轮上下滚动需在目标机复验。

## 11. 参考链接

- IceWM 上游：https://github.com/ice-wm/icewm
- 核心上游原型：https://github.com/jiefing/OLD-agent
- 自有核心 fork：https://github.com/siquxhe/iceagent-core
- 集成分支：https://github.com/siquxhe/icewm/tree/icewm-with-iceagent
