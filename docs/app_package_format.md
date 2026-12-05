# 应用包格式 V1

> 状态：**Draft，待确认**。日期 2026-12-03。
> 配套：[PMS](pms.md)、[整体架构](framework_arch.md)。

## 1. 功能说明

一个应用 = 一个包。包里有一份**与 runtime 无关的通用清单**（`manifest.json`）+ **交给具体 runtime 的内容**（JSON 应用的页面文件等）。PMS 只读通用清单，并按 `appType` 把包交给对应 runtime 校验运行；将来接入 Wasm/JS 等 runtime 时不改动 PMS。

**不变量**：新增一个包不需要新 C 文件、不需要改任何注册清单；包目录与清单自身自描述。

## 2. 包目录结构

```
<包根>/                            # 目录名 == manifest.package 末段
├── manifest.json                  # 通用清单（≤ 16 KiB）
├── pages/                         # JSON runtime 内容
│   └── <页面路径>/<component>.json
├── i18n/                          # 可选：<locale>.json（扁平 key→string）
└── META-INF/                      # 预留：摘要与签名（V1 不校验）
    ├── DIGEST.json
    ├── SIGNATURE
    └── CERT.pem
```

## 3. 上限

| 项 | 上限 |
|---|---|
| `manifest.json` | 16 KiB |
| 单个页面文件 | 64 KiB |
| 单个 i18n 文件 | 32 KiB |
| 页面数 | 16 |
| 语言数 | 8 |
| 包内单个路径 | 128 字节 |
| 目录包总大小 | 1 MiB |

## 4. manifest.json

```json
{
  "package": "com.xt.calllog",
  "name": "@string/app_name",
  "appType": "JSON",
  "versionName": "1.0.0",
  "versionCode": 1,
  "minPlatformVersion": 1,
  "icon": "common/icon.png",
  "router": {
    "entry": "pages/main",
    "pages": {
      "pages/main": {"component": "index", "launchMode": "singleTask"}
    }
  },
  "features": [
    {"name": "phone.calllog", "version": 1}
  ],
  "permissions": ["calllog.read"],
  "intent-filter": {"actions": []},
  "i18n": {"default": "en"}
}
```

`intent-filter.actions` 含 `"action.system.HOME"` 的包即桌面（栈底常驻，不可 finish）。

| 字段 | 必需 | 规则 |
|---|---|---|
| `package` | 是 | 前缀 `com.xt.`，整体匹配 `^com\.xt(\.[a-z][a-z0-9_]*)+$`，长度 ≤ 63，**必须等于目录名**；同时作为应用 id |
| `name` | 是 | 显示名：字面量或 `@string/<key>` |
| `appType` | 是 | `"JSON"`；`"NATIVE"` 保留给编译进固件的应用；未来可有 `"WASM"`/`"JS"`。按此选 runtime |
| `versionName` | 是 | 展示版本号，≤ 31 |
| `versionCode` | 是 | 正整数（int32），升级必须递增 |
| `minPlatformVersion` | 是 | 平台 API 级别；大于当前平台级别拒绝。runtime 格式版本也由它表达 |
| `icon` | 否 | 包内相对路径 |
| `router.entry` | JSON 时必需 | 必须是 `router.pages` 的一个键 |
| `router.pages` | JSON 时必需 | 页面路径 → `{component, launchMode}`；页面文件 `<页面路径>/<component>.json` |
| `router.pages.*.launchMode` | 否 | `singleTask`（默认）；其余预留 |
| `features` | 否 | 数组 `{name, version}`；`version` 可选默认 1；经 feature 注册表校验 |
| `permissions` | 否 | 声明权限；V1 只记录不强制 |
| `intent-filter.actions` | 否 | 字符串数组；`action.system.HOME` 表示桌面 |
| `priority` | 否 | `low/middle/high/persistent`；V1 只记录 |
| `i18n.default` | 有 i18n 目录时必需 | 默认语言，`i18n/<locale>.json` 必须存在 |

