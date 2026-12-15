# TPS_Shoot 开发进度与架构决策日志（Progress & ADR Log）

> 每次开启新的 Agent 会话，先读下方的「当前状态与下一步」。文档更新范围见 [AGENTS.md](../AGENTS.md) 第 4 节。

## 当前状态与下一步

**交接更新于 2026-12-15。M3.4 已完成四人准备室，下一步为会话入口与双机验证。**

- **四人大厅**　`Lvl_Lobby` 使用独立的模式、控制器、场景相机和两种 UMG 控件。对局与准备室共用 PlayerState。启动项目仍进入原扩展地图。
- **验证范围**　Win64 Development Editor 与 DebugGame Editor 构建通过。UE 编译并保存 `WBP_LobbySeat` 与 `WBP_Lobby`。四人 Listen Server 单进程 PIE 通过游戏定时器触发按钮回调，验证座位同步、准备与取消、提前开始被拒、全员准备、开局倒计时、四人入局、模拟全队阵亡和自动回厅。另一次渲染测试验证队员无法开局，2 号位退出后倒计时取消，0、1、3 号位保留。
- **边界回归**　单人 PIE 可开始。四人回厅重新准备后均进入第二局，各自持有 Pawn，旧大厅 UI 已清除。五人 PIE 拒绝第五个连接（`LobbyFull`），原房间保留四人。三人开局后离队者用本机地址重连被拒（`MatchInProgress`）。房主在大厅主动离开后，四端都进入独立的本地扩展地图。
- **尚待验证**　打包版与双机、弱网、真实鼠标及输入焦点、成功撤离回厅和第二局完整玩法。现有 `WBP_BackpackItem` 注释缺少 NodeGuid 的警告另行处理。

- **已完成**　M2.1–M2.3 搜撤 C++ 核心闭环已实现。主 HUD 已装配 `WBP_InteractionPrompt` 和 `WBP_ExtractionStatus`，覆盖交互提示、搜箱读条、入包反馈、全局倒计时、撤离读条和结算状态。独立背包面板已接入主 HUD。
- **已验证**　DebugGame Editor 构建和三个 Widget Blueprint 的重新加载与编译通过。在 `Lvl_SciFiExtraction_Expanded` 的单人 PIE 中验证了搜箱取消与成功入包、拾取核心触发倒计时、进出撤离区、撤离成功和超时失败。
- **联机进度**　用户已完成上一轮双人 PIE 测试。12 月 14 日扩展地图日志记录了 4 次客户端成功加入。打包版双机、逐项玩法回归及弱网数据待验证。
- **下一步**　按[联机实施计划](06_Multiplayer_Implementation_Plan.md)从大厅验证 Win64 双进程直连，再接入 Host / Join、Steam 邀请和断线回退。掉包配置、全队阵亡与不同窗口尺寸随打包版复核。

---

## 变更日志（Changelog）

### 2026-12-09 · 合并重复判断与对象查询

- **起因**：Review 背包丢弃时发现，服务端入口先查 `GetOwner()`，`CanOwnerModifyInventory()` 内部再次查找和 `Cast`，掉落逻辑又取了一遍同一个角色。前置判空还保护着随后的 `HasAuthority()` 解引用，单删一项会留下空指针路径。
- **第一步**：让丢弃与一键整理的本地入口和服务端入口分别解析一次 `OwnerChar`。玩法谓词接收该指针，统一查角色有效性、存活和局终。本地输入继续检查本地控制权，服务端写入继续检查权威端。通过 `||` 短路保证校验成功后才解引用角色。
- **扩展审查**：沿调用链检查并整理了交互和瞄准里的重复角色查询、敌人起手与选招间的重复距离计算、背包入包的重复校验，以及换弹、血量、背包 UI、核心拾取和撤离里的局部重复。入包入口负责校验，私有装填函数复用已验证的输入。
- **保留的边界**：客户端请求、服务端受理、交互结束定时器、敌人实际命中窗口和 `OnRep` 各按执行时的状态判断。同步调用里可复用对象和计算结果，跨这些边界时角色、目标、距离或局势可能变化。局终和死亡后的退出、清理和取消也要能正常执行。
- **收益与证据**：主要改善可读性和校验职责。背包首轮整理通过 Win64 DebugGame Editor 编译。扩大重构后，Win64 Development Editor 编译通过。在该轮修改上尚未验证联机 PIE，也未做性能对比。
- **后续复核场景**：双人 Listen Server 下分别从主机和远端发起搜箱。核对离开交互范围后读条会取消，远端收到晚到的瞄准状态后仍可退出开镜，敌人于前摇结束时会重新检查命中。

