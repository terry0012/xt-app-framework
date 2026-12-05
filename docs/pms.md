# PMS（包管理系统）V1

> 状态：**Draft，待确认**。日期 2026-12-03。
> 配套：[应用包格式](app_package_format.md)、[整体架构](framework_arch.md)。

## 1. 功能说明

PMS（Package Manager）负责**发现、校验、登记**应用包，并对外提供包句柄。它不创建控件、不运行应用代码；运行时包级的校验交给对应 runtime 的 `validate`。

职责边界：

| 做 | 不做 |
|---|---|
| 经 HAL 遍历包根目录，找到每个含 `manifest.json` 的子目录 | 创建控件 / 挂 UI |
| 严格解码 + 校验 manifest（§格式文档） | 运行应用代码 |
| 登记 catalog：`count / at / find / home` | 决定前台 |
| 维护启停状态（`set_enabled`，跨重扫保留） | 管理窗口 |
| 按 `appType` 查 runtime 并调用其 `validate` 判定 launchable | — |
| 提供包内安全文件读取 `xt_pkg_read / exists` | — |

一个被拒绝的包不会中止整轮扫描：原因记录在 `xt_pms_last_error()`，继续处理剩余子目录。

## 2. 框架图

```mermaid
flowchart BT
    HAL[sdk/hal 目录·文件] --> SCAN[xt_pms_scan]
    SCAN --> READ[读 manifest.json]
    READ --> STRICT[xt_json_strict_parse 严格解码]
    STRICT --> VAL[清单 § схемы 校验]
    VAL -->|features[]| FEAT[xt_feature_find]
    VAL -->|appType| RT[xt_runtime_find + validate]
    VAL --> CATALOG[xt_pkg catalog]
    CATALOG --> AMS[AMS / launcher 查询]
    CATALOG --> READER[xt_pkg_read 安全文件读取]
```

## 3. 结构体与 API 设计

### 3.1 包句柄 `xt_pkg_t`（不透明）

PMS 拥有包；其他模块只拿 `const xt_pkg_t *` 只读句柄，**不暴露真实文件路径**。

```c
typedef struct xt_pkg xt_pkg_t;   /* 不透明，PMS-owned */

/* 通用清单字段（已校验） */
const char *  xt_pkg_name(const xt_pkg_t *);           /* "com.xt.calllog" */
const char *  xt_pkg_label(const xt_pkg_t *);          /* 字面量或 "@string/<key>" */
const char *  xt_pkg_app_type(const xt_pkg_t *);       /* "JSON" */
const char *  xt_pkg_version_name(const xt_pkg_t *);
int32_t       xt_pkg_version_code(const xt_pkg_t *);
const char *  xt_pkg_entry(const xt_pkg_t *);          /* "pages/main"；native 为空 */
bool          xt_pkg_is_home(const xt_pkg_t *);        /* intent-filter 含 action.system.HOME */
bool          xt_pkg_enabled(const xt_pkg_t *);        /* 由 xt_pms_set_enabled 控制 */
bool          xt_pkg_launchable(const xt_pkg_t *);     /* runtime validate 通过 */
const char *  xt_pkg_manifest(const xt_pkg_t *, size_t * len);

/* 包内文件访问 */
typedef enum {
    XT_PKG_OK,
    XT_PKG_NOT_FOUND,
    XT_PKG_DENIED,       /* 绝对路径、..、空段、反斜杠 */
    XT_PKG_TOO_LARGE,    /* 超出 buf_size；out_len 仍写出真实长度 */
    XT_PKG_IO,
} xt_pkg_res_t;

xt_pkg_res_t xt_pkg_read(const xt_pkg_t *, const char * relpath, void * buf, size_t buf_size, size_t * out_len);
bool         xt_pkg_exists(const xt_pkg_t *, const char * relpath);
```

**路径安全规则**（`xt_pkg_read`/`exists`）：拒绝绝对路径、`..`、空段、`.`、反斜杠、控制字符；符号链接由 HAL 拒绝；比较区分大小写。包永远无法读到自身目录之外。

### 3.2 PMS 目录 API

```c
bool    xt_pms_init(const char * root);     /* 包根目录，拷贝 */
size_t  xt_pms_scan(void);                  /* 重扫：返回条目数；幂等、enabled 按名保留 */
size_t  xt_pms_count(void);
const xt_pkg_t * xt_pms_at(size_t index);
const xt_pkg_t * xt_pms_find(const char * package);
const xt_pkg_t * xt_pms_home(void);         /* 声明 action.system.HOME 的包 */
bool    xt_pms_set_enabled(const char * package, bool enabled);
const xt_err_t * xt_pms_last_error(void);   /* 最近一次失败；code 空 = 无 */
void    xt_pms_deinit(void);
```

### 3.3 内部结构（PMS 私有，`xt_pkg_internal.h`）

```c
struct xt_pkg {
    char    root[XT_PKG_ROOT_MAX];      /* 包根目录（原生路径） */
    char    manifest[XT_PKG_MANIFEST_MAX];/* 清单原文，NUL 结尾 */
    size_t  manifest_len;
    char    name[XT_PKG_NAME_MAX];
    char    label[64];
    char    app_type[16];
    char    version_name[32];
    int32_t version_code;
    char    entry[64];
    bool    is_home, enabled, launchable, has_router;
};
```

### 3.4 常量

```c
#define XT_PMS_PKG_MAX       24    /* 目录条目上限 */
#define XT_PMS_MANIFEST_MAX  16384 /* 清单字节上限 */
#define XT_PKG_PATH_MAX      128   /* 包内相对路径上限 */
#define XT_PKG_NAME_MAX      64    /* 包名上限 */
```

### 3.5 校验流程（`xt_pms_scan` 单包）

1. 目录遍历（HAL `dir_open/next/close`），跳过非目录与 `.` 开头。
2. 读 `<dir>/manifest.json`：超 `XT_PMS_MANIFEST_MAX` → `E_LIMIT` 拒绝。
3. `xt_json_strict_parse` 严格解码（字节上限、UTF-8、重复键、深度、int32）。
4. 清单校验（见包格式文档 §4）：`package` 正则且 == 目录名、`name`、`appType`、`versionName`、`versionCode`、`minPlatformVersion ≤ 平台级别`、`router.entry ∈ pages`、`features[]` 经 `xt_feature_find`。
   - 未知顶层字段 → `OS_LOGW` 告警忽略；`x-` 前缀 → 静默忽略。
5. `xt_runtime_find(appType)`：无 runtime → `launchable=false`（`E_RUNTIME`）；有则调用 `rt->validate(pkg,&err)`。
6. 入 catalog；`enabled` 按包名从上一轮保留。

## 4. 与 runtime 的关系

PMS 只认清单的**通用字段**。runtime 专有内容（JSON 的 `pages/`、未来的 `code/app.wasm` 等）一律交给 `runtime.validate` 检查。`launchable` 是 runtime 认可的结果，`enabled` 是系统侧开关，两者独立。