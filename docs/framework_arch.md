# 应用框架总体架构 V1

> 状态：**Draft，待确认**。日期 2026-12-03。
> 配套文档：[PMS](pms.md)、[AMS](ams.md)、[WMS](wms.md)、[应用包格式](app_package_format.md)、[代码规范](coding_style.md)。

## 1. 目标与功能说明

把本机的应用 UI 原型重构成一个**通用应用框架**：应用以**包**（目录 + `manifest.json` + 页面文件）形式存在，框架负责发现、校验、运行、窗口与生命周期的通用管理，业务能力通过 **Feature** 接口暴露。

核心不变量：

- 新增一个纯 JSON 应用包即可加载/注册/枚举/注销；**不需要新 C 文件**。
- `frameworks/**` **不依赖任何 UI 工具库**（不 include `lvgl/`，不出现 `lv_` 符号）。UI 工具库只是两个注册点背后的一个后端实现。
- 数据绑定使用通用 object/array **Value 树**；列表、图标映射、颜色等业务表现由 JSON 声明，运行时不写业务字段名。

## 2. 分层与依赖方向

```mermaid
flowchart BT
    HAL[sdk/hal 文件·目录·时间] --> PMS
    HAL --> AMS
    PMS[frameworks/pms 发现·校验·目录] --> AMS
    PMSv[PMS → runtime.validate] --> RT
    AMS[frameworks/ams 实例·生命周期·前台栈] -->|生命周期事件| WMS
    AMS -->|create/start/pause/stop/destroy| RT
    RT[frameworks/runtimes 按 appType 注册] -->|调用能力| FEAT[frameworks/feature 能力代理]
    RT -->|创建控件| WIDGET[xt_widget_ops_t]
    RT -->|挂进窗口内容| WMS
    WMS[frameworks/wms token·窗口·三态可见性] -->|注册后端| WMB[xt_wm_backend_t]
    WIDGET -->|实现| UIW[ui/backend 控件后端]
    WMB -->|实现| UIM[ui/backend 窗口后端]
    UIW --> TK[UI 工具库 lvgl]
    UIM --> TK
```

依赖只向下：`frameworks/**` 认识 `sdk/hal`，不认识 `ui/`，更不认识任何 UI 工具库。

**各层职责（一句话）**：

| 层 | 职责 | 不负责 |
|---|---|---|
| `common` | 错误报告、通用 Value 树、严格 JSON 解码 | — |
| `pms` | 发现包目录、校验清单、维护 catalog | 创建控件、运行应用 |
| `ams` | 应用实例生命周期 + **前台栈权威** | 窗口管理、绘制 |
| `wms` | token/窗口/三态可见性/z序/输入开关 | 应用生命周期 |
| `feature` | 受控能力代理（注册/调用） | 业务实现 |
| `runtimes` | 按 `appType` 执行包内容（JSON 等） | 窗口、生命周期、能力实现 |
| `ui/backend`（未来） | 窗口后端的具体 UI 实现 | 框架语义 |

## 3. 一次完整启动的数据流

```mermaid
sequenceDiagram
    participant U as 用户
    participant A as AMS
    participant P as PMS
    participant R as Runtime(JSON)
    participant W as WMS
    participant B as 窗口后端(lvgl)
    participant F as Feature

    U->>A: 点击 launcher 图标
    A->>P: xt_pms_find("com.xt.launcher")
    P-->>A: pkg
    A->>W: token + window(APPLICATION)
    W->>B: window_create → content 容器
    A->>R: xt_runtime_find(pkg.appType) → create(pkg, intent, content, host)
    R->>W: 用 content 建控件树(经 xt_widget_ops_t)
    A->>R: start / resume
    R->>F: 查数据 feature("calllog.entries")
    F-->>R: 通用 Value 数组
    R->>W: 更新列表控件
    U->>R: 点击某行
    R->>F: invoke("calllog.open")
    F-->>R: 结果 Value
    A->>R: back → back_pressed / finish
    A->>W: 窗口 GONE → remove
    A->>R: pause / stop / destroy
```

## 4. 关键设计决策

### 4.1 头文件引用：单一 include 根

`frameworks/` 内部**禁止 `../` 相对路径**。每个头文件以**裸文件名**引用同级与跨层头：

```c
#include "xt_fw_types.h"     /* common */
#include "xt_pkg.h"          /* pms 层头，跨层也裸名 */
```

构建时把所有框架子目录加入 include 路径（一份统一列表），include 顺序不依赖物理目录。这让 `frameworks/ams`、`frameworks/pms`、`frameworks/wms` 可以各自独立出仓（它们互相只认裸文件名，不认 `../../`）。

独立出仓约定：`ams` 依赖 `common`、`runtimes`、`pms`（pkg）、`wms`；`pms` 依赖 `common`、`runtimes`、`feature`；`wms` 依赖 `common`。每个仓库自带 `README.md` 说明依赖的兄弟仓库与版本。

