# 可扩展应用框架 V2：公共契约、动态应用与同源预览

> 状态：**Draft / 待用户 review，未批准实现**  
> 日期：2026-11-26  
> 本轮仅设计接口与演进边界，不实现下载器、语言引擎、WMS 或合成器。  
> **2026-11-27 轻量路线细化**：用户确认 JSON 在运行时解析并调用已注册 C 组件/能力函数，不生成/编译 C 源码；优先 JSON＋资源包的最小闭环，Wasm/JS 为后续可编程适配。字符串能力、类型/版本、绑定/资源/异步语义见 [JSON 应用接口规范](../modules/ui/specs/json_app_contract.md)。该路线确认不等于规范或实施已批准。  
> 本文覆盖 [V1 方案](ui_app_runtime_proposal.md) 中关于内建包、同步生命周期、单实例/单前台、LVGL root 和 UI-only dispatcher 的公共契约限制；V1 的现状证据、资源清理和原生 UI 迁移检查仍有效。

## 1. 设计结论：接口面向平台，首版实现面向当前产品

目标不是只做电话 UI 导航，而是一个可跨终端品类的 **Application Framework**：

- 现在：内建 Native App、LVGL、单前台策略、有限资源。
- 后续：下载/安装 Wasm 或 JS/Lua 包、多运行实例并存、多窗口可见、可选 Surface 合成。
- 工具侧：同源框架与应用包运行于 Web 预览，设计产物尽量直接成为设备运行产物。

**当前不实现某能力，与公共接口禁止该能力，是两件事。** 首版未实现的可选能力通过 capability 明确报告，调用返回 UNSUPPORTED，不能假成功。

### 必须修订的 V1 前提

| V1 局部取舍 | V2 公共契约 | 首版实现 |
|---|---|---|
| manifest 含本地 ops 和全局字符串枚举 | 可序列化包元数据；本地工厂映射独立 | builtin provider 适配既有 C 回调 |
| package≈app≈运行实例 | PackageVersion → AppDefinition → AppInstance | 一包一 App；singleton 只是 launch policy |
| 一个 App 一个 page stack/root | AppInstance → Window → PageSession/stack | 每实例一个主窗口、一个 PageSession |
| 全局只有一个 FOREGROUND | 多实例运行、多窗口可见；焦点按 display/seat 管 | fullscreen profile 最多一个普通窗口可见 |
| App create 是同步 C 回调 | 异步请求/完成、operation/epoch，Runtime adapter | Native adapter 可在安全点同步完成后报告 |
| 所有工作都在 UI 线程 | Control、Runtime、Render 执行域解耦 | 控制域可与 UI 合并；慢 IO/guest 执行不堵 UI |
| PMS 只有注册/注销 | 获取、验证、安装、激活、更新、卸载分离 | builtin 注册、查询和禁用先可用 |
| App 直接使用 LVGL 对象 | Host UI handle API 与 renderer adapter | Native 兼容页可在内部继续用 LVGL |

不提前冻结尚未验证的完整二进制 ABI；现在固定身份、所有权、异步语义、版本协商与扩展边界，再用 Native + Wasm + Web 垂直样例验证后发布 Host API v1。

## 2. 分层：PMS、AMS、Runtime、WMS 各管什么

```mermaid
flowchart TD
    PK[包源 / 本地文件 / 远程仓库] --> PMS[PMS：获取、校验、版本安装与目录]
    PMS --> STORE[Package Store：不可变代码/资源版本]
    SHELL[产品 Shell / Launcher / 系统 Controller] --> AMS[AMS：运行实例与调度策略]
    AMS -->|获取固定版本 lease| PMS
    AMS --> RT[Runtime Adapter：Native / Wasm / JS / Lua]
    RT --> HOST[版本化 Host API / 能力校验]
    HOST --> PAGES[Page Session / 导航]
    HOST --> WMS[Window Policy：窗口、焦点、可见性]
    HOST --> SVC[SDK 业务服务 Broker]
    PAGES --> UI[Host UI / UI Renderer]
    UI --> SCENE[Shared Scene 后端]
    UI --> SURFACE[Surface Producer 后端]
    WMS --> PRESENT[Presentation 后端选择与策略]
    SCENE --> PRESENT
    SURFACE --> PRESENT
    PRESENT --> DISPLAY[显示 / 输入后端：设备或 Web]
```

| 模块 | 负责 | 不负责 |
|---|---|---|
| PMS | 包源、校验、版本、安装事务、权限请求元数据、卸载 | 执行 guest、决定谁获焦、渲染 |
| AMS | 启停实例、调度策略、资源限额协调、租约与故障回收 | 解压包、解释 JS、直接访问 LVGL |
| Runtime Host | 加载模块/解释器实例、执行预算、生命周期命令/完成 | 绕过 PMS 信任校验、任意直接访问硬件 |
| Page Manager | 某 Window 的 PageSession、页面导航和状态 | 把跨 App 任务栈写死、替代 WMS 管焦点 |
| WMS/Window Policy | 窗口身份、父子/模态关系、显示布局、焦点、可见性 | 要求一定采用独立进程或自研像素合成 |
| UI Renderer / Presentation | View 命令到对象树或 Surface；帧交付与组合 | 包安装、应用业务调度 |
| Product Profile | HOME、全屏/多窗、菜单、输入、权限和限额策略 | 改写通用 ABI 来适应不同设备 |

