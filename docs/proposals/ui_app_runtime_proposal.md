# UI 应用运行时架构改造方案

> 状态：**Draft / 待用户评审，未批准实现**  
> 日期：2026-11-25  
> 范围：当前 `ui/` + 产品启动入口；参考 `~/p62-trunk/frameworks/runtimes/services/`。  
> 本文是目标设计，不代表已实现。此次只新增方案文档，不修改业务代码或第三方库。
>
> **2026-11-26 范围更新：公共架构与接口以 [V2 可扩展应用框架方案](app_framework_extensibility_v2.md) 为准。** 本文保留现有源码证据及首版 Native/fullscreen 迁移细节；其中静态 manifest/本地 ops、同步生命周期、单实例/单前台/HOME、UI-only dispatcher、PMS 仅注册及全部 manager 位于 ui/ 的表述不再是长期公共约束。Wasm/JS/Lua、动态安装与 WMS/合成的扩展契约见 V2；本文相关限制仅描述当前未启用的能力，不表示接口未来不支持。

## 1. 架构结论

**方向合理，但不是从零增加 App Manager，而是把已有雏形升级为职责清晰的轻量应用运行时。**

建议四个边界：

1. **Package Manager / Registry**：管理“有哪些应用及其页面”，不持有运行 UI。
2. **App Manager**：管理应用实例、前后台、跨应用导航和销毁。
3. **每个 App 的 Page Manager**：管理应用内部页面实例、返回栈及页面生命周期。
4. **UI Scene + Input Policy**：集中管理 LVGL root、显示层级、焦点与模态输入；不是独立合成服务。

保留单进程、单 UI 线程、LVGL 渲染。借鉴 AMS/PMS 的职责和生命周期，不搬入 Binder、进程拉起、Android task/launchMode 全家桶或安装包解压逻辑。

**推荐首版保留现有每 App 一个 screen，让 Scene 统一管理显示与输入；一个稳定 screen + 每 App 一个 HIDDEN 子树是可选后端，不是此次分层改造的前置条件。** 多 screen 原本就有后台刷新隔离，且不等于每 App 一份 framebuffer；在本地版本中隐藏子树仍有布局遍历成本。只有统一场景编排的实际需求或性能对比支持，才切换到 app_root 方案。普通窗口策略不等于合成器；Android 的窗口管理与 Surface 合成也不是同一职责。

### 首版建议边界

| 做 | 不做 |
|---|---|
| 内建 App 注册、查询、枚举、启停、注销 | 下载/安装二进制、签名、权限沙箱、动态代码卸载 |
| 每个 app_id 最多一个运行实例 | 多进程、多实例 task、任意跨应用 Activity 栈 |
| 多 Page、统一 Back/Home、显式 finish | 全局散落的 pop/back_to_home 调用 |
| 对象树显隐、焦点隔离、模态软键路由 | 独立 Surface、额外全屏离屏 buffer、自研合成器 |
| 有界实例数/页面深度/请求队列 | 所有页面常驻、未经测量的快照缓存、自动杀草稿 |

## 2. 当前实现：已确认的事实与缺口

以下定位以当前源码为准；旧 M04/M05 规格部分顺序与实现不一致，不能视为已满足的契约。

| 事实 / 缺口 | 源码证据 | 对设计的影响 |
|---|---|---|
| 已有 App → fragment manager → Page | `ui/view/app_manager.h` 的 `xt_app`；`app_manager.c:188` 创建 screen/frag_mgr；`page_manager.c:34` 按 app push | 不重造已有导航能力 |
| 业务通常只放一个根 Page | `page_registry.inc`；各 `app_*.c:on_create` | 是业务组织方式，不是单页限制 |
| Contacts 编辑是同一 page 内的 panel；Settings 多数子项是空回调 | `app_contacts.c:199`；`app_settings.c:48` | 选真实业务拆多页，而非只加接口 |
| 注册描述和运行态共用静态 `xt_app_t` | `app_manager.c:17-21,59-95` | 同一 App 重复 push 可覆盖 screen/frag_mgr，栈还持有相同指针 |
| replace 未排除同一实例；无状态机/创建失败契约 | `app_manager.c:122-146` | 必须明确重复启动、同 App replace 和失败语义 |
| pop/replace/home 不统一 pause；deinit 绕过正常 App 销毁回调 | `app_manager.c:44-57,98-165,237-256` | 所有退出路径共用 teardown 协议 |
| Page push/pop 不刷新 Softkey；Back 常直接 App pop | `page_manager.c:34-61`；`app_settings.c:147` | 多页落地必须打通完整输入链 |
| 菜单静态表独立于注册表 | `app_menu.c:26-33`；`main.c:111-120` | 注销后不能残留可点击入口 |
| popup 在 top，Softkey 在 sys，popup 无软键 owner | `ui_popup.c:35-168`；`ui_softkey.c:30-104` | 视觉遮罩不是完整模态输入隔离 |
| SDL keyboard 共用 default group | `product/ipphone/main.c:156-173` | 不可依赖隐藏父节点自动隔离键盘焦点 |
| 本地 Event Bus 同步且在 publish 锁内回调 | `sdk/event/xt_event.c:24-32,66-73` | 业务回调必须快速复制入 UI 队列，不直接操作 LVGL/重新订阅 |
| UI 主循环只有 lv_timer_handler；未消费业务 UI 队列 | `product/ipphone/main.c:145-151` | 必须补实际 dispatcher pump，不能只定义 post API |
| SIP mock 直接改 UI subject；新 call_mgr 是另一套 SDK 模块 | `sdk/sip/mock/svc_sip_mock.c`；`sdk/call_mgr/` | 不能把 mock 路径当作已完成的异步服务接入 |