### 2026-12-06 · 2D 战利品背包界面

- `WBP_MainHUD` 装配独立的 `WBP_Backpack`，格子和物品卡样式分别由 `WBP_BackpackCell` 与 `WBP_BackpackItem` 管理。默认按 Tab 开关，Esc 或关闭按钮也可退出。
- `UBackpackWidget` 绑定本地角色的库存委托，使用已复制的条目、占格坐标及有效宽高向蓝图提供数据。选中物品按 `InstanceId` 跟踪，整理及丢弃复用背包组件的服务端请求。
- DebugGame Editor 和四个 Widget Blueprint 编译通过。单人 PIE 验证了 Tab 打开、关闭按钮恢复输入、空包、入包和选中、整理重排、丢弃、结算自动关闭，以及临时 2×5 物资旋转为 5×2 后的堆叠显示。双人 Listen Server 和断线重连待验收。

### 2026-12-04 · 2D 空间网格背包 C++ 核心落地（方案 2）

- `ULootItemDataAsset` 新增 `GridWidth` / `GridHeight` / `MaxStackSize`，`FLootItemEntry` 新增 `InstanceId` / `GridX` / `GridY` / `bRotated`（仅随 `COND_OwnerOnly` 清单复制，不破坏现有箱子配置）。
- `ULootInventoryComponent` 实现默认 `6×4` 空间网格背包：本地非复制 `GridCells` 缓存（客户端 `OnRep_LootItems` 重建）、First-Fit + 长方形自动 90° 旋转装填、临时副本 `CanFitItem` 预检、部分拾取（`AddLootItemsWithRemainder`）与 `OnInventoryFull` 满格提醒、一键 FFD 降序整理（`ServerSortAndRepack`，失败回滚）以及事务安全丢弃（`ServerDropItemByInstanceId`，含主动丢弃以太之心）。
- `ALootContainerActor` 支持部分拾取（装不下的物资留在箱内），`AAetherCoreActor::TryPickUp` 先校验并入格成功再提交 `Carrier`，`ATPS_ShootGameMode` 抽离 `SpawnLootCrateAtLocation` 并补齐单件丢弃与大金主动丢弃入口。

### 2026-12-03 · 搜撤 HUD 拆分为独立组件

- `WBP_ExtractionStatus` 与 `WBP_InteractionPrompt` 分别继承独立的原生 Widget 类。子组件负责数据、刷新和表现，主 HUD 装配并注入当前角色。
- 项目默认遵循先编写原生 UI 类、再制作派生 Widget Blueprint、最后装配进主 HUD 的顺序。
- DebugGame Editor 构建及三个 Widget Blueprint 重新加载编译通过。单人 PIE 验证搜箱取消与入包、进出撤离区、撤离成功与超时失败。

### 2026-12-02 · 搜箱交互与撤离倒计时迁入 UMG

- `WBP_MainHUD` 的 Designer 负责撤离面板、搜箱提示和进度条布局。蓝图刷新数值、切显示状态并定时移除反馈。
- 原生 HUD 提供对局、交互和输入映射的只读接口。原生 Slate 绘制已移除。
- Development Editor 和 Widget Blueprint 编译通过。单人 PIE 已验证搜箱取消与入包、进出撤离区、成功结算与全局超时。双人联机与其他窗口尺寸待验收。

### 2026-12-02 · 搜箱交互与撤离倒计时 HUD V1（迁移前）

- 复用 MainHUD 既有生命周期；新增本地显示快照与冷青色数字面板，不改蓝图资产或搜撤业务。
- 搜箱进度由交互组件提供，入包提示使用现有结果委托；撤离与全局时限仅从 GameState 读取，不增加同步流量。
- DebugGame Editor 编译通过。单人 PIE（Lvl_SciFiExtraction_Expanded）实测 E 键提示、搜箱进度/松键取消/入包、拾取核心后的全局倒计时、进出撤离区、撤离成功与超时失败。
- V1 表现不包含逐件拾取、任务追踪和重开界面；双人联机与不同窗口尺寸仍需验收。

