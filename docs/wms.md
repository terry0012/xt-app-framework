# WMS（窗口管理）V1

> 状态：**Draft，待确认**。日期 2026-12-03。
> 配套：[AMS](ams.md)、[整体架构](framework_arch.md)。

## 1. 功能说明

WMS 管理**窗口**：token（窗口分组）、窗口、三态可见性、z 序、输入开关。它不知道应用生命周期（那是 AMS），也不知道业务内容（那是 runtime）——只回答「哪些窗口存在、怎么叠、可见性多少、谁收输入」。

职责边界：

| 做 | 不做 |
|---|---|
| token（按包分组，移除级联删窗口） | 应用生命周期 |
| 窗口创建/销毁、类型（应用/系统/toast/弹窗） | 绘制业务控件 |
| 三态可见性（VISIBLE/HOLD/GONE） | 能力实现 |
| z 序（raise）、输入开关 | 布局计算 |
| 后端注册（`xt_wm_backend_t`）与模式选择（lite/composite） | — |

**UI 工具库同步（关键）**：窗口后端（如 LVGL）在 `window_create` 时申请/创建窗口承载（`screen` 或容器），返回**不透明 `void * content`**。WMS 持有 `content` 的生命周期；AMS/runtime 只引用不拥有。`content` 是 AMS 启动应用时传给 runtime 的**同一句柄**——这是 WMS/AMS/UI 工具库三者同步的唯一通道（见 [架构 §4.2](framework_arch.md)）。

## 2. 框架图

```mermaid
flowchart BT
    AMS[frameworks/ams] -->|add/remove/visibility| WMS[frameworks/wms]
    WMS -->|注册后端| WMB[xt_wm_backend_t]
    WMB -.实现.- UIM[ui/backend 窗口后端]
    UIM --> TK[UI 工具库 lvgl]
    RT[runtimes/json] -->|挂控件| WMS
    RT -->|window_content 容器| RTW[控件后端]
    SYS[系统窗口：状态栏·软键条·弹窗] --> WMS
```

### 两种模式，一套上层接口

| 模式 | 窗口呈现 | 输入 | 本期 |
|---|---|---|---|
| `XT_WM_MODE_LITE` | 后端同进程直接给出容器句柄，控件树共享 | 直接命中测试 | **实现** |
| `XT_WM_MODE_COMPOSITE` | 每窗口自带 buffer，后端合成后呈现 | 每窗口一条输入通道 | 接口保留，不实现 |

模式由后端能力决定：后端声明 `caps`，WMS 选模式并报 `xt_wm_mode()`。上层调用方式两模式完全相同。

## 3. 结构体与 API 设计

### 3.1 类型与可见性

```c
typedef enum {
    XT_WIN_APPLICATION = 1,    /* 应用主窗口，必须挂 token */
    XT_WIN_SYSTEM = 1000,      /* 状态栏、软键条 */
    XT_WIN_TOAST = 1001,       /* 短暂提示 */
    XT_WIN_DIALOG = 1002,      /* 模态弹窗 */
} xt_win_type_t;

typedef enum {
    XT_WIN_VISIBLE = 0,   /* 显示、raise、收输入 */
    XT_WIN_HOLD = 1,      /* 仍显示、不 raise、不收输入、不通知应用 */
    XT_WIN_GONE = 2,      /* 隐藏；控件保留 */
} xt_win_visibility_t;

typedef enum {
    XT_WM_CAP_LITE = 1 << 0,       /* 同进程容器句柄 */
    XT_WM_CAP_COMPOSITE = 1 << 1,  /* 每窗口 buffer + 帧调度 */
} xt_wm_caps_t;

typedef enum { XT_WM_MODE_LITE, XT_WM_MODE_COMPOSITE } xt_wm_mode_t;

typedef struct xt_wm_token xt_wm_token_t;    /* 不透明 */
typedef struct xt_wm_window xt_wm_window_t;  /* 不透明 */
```

**可见性回调**：仅在窗口 `VISIBLE`/`GONE` 变化时通知（`xt_wm_visibility_cb_t`）；`HOLD` 不触发，避免切换时应用被无意义重绘。

### 3.2 后端接口