现有 `tests/ui/` 仅发现 resource_path 测试；历史报告不等于当前有管理器回归测试。

## 3. 目标架构与依赖方向

```mermaid
flowchart TD
    P[产品装配 / 内建 Manifest] --> PKG[Package Registry]
    C[Launcher / 页面 / 产品 UI Controller] --> Q[UI 请求队列与 Dispatcher]
    S[SDK 服务事件] --> B[UI Bridge：复制数据并入队]
    B --> Q
    Q --> AM[App Manager：运行实例与跨 App 导航]
    AM -->|解析注册定义| PKG
    AM --> A[App Runtime A]
    AM --> D[App Runtime B]
    A --> PA[Page Manager A]
    D --> PB[Page Manager B]
    PA --> VA[页面状态 / VM / View]
    PB --> VB[页面状态 / VM / View]
    AM --> SC[Scene / Focus / Overlay Policy]
    SC --> LV[LVGL 对象树、输入与渲染]
```

- **PMS 与 AMS 是协作组件，不是 PMS 拥有 AMS 或反之。** Registry 提供定义查询；运行实例只由 AMS 创建/销毁。
- 上层统一调用 `ui_runtime` 门面；涉及注销的跨模块编排在门面完成，避免 Registry → AMS → Registry 循环依赖。
- Page Manager 使用所属 App 的页面表，不能绕过 AMS 操作其他 App。
- Scene 执行可见性/焦点策略，不判断业务跳转；LVGL 负责实际绘制。
- SDK 不持有 `lv_obj_t`、Page、App Runtime。通话、音频、配置服务不随 UI App pause/finish 被停止。
- `ui/` 框架保持平台无关；队列依赖 `sdk/os/`，不直接依赖 pthread/SDL。产品的 HOME、菜单排序、来电抢占规则放 `product/ipphone/`。

## 4. 数据模型与所有权

| 对象 | 关键内容 | 唯一 owner / 存活期 |
|---|---|---|
| `xt_app_manifest_t` | app_id、名称资源 ID、图标、入口 page_id、页面表、生命周期 ops、产品标志 | 内建只读定义；整个进程有效 |
| Registry entry | manifest 引用、enabled/removing、注册代际 | Registry；注册至注销 |
| `xt_app_instance_t` | instance_id/generation、状态、app_ctx、app_root、Page Manager | AMS；start 至 finish |
| Page definition | App 内唯一 page_id、页面生命周期 ops、不透明后端定义 | 所属 manifest；不保存 lv_obj_t；fragment class 仅在兼容 adapter 内 |
| Page instance | page handle、fragment、业务状态/VM、当前 view、焦点恢复信息 | 所属 Page Manager；push 至 pop/finish |
| Overlay record | owner App/Page handle、模态标志、回调、焦点和软键上下文 | Scene；show 至 dismiss/owner teardown |
| Navigation request | request_id、操作、稳定 ID/代际、有限长度的自有参数 | Dispatcher；受理至完成/拒绝/取消 |

必须拆开现在的静态 `xt_app_t`：**静态 manifest 可复用，运行字段不能写回 manifest。**

- App ID 全局唯一；Page ID 只在 App 内唯一，路由使用 `(app_id, page_id)`，首版不必实现 URI parser。
- Page ctx/adapter/Softkey arg 归实例所有；迁移 `active_ctx`、`s_adapter` 等 static 页面变量。即使 App 单实例，同类 Page 仍可能多实例。
- App ctx 只保存跨页 UI 状态；持久化和后台业务状态留在 SDK 服务。Page ctx 保存编辑草稿、选择项、滚动位置等，不把这些状态只存进控件。
- 对外使用带代际的 handle，不跨线程携带 `xt_app_t *`、`lv_obj_t *` 或借用栈上参数。重新注册同名 App 后，旧请求不能命中新一代实例。
- LVGL 递归删除 View；Page 层释放自己的 timer/subscription/VM；AMS 不重复 free Page 私有资源。先断外部回调，再删 View/observer，再释放 VM/ctx，最后释放 App ctx。

### 三个容器，不能合并成一个 stack

1. **Registry**：全部已注册定义，不等于正在运行。
2. **Runtime table**：全部活着的实例，包含后台缓存。
3. **Navigation history**：跨 App 返回路径 + foreground handle，不决定对象是否存在。

首版 history 中同一 App handle 只出现一次。已有后台 App 再启动：从历史旧位置移除后置顶，Page 栈默认不变；不是复制实例，也不是静默重建页面。该简化语义不等同 Android task affinity。