这些是逻辑接口，不要求各起一个服务/线程。保留未来本地调用或 IPC transport 的选择；公共消息不携带进程内地址。

## 3. 身份、元数据与版本协商

### 3.1 不能混用的身份

- `package_id`：安装/信任/数据目录单元；`package_version_id` 指不可变版本与内容摘要。
- `app_id`：包内逻辑应用入口，可由 `(package_id, entry_id)` 构成。
- `instance_id + generation`：一次运行实例；manifest 的 singleton/multi-instance 策略决定能否创建更多实例。
- `runtime_session`：执行实例与引擎上下文，不等于 OS process/thread。
- `window_id + generation`：窗口；实例可有多个窗口。首次只有一个，不令 API 返回唯一全局 root。
- `page_session_id / page_instance_id`：窗口内导航会话与页面实例；“每 App 的 PageManager”由 App 持有，可管理多个 Window 的会话。
- `surface_id / buffer_lease / frame_id`：可选图形数据面，不能拿 window_id 当显存地址。
- `operation_id`：异步操作身份，和上述对象身份分开；生命周期命令还带 session epoch/sequence。

所有 handle 均不透明且检查类型、owner、generation；代际防过期，不等于权限隔离。服务端凭 runtime 会话授予能力，不能相信 guest 在消息里自行填写的 app_id。

AMS 启动时，解析 active package version 与取得版本 lease 必须在同一准入/一致性边界完成，避免查询后升级/卸载再使用悬空定义；release 的最后一个引用与 remove/GC 同样串行或以明确同步协议协调。查询返回有寿命约束的快照/句柄，不借用可被更新释放的 catalog entry。

### 3.2 包 manifest 是数据，不是 C 结构体内存镜像

最低字段：`schema_version`、`package_id/version/version_code`、`runtime.kind`、代码入口、App/Page 路由描述、资源索引及摘要、所需 Host API 版本/能力、权限请求、资源预算、可用产品 profile、`data_schema_version`。

- `runtime.kind` 可为 builtin-native / wasm / js / lua；这是引擎选择，不是 presentation 模式。
- Native 函数指针、fragment class、`lv_obj_t`、`lv_subject_t`、编译期全局资源枚举不得进入可下载 manifest。
- Native adapter 在受信宿主侧用 entry_id 查已编译工厂；动态应用用模块路径/导出入口或脚本入口。
- 动态资源使用包版本作用域的逻辑 key/asset handle；`_T(STR_ID)` 仅为现有 Native 页的兼容实现。
- 包内声明是“请求权限与预算”，最终授予值来自系统策略，可少于请求；required capability 缺失必须拒绝安装激活或启动，不能静默换语义。
- 约定 Host API major/minor 与必需 feature 集合；未知必需字段/不兼容 major 拒绝，未知可选扩展可忽略。脚本字节码/AOT 缓存还需引擎 build/架构匹配。

公共 C API 可采用 opaque handle + version/struct_size/options；guest/wire ABI 独立定义固定宽整数、UTF-8、长度/上限、端序和消息编码，禁止直接 memcpy 含指针/size_t/long 的 C struct 当协议。

## 4. PMS：下载和动态安装是正式契约，不是 register 的别名

以下为待冻结的接口族，不是已存在的函数。所有长操作返回 `operation_id`；统一 query/progress/cancel/result，受理不等于完成。

| 接口族 | 输入 / 输出语义 |
|---|---|
| `pm_query_capabilities()` | 包格式、来源、安装/激活策略、支持的 runtime、存储原子提交能力 |
| `pm_fetch(source, constraints)` | URI/本地源→受限临时 artifact；支持进度/取消，不执行代码 |
| `pm_install(artifact, install_options)` | 验证并提交不可变包版本；输出 package_version_id，不隐式启动 |
| `pm_activate(package_version, policy)` | 修改后续启动所选版本；默认等待实例停止，支持显式 BUSY/等待状态 |
| `pm_update(source, update_options)` | fetch/install/activate 的编排，结果明确“已安装未激活”或“已激活” |
| `pm_uninstall_version(version)` | 仅回收该版本代码/资源/版本缓存；active version 默认拒绝，须先合法切换选择 |
| `pm_uninstall_package(package, data_policy)` | 关闭整包准入、停止全部关联实例并等待引用释放，再按策略处理包级数据 |
| `pm_query/list/set_enabled()` | 查询已安装版本、启用状态；不暴露内部可写结构 |
| `pm_acquire_version()/release_version()` | 给 AMS/资源管理器固定版本 lease；不向不可信 guest 开放任意 lease |

