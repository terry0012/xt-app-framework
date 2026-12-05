# AMS（应用管理）V1

> 状态：**Draft，待确认**。日期 2026-12-03。
> 配套：[WMS](wms.md)、[PMS](pms.md)、[整体架构](framework_arch.md)。

## 1. 功能说明

AMS（Activity Manager）管理**应用实例**及其生命周期，并持有**前台栈**——栈是系统唯一的前台权威。

职责边界：

| 做 | 不做 |
|---|---|
| 实例生命周期：`INIT → CREATED → STARTED → RESUMED ↔ PAUSED → STOPPED → DESTROYED` | 窗口管理（交给 WMS） |
| 前台栈唯一权威（`top / depth`） | 绘制 |
| 启动/切换/返回/回 HOME/停止 | 能力实现（交给 Feature） |
| 把包名→runtime 路由，驱动 `create/start/resume/pause/stop/destroy` | 包校验（交给 PMS） |
| 在生命周期节点向 WMS 发布窗口事件 | — |
| 每主循环轮驱动前台 runtime 的 `pump` | — |

**单进程语义**：所有过渡**同步完成**；包是单例——已存在的实例移动到栈顶并通过 `new_intent` 收新意图，不重建。

**前台切换顺序**（窗口始终有可见物）：`pause 旧 → create/start/resume 新 → stop 旧`。

## 2. 框架图

```mermaid
flowchart BT
    PMS[frameworks/pms] -->|search pkg| AMS[frameworks/ams]
    AMS -->|生命周期事件 add/remove/visibility| WMS[frameworks/wms]
    AMS -->|create/start/resume/pause/stop/destroy| RT[runtime 注册表]
    RT -->|按 appType| RJSON[runtimes/json]
    AMS -->|每轮 pump| RJSON
```

```mermaid
stateDiagram-v2
    [*] --> INIT
    INIT --> CREATED: create 成功
    CREATED --> STARTED: start
    STARTED --> RESUMED: resume
    RESUMED --> PAUSED: 前台被切走
    PAUSED --> RESUMED: 回到前台
    PAUSED --> STOPPED: stop
    STOPPED --> DESTROYED: destroy
    DESTROYED --> [*]
```

## 3. 结构体与 API 设计

### 3.1 意图 `xt_intent_t`

```c
typedef struct {
    char package[XT_PKG_NAME_MAX];   /* 目标包名 */
    char action[32];                 /* 可选动作，如 "view" */
    uint32_t flags;                  /* 预留，0 */
} xt_intent_t;
```

### 3.2 生命周期状态与启动结果

```c
typedef enum {
    XT_APP_INIT, XT_APP_CREATED, XT_APP_STARTED, XT_APP_RESUMED,
    XT_APP_PAUSED, XT_APP_STOPPED, XT_APP_DESTROYED,
} xt_app_state_t;

typedef enum {
    XT_AMS_OK,                 /* 已启动，现在在前台 */
    XT_AMS_ALREADY_TOP,        /* 已是前台；意图已交付 */
    XT_AMS_BROUGHT_FRONT,      /* 存量实例移到前台 */
    XT_AMS_NOT_FOUND,          /* 未知包 */
    XT_AMS_DISABLED,           /* 包禁用或不可启动 */
    XT_AMS_NO_RUNTIME,         /* 该 appType 无 runtime */
    XT_AMS_FULL,               /* 栈满 */
    XT_AMS_FAILED,             /* 创建失败；见错误报告 */
} xt_ams_res_t;
```

### 3.3 公开 API

```c
bool xt_ams_init(void);                       /* 前置：PMS、WMS 已初始化 */
void xt_ams_deinit(void);

xt_ams_res_t xt_ams_start(const xt_intent_t * intent, xt_err_t * err);
xt_ams_res_t xt_ams_start_package(const char * package, xt_err_t * err);

bool xt_ams_finish(void);                     /* 结束前台，回到栈下；HOME 不可 finish */
void xt_ams_back(void);                       /* back 键：runtime 不消费则 finish */
void xt_ams_back_to_home(void);               /* 结束 HOME 之上的所有实例 */

bool xt_ams_stop_package(const char * package); /* 栈中任意位置停止；HOME 不可 */

xt_app_instance_t * xt_ams_top(void);         /* 前台实例或 NULL */
size_t xt_ams_depth(void);
const char * xt_ams_package(const xt_app_instance_t * app);
xt_app_state_t xt_ams_state(const xt_app_instance_t * app);

void xt_ams_pump(uint32_t now_ms);            /* 每主循环轮驱动前台 runtime */
void xt_ams_dump(void);
```

### 3.4 实例与前台切换语义

- `xt_ams_init`：栈置空；HOME 由第一次 `xt_ams_start_package(home)` 建立，栈底常驻。
- `xt_ams_start`：目标已是栈顶 → `XT_AMS_ALREADY_TOP`；已存在非栈顶 → 移到栈顶（`XT_AMS_BROUGHT_FRONT`）；不存在 → 新建实例走全生命周期。
- 新建实例流程：
  1. `xt_pms_find(package)` → 无：`XT_AMS_NOT_FOUND`；`!enabled || !launchable`：`XT_AMS_DISABLED`。
  2. `xt_runtime_find(appType)` → 无：`XT_AMS_NO_RUNTIME`。
  3. WMS：`add_token(package)` + `add_window(application)`，取 `content = xt_wm_window_content(window)`。
  4. `runtime->create(pkg, intent, content, host, &err)` → 失败：`XT_AMS_FAILED`。
  5. `pause` 旧前台 → `start` 新 → `resume` 新 → `stop` 旧前台（若不再需要）。
  6. 窗口可见性：新实例 `VISIBLE`，旧实例 `HOLD`/`GONE` 由 WMS 语义决定。

### 3.5 runtime host（AMS 提供给 runtime 的服务）

```c
typedef struct {
    void * context;
    bool  (*is_foreground)(void * context);
    void  (*request_finish)(void * context);
    bool  (*request_start)(void * context, const xt_intent_t * intent);
    void  (*softkeys_changed)(void * context);
} xt_rt_host_t;
```

- `request_finish`：runtime 想结束自身（如完成动作）→ AMS `finish`。
- `request_start`：应用间跳转 → AMS `start` 新意图。

### 3.6 常量

```c
#define XT_AMS_STACK_MAX  8   /* 前台栈深度上限（含 HOME） */
```

## 4. 与 WMS 的同步（screen 上下文）

AMS 启动应用时**不碰任何 UI 细节**：从 WMS 窗口取不透明 `content`（`xt_wm_window_content()`），把它传给 `runtime->create`。窗口由 WMS 生命周期管理（窗口 remove 时销毁 `content`），AMS/runtime 都只引用不拥有。详见 [整体架构 §4.2](framework_arch.md)。