## 5. 生命周期与导航契约

### 5.1 App 状态

`ABSENT → CREATING → BACKGROUND ⇄ FOREGROUND`；`BACKGROUND/FOREGROUND → DESTROYING → ABSENT`。创建中失败走局部资源回滚，不伪造已成功 create 的生命周期。

- `on_create` / `on_destroy`：实例级，只配对一次；create 返回明确状态。create 返回失败前，由该回调清理已申请的私有 ctx/timer/subscription，runtime 清理自己持有的 root/manager，不再调用未成功 create 的 destroy；create 已成功而后续入口页准备失败，则 runtime 必须恰好调用一次 destroy。
- 入口 Page 由 runtime 按 manifest 同步准备完成，再允许提交 foreground；旧 `App.on_create → xt_page_push(entry)` 必须迁移掉，不能改成异步入队后就宣称 App prepare 成功。
- `on_resume` / `on_pause`：前台交互级，可多次配对；不能承担慢 IO。
- `on_new_intent`：已有实例收到新启动参数；不隐式 reset 页面栈。
- `CREATING/DESTROYING` 是内部过渡状态；过渡期间的新操作排队，不能同步重入状态机。
- 稳定状态最多一个普通前台 App；任意时刻最多一个输入 owner。模态遮挡不等于切后台：底页保持可见，但丢失输入焦点。

### 5.2 Page 的实例、View、焦点分开

首版兼容阶段继续以 `lv_fragment` 封装页面，补自己的 `show/hide` 与 `focus/blur` 生命周期，不把“View 创建”误当成“获得前台”。**本地实际版本为 LVGL 9.6.0-dev，fragment 已 deprecated**；新公共 Page API 不得暴露 fragment 类型，旧 `XT_PAGE_CLASS_DEF` 仅留在适配层。复用是缩小首轮迁移面的兼容选择，不是长期技术承诺；后续可换薄 C 页面栈。若本轮就要求可恢复 OOM/全 View 缓存，应改选独立 Page 后端，不以 stock fragment 勉强承诺。

| 生命周期 | 作用 | 对应关系 |
|---|---|---|
| instance create/destroy | 分配/释放页面状态、VM | fragment constructor/destructor |
| view create/destroy | 创建/删除控件和对象绑定 observer | fragment create_obj、obj_created、obj_will_delete、obj_deleted |
| show/hide | UI 前后台更新策略、恢复最新数据 | Page Manager 根据 App 可见性和栈顶计算 |
| focus/blur | 输入、软键、焦点组接管/撤销 | Scene policy，不由 hidden 标志反推 |

**两种切换不混同：**
- App A → B：Scene 使 A 不活动（首版切离 A.screen；可选后端隐藏 app_root），保留 A 当前 View 与各 Page 状态；对 A 栈顶 page 调用 blur/hide。
- A 内 Page1 → Page2：首版采用 fragment 的按需重建策略；Page1 状态继续存在，View 可被删除，回来时由状态重建。
- 页面恢复必须显式全量同步一次最新状态，不能只等待下一次 observer 变化。页面重建后不得访问旧 lv_obj_t。
- 隐藏 View 的 observer 仍可能执行：hide 时暂停/解绑仅供前台的 UI 更新，或让回调只置 dirty；show 时恢复并同步。后台业务订阅不应因此取消。
- timer/animation 按页面登记并配对暂停/清理；不承诺“隐藏父对象会自动停掉所有子孙动画”。

### 5.3 公共操作语义

| 操作（拟议） | 语义 |
|---|---|
| `start_app(id, intent)` | 不存在则创建；已在前台仅投递 intent；后台已有则恢复当前 Page 栈 |
| `push_page(app, page_id, args)` | 仅解析所属 App manifest；校验深度/参数，生成新的 Page instance |
| `back()` | 模态层 → 当前页可选拦截 → Page pop → App finish → HOME 空操作 |
| `home()` | 激活已初始化的 HOME；history 重置为 HOME；其余实例可保留，重开恢复 |
| `finish_app(handle)` | 销毁指定实例并从 history 删除；前台被结束则恢复前一有效 App/HOME |
| `replace_app(id)` | 当前前台同 ID 按 new_intent/no-op；不同 ID 成功启动后再 finish 旧实例 |
| `reset_app(id)` | 与普通 start 分离的显式清栈/重建操作；首版可不公开 |
| `unregister_app(id)` | 见下一节；不是 `finish_app`，也不是文件删除 |

产品可调整 Home 缓存策略，但不得让同一 API 在不同调用点一会儿切换、一会儿销毁。旧 `back_to_home()` 的“清空销毁”行为不直接映射为新 `home()`；按调用意图逐处迁移。

通话结束优先结束 incall UI、返回合法前驱，而不是清空其他 App 的草稿。对于来电抢占，产品 controller 记录来源 handle；来源已失效则回 HOME。是否允许通话页 Back、哪些按键可穿透模态层属于产品策略，不写死进通用 AMS。

## 6. PMS：注册、停用和注销