### 2026-12-03 — C++ 源码目录升级为标准 UE `Public/` 与 `Private/` 镜像分层
- **完成内容**：
  1. 通过 `git mv` 将 `Source/TPS_Shoot/` 下全部 63 个 `.h` / `.cpp` 文件按子目录镜像迁移至 `Source/TPS_Shoot/Public/`（全部头文件）与 `Source/TPS_Shoot/Private/`（全部实现文件），保留完整 Git 重命名历史且零蓝图影响。
  2. 修正 `Private/UI/AmmoWidget.cpp` 相对引用为 `#include "UI/AmmoWidget.h"`，清理 `TPS_Shoot.Build.cs` 中旧的 `PublicIncludePaths.Add("TPS_Shoot")`，改由 UBT 自动托管 `Public/` 与 `Private/` 包含路径。

### 2026-12-01 — 跨 AI 源码审计问题全量修复（4 项 P1 + 5 项 P2）与文件头职责注释统一
- **完成内容**：
  1. **P1 #1 断线掉包生命周期提前 + 幂等保护**：覆写 `ATPS_ShootPlayerController::PawnLeavingGame()` 在 `Super` 销毁 Pawn 前先通知 `ATPS_ShootGameMode::HandlePlayerLeaving`，并在 `GameMode` 引入 `LootDroppedCharacters` 幂等集合，彻底避免 UE 5.8 `Destroyed -> PawnLeavingGame -> Logout` 时序下取不到 Pawn 导致掉包丢失。
  2. **P1 #2 权威对局结束停机清理**：新增 `ATPS_ShootGameMode::FinalizeMatch()`、`ATPS_ShootCharacter::HandleMatchEnded()`（+ `ClientHandleMatchEnded`）、`AAEnemyAIController::StopAI()` 及 `UHealthComponent` 对局结束免伤守卫，确保结算后服务端与客户端同步停止射击、换弹、切枪、交互、移动、伤害与全部敌人 AI。
  3. **P1 #3 掉包事务安全保护**：新增 `ULootInventoryComponent::HasDroppableItems()`，改为先检查 `DeathCrateClass` 并成功 `SpawnActor` 生成掉落容器后，才调用 `ExtractAllItemsForDrop` 清空背包提交转移，避免生成失败导致战利品白白丢失。
  4. **P1 #4 敌人丢失/击杀目标主动重索敌**：`AAEnemyAIController` 新增 `SelectBestPerceivedTarget()` 与 `ReevaluateTarget()`，丢失当前目标或玩家阵亡/离场时立即从 `GetCurrentlyPerceivedActors(Sight)` 中挑选视野内最近的存活队友接续追击。
  5. **5 项 P2 状态一致性加固**：
     - `ATPS_ShootGameState` 改为单结构体 `FExtractionMatchSummary` 原子复制阶段/失败原因/带出总价值（对外 Getter 与委托零破坏）；
     - `ULootInventoryComponent` 价值变动通知 `GameMode::HandleSquadLootValueChanged()` 动态重评非零价值门槛；
     - `ATPS_ShootCharacter` 新增 `ClientNotifyInteractEnded` RPC 与 `OnInteractResult` 委托，明确回传读条成功/拒绝/取消结果；
     - `AAetherCoreActor::TryPickUp()` 前置校验 `AetherCoreItemData` 与 `ULootInventoryComponent` 有效后再提交 `Carrier`；
     - `ObjectiveCountdownDuration == 0` 边界清晰定义为“无倒计时限制”，不再进入无计时器的 `CountdownActive` 阶段。
  6. **代码注释与职责边界沉淀**：按 `AGENTS.md` §7 统一补全 `TPS_ShootCharacter.h`、`TPS_ShootGameMode.h` 及 `Extraction/` 全部 8 个头文件的顶部职责与边界注释；并在 `Docs/优化与debug/01_Extraction_Lifecycle_And_Sync_Fixes.md` 沉淀完整复盘记录。
  7. **角色类瘦身重构（抽离 `UInteractionComponent` + `UAimComponent`）**：
     - 将交互探测、读条进度、3 个交互 RPC 及 `OnInteractResult` 抽离为 `Source/TPS_Shoot/Extraction/InteractionComponent.h/.cpp`；
     - 将 ADS 开镜状态、镜头/FOV 平滑插值、开镜移速/灵敏度与 `GetAimPoint()` 准星射线抽离为 `Source/TPS_Shoot/Combat/AimComponent.h/.cpp`；彻底关闭 `ATPS_ShootCharacter` 常驻 `Tick`，`UAimComponent` 仅在开/关镜过渡期间按需开启 Tick 并到位即关（常态零 Tick 开销）；`TPS_ShootCharacter.cpp` 由 1,014 行压缩至 671 行，零蓝图破坏。
  8. **全工程历史双前缀类名与文件名规范化（100% 蓝图无损）**：通过 `git mv` 将 `AAEnemyAIController`、`AAProjectileBase`、`AATPSHUD`、`UUStateBarWidget`、`UUTPSMainHUD` 及 `UI/AMmoWidget.h/.cpp` 统一规范为单前缀类名与无前缀文件名，并在 `Config/DefaultEngine.ini` 的 `[CoreRedirects]` 配置完整类重定向表（含原 `UStatBarWidget` 链式更新与去重）。