首版 builtin provider 直接贡献只读版本目录与本地工厂绑定。可先支持 query/list/enable；fetch/install/update 未启用时明确 UNSUPPORTED。内建受保护包只能按产品策略禁用，不能声称已卸载固件里的原生代码。动态 Native ELF/共享库不默认开放，不能因支持 Wasm 就自动支持不受控的 native plugin。

### 4.1 安装事务和信任链

```text
FETCHING → STAGED → VERIFIED → PREPARED → COMMITTED（已安装）
                                   ↓
                            ACTIVATION_PENDING → ACTIVE（启动版本选择）
```

- 网络下载由可替换 Transfer provider 执行，UI/AMS 只接状态。HTTPS 不替代包签名；内容 hash 检错不等于发布者授权。
- 验证发布者/信任根、完整包和资源摘要、包 ID/升级权限、版本回退策略、ABI/capability、存储和运行预算；防路径穿越、软链接逃逸、解压炸弹与超大 manifest。
- 验证并固定 artifact 后才解析可执行模块；恶意包不能在安装时任意执行脚本。必要的迁移代码也需受信验证、隔离和预算。
- 版本目录只读且不可原地覆盖；持久化 catalog 与 code/resource 采用可恢复 commit 协议，重启须能分辨 staged、installed、active、removing。
- Store provider 必须说明原子提交/断电恢复能力；不能把一次 rename 当成所有目标文件系统上的完整持久化保证。能力不足时禁用动态安装，而非假成功。
- 每包安装/激活/卸载互斥；重复调用用操作幂等 key 查同一事务，禁止重复执行 destructive 阶段。取消在 commit 前可回收 staging；越过提交点返回 TOO_LATE/已完成状态，不假装回滚。
- 首版动态更新策略建议 **install new → quiesce old → activate new**。运行旧实例固定旧代码和资源，不能运行旧 wasm 却读取新字体/图片。滚动多版本共存作为后续 capability，不强行做进第一版。
- quiesce 建立包级启动准入屏障：新 launch 明确 BUSY 或有界延后；已受理、已取得 lease 但尚未完成 start 的请求也计入排空并取消/停止。只有排空完成才能提交 active version 切换并重新开放准入；不能只检查一次运行实例数。慢 IO 不持有全程锁。切换前取消/失败，只有旧代码及数据仍可用时才恢复旧版准入，否则保持维护/失败状态等待恢复；提交后按新版本准入与独立回滚协议处理。
- 代码版本回滚不自动等于用户数据回滚。激活前检查 `data_schema_version` 与迁移/备份策略；数据迁移不可逆时禁止宣传“一键安全回滚”。

### 4.2 卸载必须等实际执行和资源引用结束

以下以整包卸载为例。`uninstall_version` 只作用于目标版本，不能携带 PURGE_DATA 清除其他版本仍使用的包级用户数据；active version 的单独删除返回 BUSY/ACTIVE_VERSION，须先通过正常激活事务切换选择。整包 PURGE_DATA 或独立数据重置操作必须在所有关联实例和数据访问者退出后执行，并单独授权；版本引用归零不是整包数据无人使用的证明。

```text
标记 REMOVING / 禁止 launch与新资源lease
→ AMS 请求 stop、撤销新增业务/资源能力，保留受控停止与释放通路
→ Runtime 确认执行停止
→ WMS/renderer 释放窗口及在途 buffer，取消异步 host 请求
→ 引用归零，清版本/资源/缓存
→ 按明确 KEEP_DATA/PURGE_DATA 策略处理用户数据
→ 提交 catalog 删除 → 广播目录变化
```

卸载超时不能直接 free 引擎内存、删除仍被映射的代码或让 compositor 继续使用已释放 buffer。无法证明停完时返回 BUSY/TIMEOUT、保留隔离中的版本和资源；不把“已发 stop”当“已停止”。HOME/系统保护、安装来源与操作权限由系统策略裁决。

这是协调协议，不是在一个 UI 回调里逐步阻塞等待：stop 与 host 请求取消/窗口 drain 可以并行收敛，全部完成后才 free。撤销的是新增业务/资源能力，受控的 release/cancel 与经过 operation/session 校验的停止控制通道仍需可用，防止撤权本身堵死清理；guest 自报的退出回执不能替代 Runtime 对实际执行停止的证明。每个在途 worker/资源使用者必须确认退出或归还 lease，generation 过滤晚到消息不能替代实际停止证明。

PMS 操作需要跨重启的事务记录；UI 导航请求通常只在当前 runtime epoch 内有效。两者可以有相似的异步结果接口，**不能共用一张短期 UI 结果槽表冒充安装日志**。

## 5. Runtime Adapter 与应用 Host API

### 5.1 引擎不是 App Manager 的分支 if/else