首版是 **内建应用目录管理（PMS-lite）**，一个 manifest 对应一个 UI App；不是完整 package installer。

- `register`：检查 app_id 重复、字段/长度、entry page 存在、page_id 唯一、容量和必需回调；失败不改变注册表。不创建 UI。
- `query/list`：返回只读描述或快照，不暴露 runtime 指针。菜单按 Registry 的 launcher-visible 元数据枚举，产品可提供排序/过滤。
- `set_enabled(false)`：保留定义但禁止新启动；首版不自动结束已有实例。需要立即不可运行时显式 finish 或执行注销事务。
- `unregister`：默认对运行中的 App 返回 BUSY；显式 STOP_AND_UNREGISTER 才编排 finish → 移除注册。
- HOME/必须常驻的产品系统项不可注销；HOME 在正常运行期间 pinned，不能被 disable、普通 finish 或作为 replace 的被替换项（返回 PROTECTED，启动其他 App 用 start）。runtime shutdown 不受此限制。基于 active-call 等业务条件的限制由产品 guard 决定，不能依赖 UI 是否可见。
- 首版注册/注销是运行期操作，重启按内建 manifest 重新注册；如需“重启仍删除”，另加持久化 enabled 配置。静态链接代码不会因此从固件消失。

### STOP_AND_UNREGISTER 原子边界

1. 校验保护策略/参数；若是前台，先确认可用回退 App/HOME。
2. Registry entry 标记 REMOVING，拒绝新 start；进入同一 UI dispatcher 串行事务。
3. 撤销该 owner 的焦点、软键、popup、动画和尚未执行请求；旧代际的异步结果完成为取消/失效。
4. 执行正常生命周期清理：页面栈 → App root → App ctx，去掉所有 history/runtime 引用。
5. 移除 Registry entry，递增目录版本，通知菜单刷新，完成注销请求。

进入不可逆销毁前的失败可回到已注册状态；teardown 回调规定不失败、不阻塞、不发同步导航。若未来引入异步业务 veto/安装器，必须另外设计事务日志与恢复，不能把此处的内存级顺序称作磁盘级事务。

## 7. Scene：用 LVGL 对象树，不做独立合成器

Scene 使用统一 root handle：首版映射现有 App screen，按 `lv_screen_load` 激活；可选后端映射 app_host 的子对象，以 HIDDEN 切换。其上 App/Page/输入契约不变。下面展示用户提出的 **可选单 screen 形态**，不是要求首轮必做：

```text
LVGL display
├─ stable screen                         [普通内容]
│  └─ app_host                           [theme/layout 定义内容区，无自动排布]
│     ├─ app_root(Home)                  [仅当前 App 可见]
│     │  └─ page_container → Page View
│     ├─ app_root(Contacts) [HIDDEN]
│     │  └─ page_container → Page View
│     └─ app_root(Settings) [HIDDEN]
├─ lv_layer_top()                        [沿用当前产品布局]
│  ├─ DSS 面板
│  └─ overlay_host → 模态 mask/card      [后创建/置顶，仅弹出时可见]
└─ lv_layer_sys()
   ├─ StatusBar
   └─ SoftkeyBar                         [保持可见，但动作随输入 owner 切换]
```

App root 填满 app_host；app_host 按 `xt_layout()` 预留状态栏、DSS、软键区域。避免对 app_root 的父级启用 flex/grid，防止显隐触发布局位移；位置尺寸不写死像素。普通 App 不能绕过 Scene 自己往全局 layer 挂长期 UI。

### 性能判断：成立和不成立的部分

| 说法 | 结论 |
|---|---|
| HIDDEN app_root 能让整棵后台子树不参与常规绘制 | 成立，适合无多窗口需求的单前台模型 |
| 不活动 screen 原来每帧也会完整绘制 | 不成立；原方案已经隔离普通后台 screen 的绘制 |
| top/sys layer 就是系统级离屏纹理/合成 surface | 不成立；它们主要提供对象树的绘制顺序与覆盖关系 |
| hidden 自动停止 timer、animation、subject observer | 不成立；必须由生命周期控制 |
| hidden 会释放后台 View 内存 | 不成立；保留节点、文本、数据等资源 |
| 隐藏再显示一定零重绘 / 单 screen 一定更快 | 不成立；显示需重绘，显隐可触发布局/脏区；单 screen 的 hidden 子树仍进入布局递归，而 inactive screen 通常不在本轮刷新布局集合中 |
| 普通 App 分层一定需要新全屏 buffer | 不需要；不主动引入快照或合成缓存 |

首版不做整 App 透明渐变/变换动画，避免额外中间绘制层和带宽开销；模态半透明遮罩的混合代价是功能成本，不宣传为“节省绘制”。若未来允许底 App 透过前 App 显示，单一可见 root 的假设需重审。

### 焦点与模态规则

