# 框架测试规范 V1

> 状态：**Draft**。日期 2026-12-05。配套 [整体架构](framework_arch.md)、[代码规范](coding_style.md)。

## 1. 为什么需要单独一套

`frameworks/**` 的核心不变量是**不依赖任何 UI 工具库**。仓库自带的 Unity
（`third_party/lvgl/tests/unity`）通过 `unity_support.h` 包含 `lvgl.h`，必须链接
LVGL/SDL 才能编译。如果框架测试也用它，"框架不依赖 LVGL" 就无法被测试本身证明。

因此框架测试**沿用 LVGL 单元测试的写法，但使用一份自带的轻量测试头**：

| 维度 | 仓库其它测试 | 框架测试 |
|---|---|---|
| 断言/运行器 | `third_party/lvgl/tests/unity` | `tests/frameworks/xt_unittest.h`（无外部依赖） |
| 链接 | `COMMON_LIBS`（含 lvgl/SDL） | 仅框架源 + cJSON + Linux HAL |
| 构建 | `tests/CMakeLists.txt` + CTest | `tests/frameworks/run.sh` |
| 写法 | Unity | **完全一致**（见 §3） |

两者 API 名称一致（`UNITY_BEGIN`/`RUN_TEST`/`UNITY_END`、`TEST_ASSERT_*`、`setUp`/`tearDown`），
从 LVGL/Unity 迁过来的人无需换脑。

## 2. 目录与文件

```
tests/frameworks/
├── xt_unittest.h       # 轻量断言/运行器（无 lvgl 依赖）
├── xt_fakes.h/.c       # 共享 fake：WMS/widget 后端、calllog feature、bringup/teardown
├── xt_test_os.c        # 共享平台桩：静默 os_log
├── run.sh              # 构建并运行本目录全部 test_*.c
├── test_xt_common.c    # 值树 + 严格解码
├── test_xt_pms.c       # 扫描/native 注册/查找/enabled/安全读
├── test_xt_wm.c        # 三态可见性/回调/级联移除
├── test_xt_ams.c       # 实例与前台栈/finish/back/stop
├── test_xt_json.c      # 绑定求值 $state/$item/$text/$coalesce/$feature
└── test_xt_load.c      # 跨模块：launcher(native)/calllog(json) 双路径端到端
```

- **一个模块一个文件**：`test_xt_common.c`、`test_xt_pms.c`、`test_xt_ams.c` …
- **跨模块链路**放 `test_xt_<场景>.c`（如 `test_xt_load.c` 覆盖 native/JSON 两条加载路径）。
- 不要把所有东西塞进一个 `main`；每个行为是一个独立 `TEST`。

## 3. 编写约定（与 LVGL/Unity 一致）

```c
#include "xt_unittest.h"
#include "xt_pms.h"

static xt_val_pool_t * pool;

void setUp(void)    { pool = xt_val_pool_create(65536); TEST_ASSERT_NOT_NULL(pool); }
void tearDown(void) { xt_val_pool_destroy(pool); pool = NULL; }

void test_something(void)          /* 一个行为一个函数，命名 test_<行为> */
{
    TEST_ASSERT_EQUAL_INT(3, 1 + 2);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_something);
    return UNITY_END();
}
```

硬性规则：

1. **`setUp`/`tearDown` 必写**，在 `setUp` 里把被测模块恢复到已知状态
   （`xt_pms_deinit` / `xt_ams_deinit` / `xt_wm_deinit` / `xt_*_reset`），保证用例相互隔离。
2. **一个 `TEST` 只验证一个行为**；断言失败只跳过本用例，其余继续。
3. **断言用 `TEST_ASSERT_*`，禁止裸 `printf` + `return`**。当前支持的宏：
   `TEST_ASSERT_TRUE/FALSE`、`TEST_ASSERT_NOT_NULL/NULL`、
   `TEST_ASSERT_EQUAL_INT`、`TEST_ASSERT_EQUAL_STRING`、`TEST_ASSERT_TRUE_MESSAGE`。
   需要新断言时先扩展 `xt_unittest.h`，不要在测试里临时写 `if(...) printf`。
4. **不触碰模块内部结构**：通过公开 API 或 fake 后端观察行为，不 `#include` 私有头去读静态变量。
5. 退出码：`UNITY_END()` 有失败即返回非零，供 CI 判断。
6. 测试文件也要过 `-Wall -Wextra -Werror`。

## 4. 假后端（fakes）

跨模块测试不拉起真实 UI，而是注册 fake 后端并断言其记录：

- `xt_fakes_register_wms()` — 假窗口后端（`xt_wm_backend_t`，lite 模式）。
- `xt_fakes_register_widget()` — 假控件后端（`xt_widget_ops_t`），记录创建的控件数、
  文本、列表行数，并保存事件回调以便 `xt_fakes_fire_select(index)` 主动触发。
- `xt_fakes_register_calllog_feature()` — `phone.calllog`（`entries` 查询 + `open` 调用），
  `open` 的参数索引由 `xt_fakes_open_index()` 读出。
- `xt_fakes_reset()` — 清空全部记录，在 `setUp()` 里调用。

新增一个 fake 时：加到 `xt_fakes.{h,c}`，暴露最小断言接口，不要在每个测试文件里各写一份。

## 5. 运行

```sh
tests/frameworks/run.sh                 # 构建并运行全部
tests/frameworks/run.sh test_xt_load.c  # 只跑一个
```

`run.sh` 以 `-std=c99 -Wall -Wextra -Werror` 编译每个 `test_*.c`，链接全部
`frameworks/**/*.c` + `cJSON` + Linux HAL，逐个执行；任一失败则整体退出码非零。
需要在仓库根目录运行（示例包路径为相对路径 `examples/apps`）。

## 6. 与 LVGL Unity 测试的边界

- **框架层（`frameworks/**`）** → 本规范的轻量 harness，`tests/frameworks/`。
- **UI / 集成层（`ui/**`，涉及真实 LVGL 绘制）** → 继续用仓库 Unity +
  `tests/CMakeLists.txt`，因为这类测试本就需要 LVGL。
- 两套互不替代：框架测试证明"逻辑正确且不依赖 UI 库"，UI 测试证明"真实绘制正确"。