### 4.2 WMS/AMS 与 UI 工具库的同步：screen 上下文由 WMS 统一分发

UI 工具库（LVGL）的**屏/容器句柄**只经一个口子出入：WMS 的窗口后端。

- **WMS 后端**在 `window_create` 时通过 UI 工具库申请/创建窗口承载（`screen` 或容器），返回不透明 `void * content`。
- **AMS 启动应用**时，从 WMS 的窗口取 `content`（`xt_wm_window_content()`），把它作为 `create(pkg, intent, content, host)` 的第三个参数传给 runtime；runtime 只把 `content` 当不透明容器，把控件挂进去。
- **同步点**：`content` 由 WMS 持有并生命周期管理（窗口 remove 时销毁），AMS/runtime 都只引用不拥有。UI 工具库的 `screen` 不会在任何其他层出现。

```mermaid
flowchart LR
    A[AMS] -->|create(..., content, ...)| R[runtime]
    A -->|add_window| W[WMS]
    W -->|window_create| B[窗口后端]
    B -->|screen/content| W
    W -->|window_content| A
    A -->|content| R
    R -->|widget_ops → content| UIW[控件后端]
```

### 4.3 前端栈权威

AMS 的 `xt_ams_top()` / `xt_ams_depth()` / 实例状态是系统唯一权威。WMS 的窗口可见性由 AMS 生命周期事件驱动，不独立决定前台。

### 4.4 命名

C 接口一律 `xt_` 前缀、`xt_<模块>_<动作>_<对象>`；不照搬任何参考实现的 C++/Binder 命名。

### 4.5 跨应用导航：三层分离（与 Android 对齐）

跨应用跳转分三层，各管各的，避免把"页面"概念泄漏到系统层：

| 层 | 归属 | 职责 |
|---|---|---|
| 应用级 | AMS/WMS | 谁在前台、窗口归属、实例生命周期。只知道"包"，不知道页面 |
| 意图级 | `xt_intent_t` / `xt_ams_navigate()` | 声明"跳哪个包的哪个页面"，系统只负责送达 |
| 页内 | 目标应用（`page_manager` + `on_open`） | 目标应用自己解析页面并建页 |

- **意图**：`xt_intent_t { package, action(=page), flags }` —— 与 Android `Intent` 语义一致。
  便捷 API `xt_ams_navigate(package, page)` 把 `{package, action=page}` 送达前端：若实例已存在则
  `bring_to_front` + `new_intent`（原生 runtime 转发到应用的 `open`），否则新建并按 action 建入口页。
- **目标应用自管**：原生应用通过 `xt_app_t.on_open(app, page)` 自行解析页面并 `xt_page_push`；
  系统（AMS/runtime）不出现页面名。`page_manager` 仍是 app 内部 fragment 页面栈。
- **不改现有页面**：`push/pop/replace/back` 等原生页入口继续生效（桥接到 AMS），新增的是
  "意图 → 目标 app 建页" 这一可组合跨层路径。

## 5. 本期实现范围

| 项 | 本期 |
|---|---|
| 目录包 + manifest 校验 + features/permissions 记录 | 实现 |
| AMS 前台栈 + 生命周期（同步单线程） | 实现 |
| WMS token/窗口/三态/lite 模式 | 实现 |
| JSON runtime（表达式→Value、状态树、属性绑定、动作链） | 实现 |
| Feature 基本骨架（注册/查找/同步调用） | 实现 |
| UI 后端（窗口承载 + 控件） | 实现（`ui/`） |
| `.xpk` 归档、签名校验、下载安装 | 不实现 |
| 应用内多页导航 | 只留骨架 |
| 多窗口同时可见、焦点策略 | 不实现（沿用单前台） |
| 权限强制 | 不实现（只记录） |

## 6. 目录约定

```
frameworks/
├── common/        # xt_fw_types, xt_val, xt_json_strict
├── pms/           # 包发现/校验/目录 + xt_pkg 句柄
├── ams/           # 应用实例生命周期 + 前台栈
├── wms/           # 窗口 token/窗口/可见性/z序
├── feature/       # 能力代理注册表
├── runtimes/      # runtime 注册表 (xt_runtime.h)
│   └── json/      # JSON runtime（xt_json_*、xt_widget_ops）
ui/
├── wm/lvgl/       # WMS 窗口后端（屏/容器）
└── widget/lvgl/   # xt_widget_ops_t 控件后端（列表复用 xt_recycler）
```
## 7. Runtime 能力边界：JSON 与脚本（JS/WASM）

框架不绑定某一种"应用实现语言"。`xt_runtime_t` 是唯一的接入点，`appType`
决定用哪个 runtime。当前实现两种，将来可加更多：