- 触摸命中由对象树控制；键盘/编码器使用明确的前台 page/overlay group，不共享所有 App 的 default group。
- page View 构建时显式归组，不能让隐藏的新 View 自动抢默认焦点。
- 切换时取消旧 owner 的按压/拖动状态，按当前 LVGL 公开输入 API 复位相应 indev，并等待本次按压释放，避免 release 落到新页面。
- 有模态 overlay：页面 blur，overlay 获焦；sys Softkey 显示 overlay 操作或被禁用；DSS 默认不接收业务动作。
- overlay 关闭：先清除 overlay 回调/owner，再验证原 page handle 仍有效、仍为前台，最后恢复焦点和最新软键；不能恢复已销毁页面。
- 系统 toast 不抢焦点；系统级来电 overlay 可由 runtime owner 托管，不挂即将销毁的业务 page。
- App 离开前台时，App-owned popup 关闭或按产品显式策略暂存；owner 销毁必须关闭，禁止把回调留在全局单例 popup 中。
- Softkey 缓存携带 owner/generation；点击时验证有效性。App/Page/overlay/相关业务状态变化后统一刷新，不靠每个页面手动补 update。

## 8. UI 线程、请求串行化与失败边界

### 8.1 入口契约

建议 `ui_runtime.h` 提供统一 `xt_ui_post_request(...)`；操作枚举覆盖 start/finish/home/back/page_push/page_pop/enable/unregister。`*_now` 执行函数仅 manager 内部可见。

启动先创建 dispatcher/Scene/Registry，内部注册内建 manifest 并初始化 HOME，再发布 READY、开放请求入口和业务 Bridge。HOME 初始化失败则启动失败并逆序清理，不带着空回退栈继续运行；Bridge 订阅后主动获取一次最新业务快照，避免启动窗口丢状态。

| 结果层级 | 明确含义 |
|---|---|
| 入队 ACCEPTED(request_id) | 载荷已被 runtime 接管，但导航未完成 |
| 立即拒绝 INVALID_ARGUMENT / QUEUE_FULL / NOT_READY / SHUTTING_DOWN | 未受理，无导航副作用；自有载荷仍由调用者负责 |
| 执行 OK / NOT_FOUND / DISABLED / BUSY / PROTECTED / STALE / CREATE_FAILED | 对应请求的终态；CREATE_FAILED 仅指可报告的失败，不包括底层致命 OOM |

**首版以非阻塞 `take_result(request_id)` 为主要结果交付方式，不引入页面 completion callback。** runtime 持有固定容量结果槽，受理时连同队列容量一起预留；执行中返回 PENDING，完成/拒绝执行/取消恰好写一次终态。首次取走终态后回收槽；无人读取的终态按配置期限过期回收，之后返回 EXPIRED/NOT_FOUND，不重新执行请求。request_id 含 runtime epoch/递增序号，不能因槽复用命中别的请求。取消也是终态；正常完成/取消均释放载荷。未来加通知只能携带 ID，不能让结果通道持有无生命周期约束的 Page 裸指针。

- `post` 可被工作线程调用，但只使用线程安全的 `os_queue_*`；不在跨线程入口调用 `lv_async_call` 或其他 LVGL API。
- 入队前复制 app_id/page_id/参数，或转交带显式释放函数的自有载荷；首版优先有限长 value payload。不传 page/raw 指针。
- 返回“已受理 + request_id”不等于操作成功；执行完成后通过上述结果查询取终态。队列满、结果槽满、参数非法、运行时关闭可立即拒绝。
- UI 回调里也走队列，等当前 LVGL event/observer 调用栈返回再执行；同一轮只处理有界数量请求，防止生命周期回调不断 enqueue 饿死绘制。
- 请求分开记录 requester（来源/结果关联）、target（作用对象）与可选 context_token。用户上下文导航（Back/pop/页面发起的 start/push/Home）绑定发起时 App/Page/overlay 和 routing_epoch；执行时必须仍为相同前台 owner，旧操作取消，防止连续 Back 退错页面。App/Page/overlay owner 改变都递增 epoch。
- 定向管理命令（如 `finish_app(target_handle)`、enable/unregister）按目标代际和产品策略执行，不要求目标当前获焦；产品 controller 使用显式 system requester，不因前台页面消失取消。引用 Registry 快照的命令携带注册代际，同 ID 重注册后旧动作失效。结果始终以 request_id 查询，不能把来源存活当成目标合法的替代判断。
- `ui_dispatch_pump()` 必须接入 `product/ipphone/main.c` 的 UI 循环，在 `lv_timer_handler()` 返回后处理；UI sleep 取 LVGL 下一次期限与配置的命令响应上限的较小值，避免无 UI timer 时队列长期不消费。后续可换平台 wake 机制。
- 业务 Event Bus 回调只做非阻塞复制入队；当前总线持锁回调，不能在回调里做 subscribe/unsubscribe/二次 publish 或等待 UI 完成。

队列压力分开处理：普通导航可明确返回 QUEUE_FULL；UI 数据更新可按对象版本合并为 dirty 并重新读快照。来电等关键状态不能静默丢失：产品 UI Bridge 保留“最新业务状态待同步”标志并重试/重取 SDK 快照；不承诺有限队列永不满。

### 8.2 App 切换事务

