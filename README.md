# xt_frameworks

A small, UI-toolkit-independent application framework for embedded devices:

```
PMS  (package manager)      scan / validate / catalog application packages
AMS  (activity manager)     instances + foreground stack
WMS  (window manager)       windows, tokens, 3-state visibility
Runtime registry            one runtime per appType (JSON, native, ...)
Feature broker              controlled capability calls returning a generic Value
```

It carries **no LVGL / no UI dependency**. Rendering is delegated through two
backend interfaces: `xt_wm_backend_t` (window) and `xt_widget_ops_t` (widgets).
A UI toolkit (LVGL, or a fake in tests) registers those; the framework only
talks to the abstractions.

Applications come in two kinds:

- **JSON packages** — a directory with `manifest.json` + page JSON, executed by
  the built-in JSON runtime (`appType == "JSON"`).
- **Native apps** — compiled in, registered from code with
  `xt_pms_register_native(...)` and served by the native runtime
  (`appType == "NATIVE"`).

## Layout

```
frameworks/
  common/     xt_fw_types  xt_val (arena value tree)  xt_json_strict (decoder)
  pms/        xt_pkg  xt_pms
  wms/        xt_wm
  ams/        xt_ams
  feature/    xt_feature
  runtimes/   xt_runtime  json/ (xt_json_expr, xt_json_runtime, xt_widget_ops)
              native/ (xt_native_runtime)
platform/     hal/ hal_storage.h + hal_base.h + storage-only registry
              os/  os_api.h (os_log only, used for warnings)
              linux/ reference POSIX storage backend
third_party/cJSON/   vendored, read-only (MIT)
docs/         framework_arch / pms / ams / wms / app_package_format /
              coding_style / testing
examples/apps/com.xt.calllog/   sample JSON package used by tests
tests/frameworks/               Unity-style unit tests (no LVGL)
```

## Platform contract

The framework needs only two things from the host:

- `hal_storage_get_ops()` returning a `hal_storage_ops_t` with at least
  `read_file`, `file_exists`, `dir_open/dir_next/dir_close`.
- `os_log(level, tag, fmt, ...)` for diagnostics (can be a no-op).

By default CMake embeds a minimal registry plus a Linux/POSIX storage backend
(`XT_FW_EMBED_PLATFORM=ON`). On a product, set it `OFF` and compile your BSP's
`hal_storage` implementation into the app instead.

## Build & test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

or, without CMake:

```sh
tests/frameworks/run.sh              # builds & runs every test headless
tests/frameworks/run.sh test_xt_load.c
```

Tests are Unity-style (`setUp`/`tearDown`, `test_<behavior>`, `TEST_ASSERT_*`,
`UNITY_BEGIN`/`RUN_TEST`/`UNITY_END`) but use a dependency-free harness
(`tests/frameworks/xt_unittest.h`) so they prove the "no UI dependency" claim.
See [docs/testing.md](docs/testing.md).

## Using it from a host project

Vendor as a git submodule and add its include dirs + static library:

```sh
git submodule add <this-repo-url> third_party/xt_frameworks
```

```cmake
set(XT_FW_EMBED_PLATFORM OFF CACHE BOOL "" FORCE)   # host provides HAL
set(XT_FW_BUILD_TESTS     OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/xt_frameworks)
target_link_libraries(your_app PRIVATE xt_frameworks)
```

Boot order:

```c
xt_pms_init("<apps-root>");
xt_pms_register_native("com.xt.launcher", "Launcher", "NATIVE", true);
xt_pms_scan();
xt_ams_init();                      /* after PMS + WMS backend are ready */
xt_ams_start_package("com.xt.launcher", &err);
/* main loop */ xt_ams_pump(now_ms);
```

Registering a runtime:

```c
xt_native_runtime_register();       /* appType "NATIVE" */
xt_json_runtime_register();         /* appType "JSON"   */
xt_json_runtime_set_text_cb(text);  /* "@string/<key>" resolver */
```

## Design documents

- [docs/framework_arch.md](docs/framework_arch.md) — layering, boundaries
- [docs/pms.md](docs/pms.md) · [docs/ams.md](docs/ams.md) · [docs/wms.md](docs/wms.md)
- [docs/app_package_format.md](docs/app_package_format.md) — manifest & page schema
- [docs/coding_style.md](docs/coding_style.md) · [docs/testing.md](docs/testing.md)

## License

Third-party `cJSON` is MIT (see `third_party/cJSON/LICENSE`). The project
license is to be decided before publishing.