| 宿主内部接口族 | 契约 |
|---|---|
| `runtime_probe(artifact, host_caps)` | 检查格式、imports、平台特性；不执行不受信入口 |
| `runtime_create(version_lease, grants, quotas)` | 创建隔离 session；失败清理部分资源 |
| `runtime_dispatch(session, lifecycle_cmd)` | 异步返回 accepted，再报告同 operation/epoch 的完成或错误 |
| `runtime_deliver_event(session, event)` | 有界事件队列，拥有或复制数据；UI 对象地址不跨域 |
| `runtime_request_stop(session, reason)` | 协作停止与截止期；支持可证明终止时才报告 STOPPED |
| `runtime_destroy(session)` | 已停止、host 回调和资源引用收敛后销毁；不是强杀执行栈 |

Native/Wasm/JS/Lua adapter 共用同一 AMS 控制协议。Native adapter 可适配旧 C 回调，但不能迫使 Wasm/脚本也在 UI 回调里同步执行到底。引擎是否共享编译模块、每实例独立内存，由 adapter 负责；共享代码不得共享非授权的可变 App 状态。

实例化可能触发 Wasm start section 或脚本顶层代码，不能假定 create 纯分配、绝不执行应用。必须在验证完成、权限/限额/host owner 都设置好后进入这一阶段；PMS 查询/扫描和 `runtime_probe` 不得隐式执行入口。实例化失败也要回收已创建的 Host 资源。

### 5.2 Guest 只看到版本化 Host API

推荐最小 namespace：
- `app.*`：生命周期完成、intent、实例状态；`page.*`：会话内导航与状态。
- `window.*`：创建窗口、请求布局、可见性与焦点事件。
- `ui.*`：View handle、布局/样式/属性、事件订阅、批量变更。
- `asset.*`：所属 package version 的资源；`storage.*`：被授权的用户数据命名空间。
- `service.*`：SDK 服务请求/订阅；`timer.*`、`log.*`：受预算限制的宿主功能。

不把所有 `lv_*` 原样导出为 ABI。新跨平台应用不直接持 `lv_obj_t *`/`lv_subject_t *`，不直接 import pjsip/pthread/fopen 等任意系统能力。现有 Native 页的直接 LVGL 路径隔离在 legacy adapter，标注其不具备 guest 可移植性。

传参采用 handle + 有界 value/span/message；Wasm 的线性内存 offset 不是宿主指针，检查越界/溢出并复制异步参数，不能跨 memory.grow 长期缓存宿主视图。JS/Lua 同样经 broker 验证，不能透传宿主 FFI。Host API 返回值与回调均标识 owner/session epoch，迟到结果不命中新实例。

UI 查询/命令允许 future/异步完成，事件以稳定 ID 进入 guest；设置样式/树属性采用 batch，避免每个像素/每个 setter 跨解释器或进程调用。批次有上限与错误语义，构建 page view 完成、可交互、首帧呈现为不同回执。

### 5.3 预算与执行域

- Control owner 串行修改 AMS/PMS/WMS 状态；具体执行器可以先与 UI loop 合并，未来换系统服务 loop。
- LVGL 实例/renderer 的操作仅在其 owner 执行域发生；不能让 guest worker 任意调用 LVGL。
- 网络、解压、签名校验、AOT 准备等由工作域处理；guest 执行采用受限时间片或可中断机制，不阻塞 UI 绘制。
- Wasm linear memory 限制不覆盖宿主 widgets、图片解码、Surface、事件、文件和 socket；所有 Host API 分配也计入实例/包和系统总预算。
- 需要分别限制 CPU/执行步数、heap/stack、host 对象、timer、异步请求、消息频率、下载/存储以及图形 buffer；后台可降低更新率，但不把业务服务与窗口可见性绑定。
- Wasm/JS/Lua 都不是“选了语言就自动安全”。死循环、阻塞 native import、引擎漏洞仍需处理；协作让出不能约束恶意代码。所选 engine/profile 必须实际支持预算中断/隔离终止，否则只运行受信应用或改用独立进程。
- 禁止以不安全的线程强杀替代 runtime stop 协议；超时后的隔离/保留资源和系统恢复策略须可观察。

## 6. AMS/Page 与 WMS：为多 App、多窗口、合成模式留出真实边界

### 6.1 三个状态维度，而不是一个 FOREGROUND 枚举包办

- **运行状态**：STARTING / RUNNING / SUSPENDING / SUSPENDED / STOPPING / STOPPED / FAILED；supported transitions 由 runtime capability 约束，未实现 suspend 时不可假报 SUSPENDED。
- **窗口呈现状态**：requested / configured / visible / occluded / hidden / destroying；窗口可能部分可见，不能统一把“非焦点”算后台不可见。
- **交互状态**：focused window per seat/display routing policy + pointer capture + modal chain；多个窗口可以同时 visible，但某个输入流只有一个合法路由目标。