```text
validate（注册/启用/代际/容量/业务 guard）
→ prepare B（隐藏 root、App ctx、入口 page 与 View；A 保持可交互）
→ 暂停输入分发，撤销旧软键/overlay owner
→ A.page.blur/hide → A.on_pause
→ commit foreground/history → Scene.activate(B)（切 screen，或 hide(A.root)/show(B.root)）
→ B.on_resume → B.page.show（同步最新状态）→ B.page.focus
→ 刷新 Softkey / group → 恢复输入 → 完成 request
```

“commit”期间不重入 dispatcher；业务回调只能发下一条请求。对已有后台 B，不重新 create；同前台启动不重复 pause/resume。

- 校验失败、达到容量、可报告的 prepare 失败：释放已准备资源，不修改 A 的栈、焦点和可见性。
- 不得仅凭 API 返回 bool 就宣称所有 OOM 能回滚：LVGL 部分分配路径使用 assert，View 构建回调也需要可检测的失败契约。
- **App 启动的准备事务与 stock fragment 的页内 push/pop 不是同一保证。** 已核实 push 先删除旧 View 再 attach/分配/创建新 View；pop 先销毁当前实例再重建前页 View。`create_obj_cb` 返回 NULL 走断言，部分节点分配结果直接被使用；stock API 没有 prepare/adopt/commit。禁止把预先 `lv_fragment_create_obj()` 后再 push 当成自动接管，因为后者仍会再次 create。
- 第一版至少保证所有可预检错误无状态变化；若目标要求“任意 View OOM 都恢复旧 UI”，需增加 staging/独立页栈后端专项设计，不偷偷修改 third_party。

### 8.3 统一关停顺序

停止接收新 UI 请求 → 解除外部 UI Bridge 订阅并等待已进入回调退出 → 取消/完成剩余请求 → 清除全局 popup/softkeys/focus → pause 前台页/App → 逐 App 销毁页面栈/owned timer/observer → 销毁各 root/App ctx → 销毁系统 UI/Scene → 清 Registry/队列 → `lv_deinit()`。

共享服务、全局 VM 必须比依赖它们的 View 活得更久；App finish 不得释放全局通话 VM。不能继续只在 SDL_QUIT 中删 fragment、跳过 App callback。对于程序化退出、注册失败后的启动清理也走同一协议。