```c
typedef struct xt_wm_backend {
    const char * name;             /* e.g. "lvgl" */
    int32_t version;               /* 后端接口版本，当前 1 */
    uint32_t caps;                 /* XT_WM_CAP_* 位或 */

    bool (*init)(xt_wm_mode_t mode, xt_err_t * err);
    void (*deinit)(void);

    void * (*window_create)(xt_win_type_t type, const char * package, xt_err_t * err);
    void (*window_destroy)(void * window);

    /* lite：应用挂控件的容器（AMS→runtime 的 content 即此处返回） */
    void * (*window_content)(void * window);

    void (*window_set_visibility)(void * window, xt_win_visibility_t visibility);
    void (*window_raise)(void * window);
    void (*window_set_input)(void * window, bool enabled);
    void (*window_set_rect)(void * window, int32_t x, int32_t y, int32_t w, int32_t h);

    /* composite 专用；lite 后端填 NULL */
    const xt_wm_compose_ops_t * compose;
} xt_wm_backend_t;

/* composite 钩子（本期仅声明） */
typedef struct xt_wm_compose_ops {
    void * (*surface)(void * window);
    bool   (*begin_frame)(void * window, void ** draw_ctx);
    void   (*end_frame)(void * window, bool dirty);
    void * (*input_channel)(void * window);
    void   (*on_size_changed)(void * window, int32_t w, int32_t h);
} xt_wm_compose_ops_t;
```

### 3.3 公开 API

```c
bool xt_wm_register_backend(const xt_wm_backend_t * backend);  /* init 前 */
bool xt_wm_init(xt_err_t * err);        /* 选 lite；composite 本期拒绝 */
void xt_wm_deinit(void);
xt_wm_mode_t xt_wm_mode(void);

xt_wm_token_t * xt_wm_add_token(const char * package);     /* 一包最多一个 token */
xt_wm_token_t * xt_wm_find_token(const char * package);
void xt_wm_remove_token(xt_wm_token_t * token);            /* 级联删窗口 */

xt_wm_window_t * xt_wm_add_window(xt_wm_token_t * token, xt_win_type_t type, xt_err_t * err);
void xt_wm_remove_window(xt_wm_window_t * window);

void xt_wm_set_token_visibility(xt_wm_token_t * token, xt_win_visibility_t visibility);
void xt_wm_set_window_visibility(xt_wm_window_t * window, xt_win_visibility_t visibility);
xt_win_visibility_t xt_wm_window_visibility(const xt_wm_window_t * window);

void * xt_wm_window_content(xt_wm_window_t * window);      /* lite：容器句柄 */
void xt_wm_window_set_input(xt_wm_window_t * window, bool enabled);
void xt_wm_window_set_rect(xt_wm_window_t * window, int32_t x, int32_t y, int32_t w, int32_t h);
void xt_wm_window_set_visibility_cb(xt_wm_window_t * window, xt_wm_visibility_cb_t cb, void * user_data);
const char * xt_wm_window_package(const xt_wm_window_t * window);

void xt_wm_dump(void);
```

### 3.4 生命周期映射（AMS 事件 → WMS 动作）

| AMS 生命周期 | WMS 动作 |
|---|---|
| create | `add_token` + `add_window(APPLICATION)`；新窗口初始 **GONE**（防止未就绪闪烁） |
| resume | `set_token_visibility(VISIBLE)`（也会 raise） |
| pause | `set_token_visibility(HOLD)`——仍显示、不 raise、不通知应用 |
| stop | `set_token_visibility(GONE)` |
| destroy | `remove_window` + `remove_token`（级联） |

### 3.5 常量

```c
#define XT_WM_TOKEN_MAX    16   /* 同时运行包上限 */
#define XT_WM_WINDOW_MAX   32   /* 全部窗口上限 */
#define XT_WM_MATCH_PARENT (-1) /* 宽高取父级 */
```

## 4. 与 UI 工具库的关系

- `frameworks/wms` 不 include 任何 UI 工具库头；`xt_wm_backend_t` 里的 `void *` 句柄（root/window/content）都是后端私有。
- LVGL 后端实现：`window_create` 时创建 `lv_obj` 容器（screen/父子容器），`window_content` 返回它；控件后端经 `xt_widget_ops_t` 把控件挂进这个容器。
- 合成模式（composite）钩子已声明，本期后端不填 → WMS 拒绝以 composite 启动，保证上层永不感知实现细节。