### 2026-11-30 — 完成 Phase 2 轻量级「搜-打-撤」全套 C++ 闭环与调度系统全景指南
- **完成内容**：
  1. **玩法升级为轻量级真·搜打撤（ADR-006）**：在保留「以太之心」顶级大金与全局倒计时高潮的基础上，引入统一 `IInteractableInterface`、地图物资箱与阵亡舔包复用的 `ALootContainerActor`、以及 `COND_OwnerOnly` 同步的轻量背包 `ULootInventoryComponent`，实现“见好就收随时撤离 vs 贪心夺大金极限撤离”的真搜打撤博弈（无重度拖拽背包）。
  2. **完整落地 `Source/TPS_Shoot/Extraction/` + `GameMode` + `Character`**：
     - `ExtractionTypes.h` / `LootItemDataAsset.h` / `InteractableInterface.h` / `LootInventoryComponent.h/.cpp`
     - `TPS_ShootGameState.h/.cpp`（截止时间戳同步 + 本地 `GetServerWorldTimeSeconds()` 插值）
     - `LootContainerActor.h/.cpp`（内容仅服务端防透视、`BeginPlay` 服务端守卫）与 `AetherCoreActor.h/.cpp`（防同帧抢拾 + 贴地掉落）
     - `ExtractionZone.h/.cpp`（仅服务端 `ECC_Pawn` 重叠过滤）
     - `ATPS_ShootGameMode`（`EvaluateExtractionState()` 统一裁决、`Logout`/阵亡掉包防死局、`ServerTravel` 重开）与 `ATPS_ShootCharacter`（`PawnClientRestart` 兜底本地 0.1s 探测 + 按住 `E` 服务端权威读条 RPC + 死亡上报）
  3. **工程与文档沉淀**：
     - `.gitignore` 忽略 1.9 GB 的本地 `/Content/StarterBundle/` 与 `__pycache__/`，保持仓库轻量且不超 Git LFS 配额；
     - 新增 [Docs/04_Extraction_Dispatch_Guide.md](04_Extraction_Dispatch_Guide.md)，用单向数据流图、类职责边界表、5 条断点追踪链和改需求速查表彻底解决多类协作心智负担；同步更新 `Docs/01_Architecture.md`、`Docs/02_Roadmap.md`、`Docs/Specs/01_Extraction_Loop.md`。

### 2026-11-27 — 拼装三区环线科幻搜打撤大地图（`Maps/Lvl_SciFiExtraction`）
- **完成内容**：
  1. 以 `/Game/StarterBundle/ModularScifiHallways/Maps/SciFi_Example_E_Ext` 为蓝本（完全保留原地图与全部 C++ 代码不动），无头生成全新大地图 `/Game/ThirdPerson/Maps/Lvl_SciFiExtraction`。
  2. **三区环线布局（~61m × 76m，约为原图 3.2 倍面积）**：
     - `Sector_01_Entry`（出生与中枢区，保留原图观景窗经典起手构图）
     - `Sector_02_AetherVault`（东翼 180° 无缝拼接，深处布置能量柱底座与冷青信标作为「以太之心」核心区）
     - `Sector_03_ExtractionBay`（北翼无缝拼接，深处布置战术箱掩体与青绿信标作为撤离大厅）
     - `Connector_WestSkyBridge`（西侧观景天桥连接 S0 与 S2，形成东西双通道战术环线）
  3. **光照与性能一致性**：将 `PostProcessVolume2` 设为 `Unbound = True` 保持全图统一冷暖科幻光照氛围；全部 SpotLight / PointLight 统一设置 `MaxDrawDistance = 3200` / `MaxDistanceFadeRange = 800` 避免 UE 5.8 Lumen/VSM 远距过载。
  4. **开箱即玩配置**：`WorldSettings` 覆写 `BP_ThirdPersonGameMode`、布置 2 个双人联机 `PlayerStart`、4 只分区域守卫的 `BP_Whisper`、13 处战术箱掩体及覆盖全图的 `NavMeshBoundsVolume`。