**SDL 适配是 P0 必须接上的链路：**当前 `third_party/lvgl/src/drivers/sdl/lv_sdl_window.c:235-282` 在 QUIT 直接 `lv_deinit()`、WINDOW_CLOSE 直接 `lv_display_delete()`。BSP/产品层需用可消费事件的 filter/wrapper 拦截这两种退出事件，写线程安全且不会因普通队列满而丢失的退出标志，阻止 LVGL SDL handler 提前销毁；UI 循环返回安全点后执行 teardown 并退出循环。现有 `SDL_AddEventWatch` 只能观察，不等于拦截；关闭 `LV_SDL_DIRECT_EXIT` 也不阻止 deinit。filter 本身不调用 LVGL，且不得修改 third_party 实现。公开 API 依据：[SDL2 SDL_SetEventFilter](https://wiki.libsdl.org/SDL2/SDL_SetEventFilter) 明确 filter 可能在其他线程运行、返回 0 可丢弃事件；通过 SDL_PeepEvents 注入的事件可绕过 filter，因此产品代码不得用该旁路注入 QUIT/CLOSE，程序化退出直接使用 runtime 的可靠退出入口。

保留 screen 后端时，先切到 Scene 的中性 system screen，再销毁所有 App screen；该中性 screen 随最后的 `lv_deinit` 释放，禁止删除仍 active 的 App screen。退出时先关闭 post 入口并等待在途 producer 离开，最后才能 free queue，不能只靠逐条取消请求防止并发 enqueue 到已释放队列。

## 9. 参考工程：借鉴与不照搬

下列路径相对 `~/p62-trunk/frameworks/runtimes/services/`；只核实源码分支，未核实设备实际启用哪个配置。

| 参考实现 | 可借鉴的思想 | 本项目取舍 |
|---|---|---|
| `pm/include/pm/PackageInfo.h:75-103`；`pm/src/PackageManagerService.cpp:90-159` | 包声明、扫描登记与运行实例分离 | 内建 C manifest + Registry；暂不读取/解压 RPK |
| `am/server/AppRecord.h:39-64`；`ActivityRecord.cpp:112-170` | 运行记录、当前/目标状态、过渡约束 | 单 UI 线程串行请求；首版同步回调，不引入跨进程生命周期 ACK |
| `am/server/ActivityManagerService.cpp:337-388`；`pm/src/PackageParser.cpp:143-192` | task、Activity、QuickApp page 分层 | per-app PageManager 是我们的简化模型，不是参考 TaskStack 的等价复制 |
| `am/app/ApplicationThread.cpp:388-447` | 调度/回报与对象销毁有明确顺序 | 受理与完成分离；逻辑 resume 不声称首帧已经显示 |
| `wm/server/WindowNode.cpp:63-83,146-210`；`WindowManagerService.cpp:330-342` | LITE 共享 LVGL 子树；VISIBLE/HOLD/GONE 区分 | Scene 管 root；visible、focused、alive 三种状态分开 |
| `pm/src/PackageManagerService.cpp:547-593` | 卸载与查询表更新是单独管理面 | 运行实例安全结束后再注销；不能假定参考 PMS 自动先停 App |

参考 WM 的另一条路径包含 Surface/BufferQueue/共享内存并最终调用 LVGL 绘图；我们不需要它。参考目录已阅读的说明包括 AM/PM/WM 与 system_server 的中文 README；概述中的功能不能替代源码证据。

### 本地 LVGL 的决定性证据

以下相对 `third_party/lvgl/`：
- `lv_version.h:9-12`、`docs/src/auxiliary-modules/fragment.rst:7-9`、`src/others/fragment/lv_fragment.c:25-37`：9.6.0-dev，fragment 已弃用。
- `src/others/fragment/lv_fragment_manager.c:118-174`、`lv_fragment.c:80-98`：页内 push/pop 破坏顺序与 View NULL 断言，无原生事务回滚。
- `src/core/lv_refr.c:403-409,497-501`、`src/core/lv_obj_pos.c:1560-1583`：inactive screen 不在普通刷新布局集合；hidden 裁剪绘制但不裁剪整个布局递归。
- `src/core/lv_group.c:233-264,297-307`：显式 focus/send_data 不按祖先 hidden 或 active screen 自动拒绝投递。
- `src/display/lv_display_private.h:65-75,137-158`：draw buffer 属于 display，多 screen 不等于多 framebuffer。
- `src/misc/lv_timer.c:337-380`、`src/core/lv_observer.c:565-584`：后台更新需自行控制，不能用 HIDDEN 替代生命周期。
- `lv_fragment_manager_send_event` 会逆序遍历可投递的 attached 实例并递归 child manager，而非严格只发栈顶（`lv_fragment_manager.c:186-199`）。新 Page Manager 的 softkey/lifecycle 定向调用必须面向确切 owner，不能将这条广播路径当成权限/焦点隔离。


## 10. 文件组织与分阶段迁移

拟议位置（不是现在就搬全部 UI）：

```text
ui/framework/
  ui_runtime.[ch]        请求门面、跨模块编排
  ui_dispatch.[ch]       有界队列、UI pump、结果/取消
  package_manager.[ch]   Manifest 目录和注册状态
  app_manager.[ch]       实例表、history、生命周期
  page_manager.[ch]      per-app page stack，fragment adapter
  ui_scene.[ch]          app_host/root、group、overlay/softkey owner
ui/view/                 本轮继续保留业务页面与已有 widgets
product/ipphone/
  ui_apps.[ch]           内建应用装配、HOME、菜单与业务导航策略
```

不要为每个 manager 再起线程；这些文件是逻辑模块，不是新服务进程。未来要动态安装或跨进程时，再将 Registry/loader 等纯逻辑移到更低层，而不是现在令无显示产品被迫依赖 LVGL。

| 阶段 | 改动 | 出口条件 |
|---|---|---|
| **P0：运行态纠正** | manifest/instance 拆分，Registry，single-instance，生命周期和统一 teardown（含 SDL 退出拦截），dispatcher 门面及实际 UI pump；保留现有每 App screen 呈现 | 重复 start/self replace/失败/finish/deinit 正确，无兼容接口绕过状态机 |
| **P1：Scene 与输入** | 统一现有 screen 激活、焦点组、overlay owner、Softkey 路由；输入复位完整接入。app_root 后端只做可选对比原型 | 普通前台唯一；模态不穿透；后台无前台 UI 更新；场景切换无 UAF |
| **P2：真实多 Page** | 保留 fragment 后端；Contacts list→edit、Settings menu→一个真实子页；迁移 static ctx/adapter，统一 Back，按状态重建 | Page pop 保留草稿/选择/滚动约定，App 切回恢复栈；每次软键与页面一致 |
| **P3：管理与回归闭环** | 注销事务、菜单枚举与变更、容量配置/错误压力覆盖、调试 dump、业务事件桥接、性能基线 | 完成下表测试；没有悬挂输入/回调/请求 |

固定容量 queue/结果槽、take_result/过期回收、取消终态、非阻塞拒绝和关停屏障都是 P0 的最低闭环要求；P3 只扩展管理能力与回归覆盖，不将这些基础正确性机制延后。

P0/P1 先让所有呈现操作经过 Scene，移除业务层 screen 直操作和绕过门面的兼容 API。不要求长期维护两个 Scene 后端；采用 screen 还是 app_root，由对比原型与产品需求决定。App/Page/PMS 分层及 P0—P3 验收都不依赖单 screen。

必须同步的链路：
- `product/ipphone/main.c`：注册装配、HOME 启动、队列 pump、默认 group、退出路径。
- `app_*.c`：manifest、生命周期、所有导航/Back、ctx/adapter 归属。
- `page_registry.inc`：拆为各 App 的 pages 表，禁止旧全局查找成为第二真源。
- `ui_softkey.c/ui_popup.c/ui_dsskey.c`：统一 owner 和输入优先级，注销刷新菜单。
- `CMakeLists.txt` 当前递归 glob UI，但新增产品文件与头路径仍需显式检查；`tests/CMakeLists.txt` 增加独立测试 target，不能仅依赖 glob。
- 经用户批准实施时更新 `docs/design/system_arch_v2.md`、旧 UI 设计、M04/M05 和 `docs/system_workflow.md`；当前不把 Draft 写成已实现事实。

### 内存与性能的首版策略

保留已有注册/运行数量上限作为初始容量依据，新增每 App 页面深度及请求载荷上限，产品配置可调整。达到上限返回可观察错误，不能无限缓存；首版不自动驱逐含草稿的后台 App。后续在有 save/restore 合同后再引入 opt-in LRU/trim。

测量现有多 screen 与目标 app_root 在同一页面、同一分辨率/配置下的：峰值 heap、活 View/observer/timer 数、切换至首帧延迟、每帧绘制任务/脏区、空闲 CPU。**本轮未运行性能测试，不承诺提速比例或 RAM 数字。**

## 11. 验收矩阵与架构红线

| 场景 | 必须验证的结果 |
|---|---|
| start A → A；A→B→A；replace A→A | 运行实例不重复，无旧 screen/frag_mgr 泄漏；页面栈不被意外 reset |
| Contacts list→edit→App B→Contacts→Back | App 恢复 edit；Back 先回 list，列表选择/滚动按状态恢复 |
| Home→重开后台 App；根页 Back | Home 不冒充 destroy；Back 返回路径稳定，无 history 重复项 |
| Popup 打开后触摸 DSS/软键/键盘/编码器 | 仅允许 owner/产品白名单动作；关闭后不恢复失效页面焦点 |
| 切换发生在 pointer down、observer 回调、快速连续 Back | 不在回调中释放当前 owner；无 click-through/双 pop |
| 后台 App 收到 subject/语言/业务状态变化 | 不刷后台 View；回前台主动同步最新状态，业务服务仍继续 |
| 注销后台/前台/受保护 App；重注册同 ID | 清理顺序正确、菜单同步；保护策略有效；旧代际请求失效 |
| 创建失败、非法路由、重复注册、容量/队列满 | 错误可观察；预检失败不改变前台；OOM 保证按 §8 限定 |
| Page View 删除/重建 | 无旧 lv_obj_t 使用；observer 与 timer 数不增长；state/VM 存活期正确 |
| 外部线程发布事件 | LVGL 只由 UI 线程调用；本地 Event Bus 锁内不做 UI/订阅修改 |
| 多次 init/deinit、退出时有 popup/队列/后台 App | 无遗漏生命周期、double-free、晚到回调触碰销毁对象 |
| 连续启动/翻页/切换/结束压力测试 | 资源数量回归基线；ASan/LSan 和可用的 LVGL 断言无异常 |

建议测试分两层：Registry/历史/状态迁移以纯逻辑测试验证；真实 LVGL headless 测试覆盖 fragment、hidden、focus、overlay、点击/按键与销毁。截图只能证明画面，不足以证明资源回收和输入隔离。

**红线：**注册定义不可夹带运行态；可见不等于获焦；隐藏不等于暂停；finish 不等于卸载；UI App 不等于业务服务；请求受理不等于切换完成；resume 不等于首帧显示。

## 12. 待 Review 的取舍

| 决策 | 本稿建议 | 若选另一方向的影响 |
|---|---|---|
| App 实例模型 | 首版单实例、多 Page | 多实例需扩大 ID/返回结果/业务 VM 隔离设计 |
| “删除 App”的范围 | 运行期注销；持久隐藏另用 enabled 配置 | 真安装卸载需 loader、存储事务、签名/资源寿命等独立项目 |
| 显示后端 | 首版保留多 screen + Scene；单 screen/root 显隐作为可选原型 | 若选 root，先验证布局/输入/内存与首帧性能，不能凭直觉认定更省 |
| Home 行为 | 保留后台实例，重置导航历史 | 节省 RAM 可显式 finish 非必要 App，但草稿行为需产品确认 |
| 页面缓存与失败恢复 | fragment 状态保留/View 重建；限定可报告失败边界 | 全 View 缓存或硬 OOM 无损回滚需额外内存/后端设计 |

### 本轮交叉评审处理

已进行独立只读架构审查，并按发现补充五类契约：平台销毁权/producer 关停屏障；上下文导航与定向管理的失效规则；HOME pinned；create 失败清理与入口页同步准备；P0 queue/pump/有界结果/取消闭环。该审查是方案质量检查，不是用户实施批准，也不是运行验证。

保留的显式风险：fragment 弃用及不可报告分配失败、业务页面状态重建成本、容量参数需目标机测量。新版薄 C 页栈是可替换方向，不在本轮暗中追加为必做重写。

**架构评估：在单进程、单前台 App、内建应用这一边界内合理，且能渐进落地；直接照搬 Android/Vela XMS、把 top layer 当缓存、只加 HIDDEN 不加生命周期和焦点管理，都不合理。**