实例的“前后台重要性”由其窗口可见性、音视频等业务活动和产品策略综合决定；不是与运行状态互斥的枚举。焦点切给 B，不代表必须暂停 A 的业务或删除 A 的 View。

Fullscreen profile 沿用 V1 的单活动窗口与 Back/Home 历史；multi-window profile 将 Back 路由至当前获焦窗口的 PageSession，Home 是产品 Shell 行为。Headless profile 不强制 HOME 或 Window。**单实例、单前台和 HOME pinned 都是 profile/应用策略，不是所有品类的 ABI 不变量。**

AMS 保留 `start(app_id, launch_policy, intent)`、`stop(instance, reason)`、`send_intent(instance, value)`、`query/list_instances` 等接口族。start 解析固定包版本并建立 lease，再交 runtime；重复启动是复用还是新实例由显式 policy 决定。每个已受理生命周期操作匹配 epoch/sequence，过时 resume/stop 回执不能推进新实例状态。

Page API 以 `page_session` 为目标：push/pop/replace/get_state；参数与保存状态为可序列化的受限数据。Page 类在 manifest 中仅为路由/entry 描述，创建销毁由 runtime adapter 解释；Native 的 fragment 回调仅是一个后端实现。

导航和输入带明确 window/page/input domain；routing epoch 按域维护，不以一个全局 epoch 让窗口 A 的切页取消窗口 B 的有效命令。上下文 Back 验证发起窗口与 page owner；定向 stop/finish 验证 target，不依赖它当前获焦。软键/菜单暴露 action ID + 值参数，Native callback/裸 arg 只在本地绑定表中存在，不进入通用描述或消息。

Page view 的 attach/detach 同样以操作与代际关联；异步创建、取消及迟到结果只能作用于原始 session/window，不得将结果挂到已复用的对象槽位。

### 6.2 窗口控制面

| 接口族 | 必须固定的语义 |
|---|---|
| `wm_query_capabilities(display)` | fullscreen/multi-window、窗口数量、呈现模式、像素格式等能力 |
| `wm_create_window(instance, spec)` | 申请角色、父窗口/模态关系、首选 bounds、display；返回逻辑 Window，不返回 LVGL root |
| `wm_request_state(window, changes)` | 请求可见性/布局/焦点；最终授予由 WMS 策略决定 |
| `wm_configure` / `ack_configure` | 布局、client area、scale、insets、配置 serial；请求尺寸与实际授予尺寸分开 |
| `wm_destroy_window(window)` | 拒绝新输入/帧，撤销捕获/焦点，待在途资源释放后报告销毁完成 |
| `wm_event(...)` | configure、visibility/occlusion、focus、close-request、input；包含 Window generation 与配置上下文 |

坐标明确 logical vs physical pixels；输入按当前窗口变换映射，不能沿用旧位置/旧 scale 的坐标。create 窗口与允许输入、获得焦点、显示首帧分别确认。普通 App 不能直接指定系统最高层或绕过模态规则抢焦点。

### 6.3 两种呈现后端，共用窗口/应用接口

**SharedScene（首版）**：逻辑 Window → LVGL screen/root；一个 LVGL owner 渲染当前普通内容及系统 overlay，不要求每窗口 buffer。Window API 的 surface producer capability 返回 false。

**SurfaceComposited（未来）**：逻辑 Window → Surface producer → compositor → display。producer 可来自宿主 UI renderer，也可来自隔离渲染进程；**Wasm App 不必自行带一份 LVGL 或 framebuffer 才能进入合成模式**。WMS 决定窗口策略，compositor backend 执行软件/GPU/显示平面组合。

UI App 仍发送同一 Host UI 命令，宿主根据 window 的呈现绑定渲染。渲染进程化/离屏化需要真正的 renderer 适配与验证，不是换一个函数指针就自动完成。当前 LVGL 的全局状态/线程模型不能推导出“一个进程里任意多份 lv_init 相互隔离”；需选择单 owner 渲染多个目标、受支持的隔离方案或独立进程，不无证据假设。

为了省 RAM，不默认让每个脚本/Wasm App 链接独立 UI 引擎；共享引擎与 Host UI 是优先路径。高性能 raw graphics 应用以后通过单独 capability 使用 Surface API，不把它混进所有 App 的最低 ABI。

### 6.4 图形数据面必须表达所有权和背压

面向 renderer/compositor 的可选接口族：`surface_create/configure`、`acquire_buffer`、`submit_frame`、`frame_status`、`release_buffer`、`surface_destroy`。

最低元数据包括：surface/window generation、configuration serial、buffer lease、width/height/stride、format/alpha/colorspace、有限 damage region、frame_id 与同步信息。跨进程以 broker handle/可转移 OS 句柄表示缓冲区；不传裸像素指针。

