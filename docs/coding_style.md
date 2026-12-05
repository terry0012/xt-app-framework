# 代码规范（frameworks / ui / sdk 新代码）

> 依据：`third_party/lvgl/docs/src/contributing/coding_style.rst` 与 `third_party/lvgl/scripts/code-format.cfg`。
> 适用于本仓库新写或重写的 C 代码。存量文件在被修改时顺带整理，不做无关的大范围重排。

## 1. 自动格式

- 格式由 astyle 决定，参数见仓库根目录 `.astylerc`（与 LVGL `code-format.cfg` 一致：K&R、4 空格缩进、`int * p` 指针居中、行宽 120）。
- 修改后运行 `scripts/format.sh <目录>`；提交前运行 `scripts/check-style.sh`，非零退出表示有文件未格式化。
- 不手工对齐与 astyle 冲突的格式；astyle 的结果即标准。

## 2. 文件模板

沿用 `third_party/lvgl/src/misc/lv_templ.{h,c}` 的分段注释，未用到的分段可以删除，顺序不变。

头文件：

```c
/**
 * @file xt_pms.h
 *
 * 一两句话说明这个模块负责什么、不负责什么。
 */

#ifndef XT_PMS_H
#define XT_PMS_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/

/*********************
 *      DEFINES
 *********************/

/**********************
 *      TYPEDEFS
 **********************/

/**********************
 * GLOBAL PROTOTYPES
 **********************/

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*XT_PMS_H*/
```

源文件分段：`INCLUDES` → `DEFINES` → `TYPEDEFS` → `STATIC PROTOTYPES` → `STATIC VARIABLES` → `MACROS` → `GLOBAL FUNCTIONS` → `STATIC FUNCTIONS`。

## 3. 命名

| 对象 | 规则 | 例 |
|---|---|---|
| 公开函数 | `xt_<模块>_<动作>[_<对象>]`，全小写下划线 | `xt_pms_scan()`、`xt_pkg_read()` |
| 模块私有函数 | `static`，不加 `xt_` 前缀 | `static bool path_is_safe(...)` |
| 跨文件但非公开 | `_xt_` 前缀，放在 `*_private.h` | `_xt_ams_stack_top()` |
| 类型 | `typedef struct/enum`，以 `_t` 结尾 | `xt_pkg_t`、`xt_pkg_res_t` |
| 枚举值、宏 | 全大写 | `XT_PKG_NOT_FOUND`、`XT_PMS_MAX_APPS` |
| 文件级变量 | 一律 `static`，不导出全局变量 | |

缩写只用 LVGL 认可的：`dsc` `param` `buf` `str` `min/max` `alloc` `ctrl` `pos`，不再新造。

## 4. 注释

**头文件里每个公开函数、类型、宏都写 Doxygen 注释**，写给调用者看：

```c
/**
 * Read one file of a package into a caller-provided buffer.
 *
 * The path is relative to the package root. Absolute paths, `..` and empty
 * segments are rejected, so a package can never read outside itself.
 * @param  pkg        package handle from `xt_pms_find()`
 * @param  relpath    path inside the package, e.g. "pages/main.json"
 * @param  buf        destination buffer
 * @param  buf_size   size of `buf` in bytes
 * @param[out] out_len  always receives the real file size, also on `XT_PKG_TOO_LARGE`
 * @return  `XT_PKG_OK` on success, otherwise the reason of the failure
 */
xt_pkg_res_t xt_pkg_read(const xt_pkg_t * pkg, const char * relpath, void * buf, size_t buf_size,
                         size_t * out_len);
```

- 先一句简述；需要细节时空一行再写。
- `@param` / `@return` 后至少两个空格；写入指针参数时标 `@param[out]`。
- 引用代码元素用反引号；函数名后加 `()`。
- 结构体成员用行尾 `/**< ... */`。
- 每个 `.c`/`.h` 文件顶部必须有 `@file`。

**源文件里的注释写“为什么”，不写“做了什么”**：

```c
/* LVGL cannot delete the active screen; load a neutral one before teardown. */
lv_screen_load(lv_obj_create(NULL));
```

- 只用 `/* ... */`，不用 `//`；`/*` 后与 `*/` 前各留一个空格。
- 必须注释的地方：所有权与释放顺序、线程/安全点约束、上限的取值理由、与直觉相反的分支、跨模块的约定。
- 不写复述代码的注释（`i++; /* increase i */`）。
- 注释与代码一律英文；文档（`docs/`）用中文。

## 5. 编码习惯

- C99；整型用 `<stdint.h>` 固定宽度类型；布尔用 `<stdbool.h>`。
- 一行只声明一个变量；变量在用到的地方声明，作用域尽量小。
- 所有可能失败的分配、IO、外部调用都检查返回值；多步资源申请用 `goto` 统一清理，失败路径要释放已申请的资源并留日志。
- 不用魔数：上限、尺寸、超时写成带注释的命名常量。
- 函数单一职责；非公开 API 一律 `static`。
- 不在 `frameworks/**` 里 include `lvgl/`，也不出现 `lv_` 符号（见 [框架接口](framework_interfaces.md)）。

## 6. 检查清单（每次交付自查）

1. `scripts/check-style.sh frameworks ui` 通过。
2. 新增头文件里每个公开符号都有 Doxygen 注释。
3. `grep -rn "lvgl\|lv_" frameworks/` 为空。
4. 以 `-Wall -Wextra -Werror` 编译通过。
5. ASAN/LSan 下测试无报告。
