# cJSON (vendored)

| 项 | 值 |
|---|---|
| 上游 | https://github.com/DaveGamble/cJSON |
| 版本 | v1.7.18（tag） |
| 许可 | MIT，见 `LICENSE` |
| 引入日期 | 2026-11-28 |
| 用途 | `frameworks/runtimes/json` 与 `frameworks/pms` 的 JSON 解析 |

## 文件与校验

| 文件 | sha256 |
|---|---|
| `cJSON.c` | `75c51de8fa40ac9d7a99319c6330719bd692eb81c0a869265f3d4c682533f9b9` |
| `cJSON.h` | `0578cc29132912edbc88f83207a8fc76e5db3db0605497e909a9384ef3cc474b` |
| `LICENSE` | `a36dda207c36db5818729c54e7ad4e8b0c6fba847491ba64f372c1a2037b6d5c` |

上游源码**未做任何修改**；`CMakeLists.txt` 与本文件为本仓库新增。升级时整体替换这三个文件并更新上表。

## 使用约束

cJSON 只负责语法解析，以下严格性由调用方（`frameworks/runtimes/json/xt_json_decode.c`）实现，不要依赖 cJSON 默认行为：

- 同一对象内重复键：cJSON 会保留全部成员，调用方必须检测并拒绝。
- 嵌套深度：cJSON 编译期上限为 `CJSON_NESTING_LIMIT`（默认 1000），调用方另做更严格的深度与节点数检查。
- 整数范围：cJSON 以 `double` 存数值，调用方检查是否为整数且落在 `int32_t` 范围。
- 内存分配：通过 `cJSON_InitHooks()` 统一到平台分配器。