| appType  | runtime | 形态 | 状态 |
|---|---|---|---|
| `JSON`   | `runtimes/json`   | 声明式页面 + 绑定 + 事件→动作 | 已实现 |
| `NATIVE` | `runtimes/native` | 固件内置 C 应用 | 已实现 |
| `JS`/`WASM` | 规划中 | 通用脚本/字节码虚拟机 | 未实现 |

NATIVE 应用经 `xt_pms_register_native()` 注册为包，并用 `xt_native_register_app()`
登记「包名 → 构建器 + 生命周期」；native runtime 在 AMS 启动时把 WMS 的窗口容器
交给构建器，让固件内 C 应用与 JSON 应用共享同一前台栈与窗口模型。

### 7.1 JSON runtime 能做什么

- **展示结构**：`container / row / column / label / button / input / list`
  的树形嵌套；列表行由数据源驱动，行内可用 `$item` 绑定字段。
  列表可用单个 `row` 模板，或 `rows`（以每行 `item_type` 为键映射多模板，
  例如 section header 与数据行各用一套模板）。
- **数据绑定**（单向求值，数据变化→重新求值）：
  `$state`、`$item`、`$feature`、`$text`、`$lit`、`$coalesce`。
- **事件→动作**：`click / select / change` 触发 feature 调用、状态更新、
  列表刷新；动作由 runtime 执行，页面不持有代码。
- **内容表现**：样式令牌（尺寸/间距/颜色/可见性/alert 等）由 UI 后端解释；
  业务表现（方向→图标、未接标红、姓名回退号码）通过 `$map`/`$coalesce`
  在 JSON 内声明，runtime 不出现业务字段名。
- **能力调用**：经 Feature Broker 调用宿主注册的 C 能力，参数/返回值均为
  通用 `xt_val_t`。

### 7.2 JSON runtime 不做（也不应该做）

- 任意控制流：循环、递归、用户自定义函数、异常/错误处理链。
- 复杂状态机、协议交互、定时编排、并发/异步组合。
- 自定义绘制、复杂动画脚本、像素级布局。
- 真正的双向绑定（视图修改自动回写任意表达式）；当前是"事件→显式动作"。

一旦开始给 JSON 加 `if / for / function / await`，它就在重造一个劣质 JS：
语法会长成脚本语言、工具链却缺失，体积和可维护性都劣化。这不是演进方向。

### 7.3 为什么这样切

- **声明式页面覆盖大多数场景**：列表/详情/表单/设置页，本质是"取数据、
  摆控件、点一下调能力"。这类用 JSON 表达最短、最安全、可热更新。
- **复杂业务需要真正的运行时**：拨号状态机、SIP 信令、动画脚本、算法，
  用脚本/字节码更自然，且能做双向调用（脚本调宿主能力，宿主回调脚本）。
- **两者共享同一套上层**：PMS 扫描/校验、AMS 前台栈、WMS 窗口、Feature
  Broker 对 runtime 一视同仁。切换 runtime 不改动上层，也不改动应用包格式
  的公共部分（manifest / feature 契约）。

### 7.4 共存与选择判据

- 默认用 JSON runtime；满足以下任一条时，改用脚本 runtime（JS/WASM）：
  需要条件分支之外的循环/递归；需要长期驻留的状态机；需要多次异步往返；
  需要自定义绘制或复杂动画；页面逻辑已经出现大量"伪状态变量"。
- 两种 runtime 可以同进程共存，按 `appType` 分发；前台仍由 AMS 唯一裁决。
- 脚本 runtime 的能力边界必须复用 Feature Broker，不允许绕过 PMS/AMS/WMS
  直接访问 UI 或系统接口。

### 7.5 反模式

- 在 JSON 里塞入越来越复杂的表达式/控制结构（演变成 DSL）。
- 为单个应用新增 C 字段 reader 或页面胶水（业务应在 JSON + feature 中）。
- 脚本 runtime 直接持有 LVGL 对象或绕过 WMS 建窗口。

### 7.6 同步回调契约（UI 线程执行模型）

JSON 页面的事件（`click/select/change`）在 LVGL 事件回调里**同步**触发：后端
`on_clicked` → `emit` → runtime 动作 → feature 调用，同栈执行，不排队、不跨线程。
正确性由以下不变式保证，违反任何一条即破坏契约：

1. **单线程**：LVGL、框架、feature 均在同一 UI 线程（模型 A，见宿主 loop）。
2. **feature 必须短且非阻塞**：只做本地查表/缓存/登记；耗时或异步工作通过
   `xt_ams_pump` 或事件驱动完成回调，禁止在回调内 sleep/等 IO。
3. **回调内禁止修改控件树**：动作只写 `state`、调用 feature、请求刷新；控件
   增删在下一个 `lv_timer_handler()` 周期执行，从而避开 LVGL 事件回调内
   删除/新建被点击对象的重入限制。
4. **事件参数为栈上快照**：`xt_widget_event_t` 在回调内同步消费，无悬垂指针。