```text
acquire 成功 → producer 独占写入
submit 被受理 → consumer/queue 持有，producer 不得覆盖
presented / dropped / failed → 分别报告帧结果
release（满足 fence/同步条件）→ producer 才可复用 buffer
```

- `submit accepted` 不等于 presented；presented 也不一定等于 buffer 已可复用，释放以明确同步契约为准。
- acquire 后取消、构建失败或 submit 被立即拒绝时，lease 仍归 producer，必须提供显式 cancel/return；只有 submit accepted 才把所有权交给 consumer。producer 主动归还与 consumer release 通知分开，重复消息按 lease generation 幂等处理，每个 lease 恰好归还一次。
- surface destroy 同时收敛“已 acquire 未 submit”和“已 submit 在途”两类资源；producer 退出时，host 必须先确认其不再写 buffer，才能代归还未提交 lease。
- acquire 无可用 buffer 返回 WOULD_BLOCK，不能在 UI thread 无限等待。限制每 surface 在途帧数；丢帧也要释放引用并给终态。
- resize/reconfigure 递增 serial；旧尺寸帧可拒绝/丢弃，但旧 buffer 必须等实际使用结束再释放。closing/destroy 同样等待在途帧，而不是删 window 就 free 全部内存。
- 软件 fence 可用完成事件实现，硬件后端可映射显式同步；接口先固定同步语义，不提前硬编码某个 DRM/GPU API。

### 6.5 ARMv7-A 1.2 GHz：是目标平台，不是能力证明

能否流畅合成还取决于 RAM、内存带宽、屏幕分辨率/色深、刷新率、GPU/2D/显示平面及 OS/驱动。举例：800×480、32bpp 的单个全屏 buffer 为 1,536,000 bytes（约 1.46 MiB）；四个窗口各双缓冲仅像素存储就约 11.72 MiB，尚未含显示 buffer、引擎、Wasm 内存和资源。60fps 一趟全屏像素数据约 92.16 MB/s，混合读写通常不止一趟。这里只是容量算术，不是性能测试。

产品 profile 应声明可见窗口数、最大 surface 尺寸/总字节、FPS、后台帧率与降级策略。窗口数/缓冲分配超预算应明确拒绝或降级，不能因为 CPU 标称 1.2GHz 就默认多个 App 都能全速绘制。

## 7. Wasm 与 Web：同源预览的实现路线

### 7.1 两个不同的 Wasm 层

```text
设计描述 / 业务源码 / 字体图片
             ↓ 同一构建与打包链
  App Bundle：manifest + portable app.wasm / script + UI描述 + assets
             ├──────────────────────────┐
             ↓                          ↓
设备 Runtime Adapter               Web Preview Runtime Adapter
Wasm引擎 / JS / Lua                 浏览器Wasm引擎 / 受控脚本引擎
             ↓                          ↓
      同版本 Host API            同版本 Host API（浏览器适配）
             ↓                          ↓
       共用 UI/布局/样式代码 + LVGL + assets + Product Profile
             ↓                          ↓
        设备显示后端              Emscripten Web 宿主显示后端
```

App 编译为 Wasm，与框架/LVGL 编译为浏览器 Wasm，是不同编译对象。前者解决应用交付和执行可移植性，后者复用布局/控件/光栅化引擎；二者由 Host ABI 接起来。不存在“装了 Wasm 就自动有 LVGL、PMS、硬件权限或 Web preview”的捷径。

**推荐跨端基线**：分发可移植 `.wasm` 字节码 + 相同 UI/资源；约束共同支持的 Wasm feature 和 imports，先不依赖 guest pthread/shared-memory、原生动态链接或完整 POSIX/WASI。WASI 可作为能力受限的可选适配，不等于浏览器自动拥有设备系统调用。

设备侧可评估 WAMR 等引擎的解释/AOT 模式；ARMv7-A、VFP/ABI、OS、engine version 与执行模式要组成实际支持矩阵，不把“支持 ARM”扩展成所有 JIT 模式均可用。AOT/脚本字节码通常与引擎/架构绑定：保留可移植源码/字节码为分发真源，目标专用缓存按 package digest、runtime build、CPU/ABI/features 和 Host ABI 匹配；不把 ARM AOT 直接发给浏览器加载。

浏览器 native WebAssembly 实例与 Emscripten LVGL 宿主可有不同线性内存，桥接必须按 §5 的边界复制/验证，不能假定能直接传 pointer。Web 宿主采用浏览器事件循环/帧调度，不能原样保留设备端无限 sleep loop；多线程构建还受 SharedArrayBuffer/COOP/COEP 等部署限制，先用可移植无线程 profile 跑通。

### 7.2 设计产物必须成为运行产物，而非再手工翻译一次

优先定义共同的 UI description schema / 组件元数据：widget 类型、layout/constraints、theme/style token、资源 key、data binding/action ID。设计器编辑该模型，设备和 Web 用同一解析/构建器执行，业务行为由同一 App bundle 驱动。