### 2026-11-26 — 受击反馈系统（Spec 05）C++ 实现、命名修正与 HealthComponent Bug 修复
- **完成内容**：
  1. **规范化 `HitFeedbackConfig`**：将 `Effect/UHitFeedbackConfig.h/.cpp` 重命名为 `Effect/HitFeedbackConfig.h/.cpp`，类名由 `UUHitFeedbackConfig` 修正为 `UHitFeedbackConfig`；补充 `UCLASS(BlueprintType)`、`FatalHitVFX` 字段，并修复 `IsDataValid` 提前 `return` 导致校验逻辑不可达及缺少 `#if WITH_EDITOR` 保护的问题。
  2. **完善与修复 `UHealthComponent`**：修复 `BeginPlay` 中重复绑定两次 `OnTakeAnyDamage` 而漏绑 `OnTakePointDamage` 的问题；为 `FDamageTakenEvent` 补齐 `UPROPERTY(BlueprintReadOnly)` 与成员默认初始化（避免 `bIsHeadshot` 等栈内存脏值）；保留 `ApplyDamage(float)` 兼容入口。
  3. **实现 `UHitFeedbackComponent` 并挂载**：完成服务端订阅 `OnDamageTaken`、高频集火节流（致命一击豁免）、1 字节 `HitFlags` 压缩 `NetMulticast(Unreliable)` 广播、四元数法线+偏移旋转、`ENCPoolMethod::AutoRelease` Niagara 池化与音效衰减/并发控制；已在 `AEnemyBase` 与 `ATPS_ShootCharacter` 构造函数中挂载该组件。
  4. **文档同步**：同步更新 `Docs/01_Architecture.md`、`Docs/Specs/05_Hit_Feedback_System.md` 与本日志（本次仅改动 C++ 与 Markdown，未触碰任何 `.uasset` 避免与编辑器内特效制作冲突）。
  5. **定制机甲受击特效（UE MCP）**：为玩家机甲制作 4 层科幻机甲程序化受击材质（`M_MechHit_Sparks` 钛金火星、`M_MechHit_ElectricArc` 蓝白短路电弧、`M_MechHit_CoreFlash` 能量闪光+扩散冲击环、`M_MechHit_ScorchSmoke` 金属焦烟）及两套 `LoopBehavior=Once` 自动回收 Niagara 系统（`NS_MechHitImpact` 与 `NS_MechHitOverload`），并已接入 `DA_PlayerHitFeedConfig`。

### 2026-11-25 — 旗舰项目定位确认与 GitHub 级跨 AI 文档初始化
- **完成内容**：
  1. 全面盘点 `TPS_Shoot_Original_5_8` 全部 C++ 源码与蓝图资产，确认现有双槽武器、ADS、复制血量、以及高完成度的敌人近战状态机基线。
  2. 明确核心玩法定位：**可联机 TPS 类《三角洲行动》搜-打-撤模式**（第一关目标「非洲之星」+ 撤离点倒计时守点结算）。
  3. 明确核心亮点优先级：**联机同步与网络优化（第一核心）** > **高扩展敌人框架与远程 AI（第二核心）** > **小刀 3 号槽与极简 UI/3C**。
  4. 建立完整文档体系：`README.md`、`AGENTS.md`（内置「新增功能必同步更新 Markdown」强约束）、`Docs/01_Architecture.md`、`Docs/02_Roadmap.md`、`Docs/03_Progress_Log.md`、`Docs/Specs/_TEMPLATE.md` 及 4 份核心 Spec 草案。
  5. 补齐仓库根目录 `.gitattributes`，将 `*.uasset` 与 `*.umap` 纳入 Git LFS 托管。
  6. 完成受击反馈系统架构设计定稿（`Docs/Specs/05_Hit_Feedback_System.md`）：选定 `UHealthComponent` 统一收口伤害上下文 + `UHitFeedbackComponent` + `UHitFeedbackConfig`（DataAsset）解耦方案（ADR-005）。