**严格性**：

- 重名键、类型错误、缺少必需字段、超出上限 → 拒绝该包。
- 规范未定义字段 → 忽略，记一条**警告日志**；`x-` 前缀字段 → 静默忽略。
- 必需字段缺失仍报错，日志补上「拼错可选字段静默失效」盲区；以后格式加新字段，旧固件不拒包。

## 5. 页面文件（JSON runtime）

`pages/<name>.json` 只描述一个页面，不含包元数据：

```json
{
  "format_version": 1,
  "state": {"filter": {"type": "int32", "initial": -1, "min": -1, "max": 2}},
  "view": { "...": "节点树（控件 kind/属性/绑定表达式）" },
  "softkeys": [ { "...": "..." } ]
}
```

- 应用内多页导航本期**只留骨架**：manifest 有 `pages` 与 `entry`，实例页面栈本期只有 entry 一页。
- 预留（出现即拒绝加载）：动作 `navigate`/`back`、表达式 `$param`。
- 应用间跳转走 Feature：`phone.navigation.push {"package": "com.xt.contacts"}`。

## 6. i18n

- `i18n/<locale>.json` 是扁平 `key → string`；locale 用 BCP 47 简写（`en`、`zh-CN`）。
- `{"$text": "key"}` 与 `@string/key` 查找顺序：当前语言 → 包默认语言 → 系统字符串表。
- 加载期检查：页面引用的每个 key 必须在包默认语言或系统字符串表中存在，否则拒绝该包。
- 语言切换后 runtime 重求值所有 `$text` 绑定。

## 7. 资源

- 属性中写 `@res/<路径>` 引用资源，如 `"src": "@res/icon.png"`。
- runtime 永远拿不到绝对路径，只能经 `xt_pkg_read(pkg, "res/icon.png", ...)` 访问；路径规范化，越出包根拒绝。
- V1 支持 PNG/BMP；字体沿用系统字体。

## 8. 按 runtime 分发

```mermaid
flowchart LR
    S[PMS 扫描包根目录] --> M[读并校验 manifest.json 通用字段 §4]
    M --> R{runtime 已注册?}
    R -- 否 --> X[登记不可启动 E_RUNTIME]
    R -- 是 --> V[runtime.validate 校验 pages/ 等专有内容]
    V --> C[写入 catalog]
    C --> A[AMS launch → runtime.create]
```

PMS 只认通用字段；runtime 专有内容（JSON 的 `pages/`、未来 `code/app.wasm`）交给该 runtime 的 `validate`。

## 9. 签名与完整性（预留）

- `META-INF/DIGEST.json`：`{"algorithm":"sha256","files":{...}}`，覆盖包内除 `META-INF/` 外的全部文件。
- `META-INF/SIGNATURE` + `CERT.pem`：签名与其证书。
- **V1**：内置目录包按所在位置（只读 `apps/`）信任，不要求签名；未来 `.xpk` 安装路径必须校验签名。

## 10. 权限（V1 只记录）

`permissions` 本期只记录，供审计展示。预留的强制方式：Feature 的每个 query/op 声明所需权限，runtime 调用前检查包已声明并被授予。

## 11. 本期包

| 包名 | runtime | 页面 |
|---|---|---|
| `com.xt.launcher` | json | `main` |
| `com.xt.calllog` | json | `main` |
| `com.xt.contacts` | json | `main`（编辑面板为同页覆盖层） |
| `com.xt.demo_board` | json | `main`；验证新增应用零 C 代码 |

## 12. 已确认

1. V1 只实现目录包；`.xpk` 容器编码后续定。
2. 一个包 = 一个应用，包名即应用 id；native 应用注册进 PMS 也必须有包名。
3. 应用内多页导航本期只留骨架。
4. 包名统一前缀 `com.xt.`。
5. 权限本期只记录。
6. 未知字段忽略并警告；`x-` 前缀静默。