JSON Loader 是声明式前端，不是通用代码 VM：UI 描述和有限动作经有类型、版本化的字符串符号解析到注册 C factory/模块导出。能力调用使用点分完整方法名（如 `settings.audio.set_volume`），模块 major 在 manifest 依赖中选择；页面加载时按模块表/导出表链接到受控 C binding handler，调用时转换参数并复核授权，不将 JSON 调用定义为 HTTP/RPC 报文。纯 JSON 包不需要 app.wasm；复杂逻辑后续再由 Wasm/JS adapter 复用同一 State/Binding、Resource 和 Feature Provider。能力 API、状态绑定、资源解析分开负责；共享实现不等于共用所有 App 的可变状态。具体载体与错误语义以 [JSON 应用接口规范](../modules/ui/specs/json_app_contract.md) 为准。

不要用一套 DOM/CSS 重写 LVGL 后宣称逐像素还原。浏览器可用 Canvas/WebGL 作为最终显示载体，但布局、字体度量、控件行为要来自同源 UI 引擎。自定义 Native 控件必须为设计器和 Web host 提供对应组件定义/同源实现及版本能力，不能在真机存在、预览用占位图却算完整还原。

设计器不是本轮要实现的新产品；先以手写的小型 UI description 和一个交互 App 验证端到端闭环。现有任意 C 页面也不会自动转换为可编辑设计稿，需逐步迁移到共同描述/组件体系。

### 7.3 可复现的一致性条件与边界

- 锁定 LVGL 版本/配置、组件实现、字体及 fallback、图片、主题、语言、目标分辨率、DPI/scale、颜色格式、动画/tick 和输入场景。
- Preview 导出包的资源摘要与设备安装包一致；截图测试固定业务数据和时间，并比较布局、交互与像素误差。
- 软件/硬件后端的混合、抗锯齿、量化、GPU 精度仍可能不同；“同源”提高还原度，不自动承诺任意设备逐像素相等。关键页面可建立相同软件渲染基准，再用设备截图阈值验收。
- SIP、相机、传感器、文件系统等由 Preview ServiceProvider 提供模拟/录制回放，UI 必须标识 MOCK/UNSUPPORTED；预览通过不等于真实网络、时延、功耗、音频链路或物理屏色彩已验证。
- Web guest 不直接占用预览主线程无限执行。优先在独立 Worker 中执行 portable Wasm、经有界 broker 消息操作渲染 owner；超时终止 Worker 后撤销会话并回收 Host 对象。guest 无 pthread 不妨碍宿主使用 Worker。该路径仍需验证实例化/事件调度成本和停止时的在途请求清理。
- 不直接把下载 JS eval 到设计器主页面；普通同源 Worker 也不自动限制 JS 的网络/存储权限。JS/Lua 可采用受限解释器的 Wasm 构建，或额外的浏览器隔离/权限方案；引擎复用与安全验证单独做，不能默认暴露浏览器宿主的全部全局权限。

## 8. 首版实现与长期扩展的分阶段约束

### 8.1 文件层级也要反映跨品类边界

拟议组织，不在本轮搬代码：

```text
sdk/app/             AMS core、实例/操作/策略接口（无 LVGL 依赖）
sdk/package/         PMS catalog、version lease、provider 契约
sdk/runtime/         Runtime adapter 契约、Host service broker
ui/framework/        PageSession、Window Policy、Host UI
ui/render/           LVGL native adapter、未来 Surface producer
bsp/<platform>/      OS、存储、网络、display/input、同步适配
product/<product>/   product profile、Shell/HOME、业务 provider
preview/web/         同源框架的 Web 宿主、mock provider、预览入口
```

普通包的应用生命周期不要求有页面或显示器；关闭 UI 模块时 SDK 中包和执行管理仍可复用。Native legacy 的 fragment 和 LVGL 只能留在 UI adapter。不要把所有 runtime-specific host binding、下载器或 browser glue 堆到 App Manager。

### 8.2 推荐顺序

| 阶段 | 实际交付 | 暂不实现的部分 |
|---|---|---|
| A：契约与 Native 迁移 | 身份/版本/operation/能力模型；builtin provider、Native adapter、fullscreen Window adapter；V1生命周期/焦点修正 | 引擎与完整动态安装器，不用假成功桩填充 |
| B：JSON 最小闭环 | 可信本地 JSON＋资源包、双页导航、状态绑定、一个 Feature Provider、完整退出/卸载；随后同包 Web 预览 | 不要求 App Wasm/脚本引擎，不先做大型设计器 |
| B2：可编程逻辑适配 | 按需求接入一个 Wasm 或 JS adapter，验证复用相同 Feature、State/Binding、Resource 后端；Wasm 包再做设备/Web 对照 | 不同时铺开所有语言，不复制业务 Provider |
| C：动态 PMS | 受信包安装/激活/更新/卸载、持久恢复、版本lease、配额与权限；安全边界先于开放第三方包 | 非受控 native 动态插件 |
| D：多窗/合成 | Window API 不变，扩展 profile + renderer/compositor、buffer背压/同步、设备性能验证 | 不凭CPU频率默认GPU/零拷贝可用 |
| E：其他语言与设计工具 | JS/Lua adapter、组件描述与可视化设计器；复用已验证 Host API/PMS | 不重写各语言专用 AMS/PMS/WMS |

