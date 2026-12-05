# xt-app-framework

A small application framework for embedded devices:

```
PMS  (package manager)      scan / validate / catalog application packages
AMS  (activity manager)     instances + foreground stack
WMS  (window manager)       windows, tokens, 3-state visibility
Runtime registry            one runtime per appType (JSON, native, ...)
Feature broker              controlled capability calls returning a generic Value
```

It has **no UI-toolkit dependency**: rendering is delegated through two
interfaces — `xt_wm_backend_t` (windows) and `xt_widget_ops_t` (widgets). An
LVGL backend (or a fake one in tests) registers those; the framework only talks
to the abstractions.

It has **no OS/HAL abstraction layer** either. Package storage uses plain POSIX
(`fopen`/`fread`, `opendir`/`readdir`, `stat`), which Linux and NuttX both
provide. Logging goes through `common/xt_log.h`, a no-op unless `XT_FW_DEBUG`
is defined. There is nothing platform-specific to port.

## Layout

```
common/      xt_fw_types  xt_val (arena value tree)  xt_json_strict  xt_log
pms/         xt_pkg  xt_pms
wms/         xt_wm
ams/         xt_ams
feature/     xt_feature
runtimes/    xt_runtime
  json/        xt_json_expr  xt_json_runtime  xt_widget_ops  xt_json_runtime.h
  native/      xt_native_runtime
docs/        framework_arch / pms / ams / wms / app_package_format /
             coding_style / testing
examples/apps/com.xt.calllog/   sample JSON package used by tests
tests/       Unity-style unit tests + fakes + harness (no LVGL)
  vendor/cJSON/   test-only cJSON copy (MIT), never installed
```

Module directories are their own include roots (`#include "xt_pms.h"`), so a
host simply adds them to its include path — the repository imposes no extra
`include/xtfw/` prefix layer.

## Dependencies

- libc + POSIX only for the framework itself.
- **cJSON** is required: manifests are JSON, so the package validator needs a
  parser in every configuration. It is **not vendored for production** — the
  host supplies one shared copy (recommended: also reused by its UI layer) to
  avoid two copies in one binary.

cJSON resolution order (CMake):

1. an existing target — `-DXT_FW_CJSON_TARGET=cJSON` (default);
2. a source directory — `-DXT_FW_CJSON_DIR=/path/to/cJSON`;
3. otherwise `FetchContent` from cJSON `v1.7.18` (standalone/CI).

Tests use `tests/vendor/cJSON` so this repository's suite builds offline; that
copy is never part of the installed library.

`-DXT_FW_JSON=OFF` builds the framework without the JSON **page** runtime
(native apps only). The test suite requires `XT_FW_JSON=ON`.

Future runtimes (wasm, quickjs, …) are expected to be added as **optional
modules** with their own dependency, disabled by default.

## Build & test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

or without CMake:

```sh
tests/run.sh                 # build & run every test headless
tests/run.sh test_xt_load.c  # one test
```

Tests use a dependency-free Unity-style harness (`tests/xt_unittest.h`):
`setUp`/`tearDown`, `test_<behavior>`, `TEST_ASSERT_*`, `UNITY_BEGIN` /
`RUN_TEST` / `UNITY_END`. See [docs/testing.md](docs/testing.md).

## Using it from a host project

```sh
git submodule add git@github.com:terry0012/xt-app-framework.git frameworks/xt-apps
```

```cmake
set(XT_FW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/cJSON)      # provides the target cjson
# cJSON upstream exports no include dirs, so point at its headers:
set(XT_FW_CJSON_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/cJSON)
add_subdirectory(frameworks/xt-apps)     # reuses the target (cJSON/cjson/...)
target_link_libraries(your_app PRIVATE xt_app_framework)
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

Registering runtimes:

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

MIT — see [LICENSE](LICENSE). The test-only `cJSON` copy is MIT
(see `tests/vendor/cJSON/LICENSE`).