---

## 架构决策记录（ADR）

### ADR-001：核心玩法定型为类《三角洲行动》多人搜打撤闭环
- **背景**：项目已有射击手感与近战敌人，但缺乏完整的局内目标、驱动力与结算闭环。
- **决策**：采用「夺取高价值目标（非洲之星）-> 撤离点守点倒计时 -> 成功/失败结算」作为第一关核心闭环，而非单纯靶场或无限波次。
- **结果**：玩法辨识度极高，天然串起多人合作、目标物归属同步、守点防守与切刀跑图撤离等核心工程点。

### ADR-002：将「联机同步与网络优化」定为第一技术亮点
- **背景**：本项目是用户最主打的实习作品，且已与另一项目 `Aura_5_8`（GAS RPG）形成互补；TPS 战斗/客户端岗位高度看重网络工程能力。
- **决策**：设立独立网络优化专项（客户端开火表现先行、`COND_OwnerOnly`/`COND_SkipOwner`、高频射击弹道信道优化、弱网模拟与 `stat net` 量化对比），用实测数据支撑简历与面试。

### ADR-003：在现有 `UEnemyCombatComponent` 基础上做策略化扩展以支撑远程敌人
- **背景**：当前敌人战斗组件已具备完善的服务端 `AttackId` 状态机与 DataAsset 校验，但命中执行写死了近战几何判定。
- **决策**：不推翻重写，而是将“招式执行层”抽离为可扩展策略接口/对象（近战挥砍 vs 远程射击），同时结合 EQS 支撑远程站位与掩体战术，验证框架可扩展性。

### ADR-004：强制推行 Living Documentation（新增功能必同步更新 Markdown）
- **背景**：项目将由 Antigravity 与本地 GPT Agent 双 AI 协作推进，代码高频演进易导致文档失真。
- **决策**：将“每新增一个功能必须同步更新 `Docs/` 对应 Markdown 文档”写入 `AGENTS.md` 硬性规范，确保跨 AI 零漂移与面试复盘素材实时沉淀。

### ADR-005：受击反馈采用「HealthComponent 统一伤害管道 + 独立 HitFeedbackComponent + DataAsset」
- **背景**：需同时覆盖玩家与敌人的受击特效，并兼顾后续爆头倍率、击杀强化特效、Hitmarker 与联机带宽控制。
- **决策**：由 `UHealthComponent` 通过 `OnTakePointDamage`（缓存命中点）+ `OnTakeAnyDamage`（单次扣血消费）统一收口并广播 `OnDamageTaken`；独立的 `UHitFeedbackComponent` 订阅该事件，经服务端频控节流后用 `Unreliable` Multicast（压缩坐标/法线 + 1 字节 `HitFlags`）读取 `UHitFeedbackConfig` DataAsset 播特效。
- **结果**：彻底杜绝双倍扣血，数值与表现零耦合，所有伤害来源自动复用，网络包体极小。

### ADR-006：升级为「轻量级真·搜打撤」（方案 B）并固化单向调度边界
- **背景**：纯单线夺宝（必拿唯一目标 -> 撤离）缺乏“搜物资、见好就收 vs 贪心冲大金”的搜打撤核心心理博弈，但重度多格拖拽背包又会严重拖慢 3 月前联机优化与 AI 进度。
- **决策**：采用极轻量的 `IInteractableInterface` + `ALootContainerActor`（地图箱与阵亡舔包复用）+ `ULootInventoryComponent`（`COND_OwnerOnly` 物品清单 + 全员可见总价值）；默认随时可撤，拾取「以太之心」即开启全局倒计时并锁定持有人进圈撤离；`GameMode` 用单一 `EvaluateExtractionState()` 收口所有状态变化，并输出 `Docs/04_Extraction_Dispatch_Guide.md` 固化职责边界。
- **结果**：用可控的 ~2 天 C++ 成本获得完整搜-打-撤体验，同时天然沉淀了 `COND_OwnerOnly`、多态交互、服务端读条防作弊与断线掉包等高质量联机面试素材。