B 阶段用开发者受信 JSON 测试包验证声明式合同，不声称已经有安全的生产安装器。B2 再用一个可编程 adapter 验证跨语言合同；Native/声明式与所选 adapter 跑同一契约测试后再冻结正式跨运行时 Host ABI。WMS 图形数据面在有真实 producer/consumer 原型后再冻结平台传输细节。

### 8.3 验收必须能反证“接口只是名义上可扩展”

1. 在不改 App 包/Host UI API 的条件下，将逻辑 Window 的呈现从 SharedScene adapter 换为测试 Surface producer；检查所有权与事件不依赖 LVGL pointer。
2. 同一逻辑 App 创建两个 instance，或一个实例两个 PageSession/Window，不能被全局 active_app/global epoch 相互污染；fullscreen profile 可拒绝第二窗口，但 core 身份仍成立。
3. 旧实例使用 v1，安装 v2；无混合资源；激活与 acquire lease 的并发行为可重复；旧引用归零前不能回收 v1。
4. 安装各阶段断电/取消、重复请求、校验失败、磁盘满；目录与catalog可恢复；未验证字节码不执行。
5. guest 无限循环、分配超额、阻塞 Host 调用、伪造句柄、迟到回调、停止超时；配额与停止能力必须实测，而非仅存在字段。
6. resize/close 时仍有在途帧；accepted/presented/released 顺序正确，不提前 free，丢帧不泄漏。
7. 设备/Web 对同一包与脚本执行确定性输入回放，比较页面导航、字体/布局及截图；mock业务能力单独标识。
8. P0 未实现动态安装、raw surface 或第二窗口时，caps与错误一致；没有返回成功却不执行的占位实现。

**本轮结论：应现在设计扩展接口，但分阶段实现能力；兼容性的证据是跨 backend/runtime 的同一契约测试，不是头文件里写了更多函数。**

## 9. 资料与尚待落定的工程参数

本轮复用了当前代码和参考 XMS 调研，并由独立只读协作者核验公共契约与官方运行时资料。以下资料说明可行路径和限制，不代表本项目已接入或验证对应引擎；实际选型必须 pin 引擎版本与目标配置。

- [LVGL 官方 Web/Emscripten port](https://github.com/lvgl/lv_web_emscripten)：浏览器运行同源 LVGL 的参考，不是 DOM 重写方案。
- [WAMR Host Native API](https://github.com/wasm-micro-runtime/wasm-micro-runtime/blob/main/doc/export_native_api.md)：imports、签名、内存 offset 转换/边界检查、native 调用终止协作。
- [WAMR 构建与执行模式](https://github.com/wasm-micro-runtime/wasm-micro-runtime/blob/main/doc/build_wamr.md) 与 [应用/AOT 构建](https://github.com/wasm-micro-runtime/wasm-micro-runtime/blob/main/doc/build_wasm_app.md)：ARM 支持、JIT、AOT、metering 必须按执行模式核实，不能一概而论。
- [Emscripten pthreads](https://emscripten.org/docs/porting/pthreads.html)：浏览器线程、SharedArrayBuffer、COOP/COEP 和主线程阻塞限制。
- [QuickJS C API](https://bellard.org/quickjs/quickjs.html#QuickJS-C-API)：内存/栈限制、interrupt handler；其字节码有版本和信任限制。
- [Lua 5.4 hooks](https://www.lua.org/manual/5.4/manual.html#lua_sethook)：hook 不等于任意 C import 可抢占，需限制 Host 扩展与标准库暴露。

特别不能把解释模式的指令计量直接推到 AOT/JIT，或将计量等同 native API 超时。JS/Lua 选择源代码或字节码包也需明确版本与验证契约，不直接接收来源不明的引擎字节码。

后续落地前需要目标 SoC/OS、RAM、分辨率/帧率、GPU/2D/显示后端、多窗口数量、第三方代码信任等级，以及“同包/还原”的精确验收级别。这些不阻塞现在的接口分层，但阻止提前承诺吞吐、RAM、强隔离或任意设备的像素完全一致。

本轮独立契约研究与 V2 复核已完成，并补入：版本删除/整包数据清除范围、激活启动屏障、停止控制通道、未提交 buffer 归还四项必要修正。对应实现测试需包含：v2运行时清理v1但保留共享数据、quiesce期间并发launch、撤权后stop回执和取消、resize/close时acquired但未submitted的buffer回收。

本轮未实现/编译/运行 Wasm、Web preview 或 compositor，仅做设计、资料核验与文档检查。

