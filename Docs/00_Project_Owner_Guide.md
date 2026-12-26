# TPS_Shoot 个人项目自读手册（Owner's Guide）

> **用途**：专门写给你自己看的“外置大脑”——隔几天再打开工程、准备改某个功能、或者面试前 15 分钟速览复盘，看这一份就能把整个项目从头到尾串起来。
> **对应状态**：2026-12-15 · Unreal Engine 5.9 · 分支 `upgrade/ue5.8` · 1–4 人合作 PvE 搜-打-撤 TPS（纯 UE C++ 组件化架构，不引入 GAS）。

---

## 一、30 秒看懂你的项目现在是什么

- **一句话定位**：科幻科研基地背景的 **1–4 人联机合作「搜-打-撤」TPS**。玩家在 3D 准备室集结准备 → 无缝进入科研基地 → 探索搜箱、管理 6×4 网格背包、对抗 Whisper 敌人 → 选择“见好就收直接撤离”或“夺取顶级大金「以太之心」触发全局倒计时极限撤离” → 统一结算 → 8 秒后原队自动回厅开启下一局。
- **核心架构铁律（所有系统都遵守）**：
  1. **服务端权威（Server Authority）**：扣血、弹药、开箱、背包格子、大金归属、撤离裁决、大厅准入与倒计时**全在服务端算**；客户端只发操作意图（RPC）和做表现。
  2. **按可见范围分层同步**：个人背包明细仅本人可见（`COND_OwnerOnly`）；箱内物资仅服务端持有（防透视）；本地能算出来的数据（24 格占用表、倒计时剩余秒数）绝不走网络。
  3. **C++ 与蓝图分层**：C++ 管状态机、数据、网络与生命周期；蓝图管模型/特效/音效/UMG 外观与关卡摆放。
- **目录规则**：所有源码统一放在 `Source/TPS_Shoot/Public/`（头文件）和 `Source/TPS_Shoot/Private/`（实现文件），按子系统镜像分组。

---

## 二、全局架构图与 7 大模块地图

```mermaid
flowchart LR
    subgraph Lobby["1. 四人准备室 (Lvl_Lobby)"]
        LGM["ALobbyGameMode\n准入/座位/3s倒计时/切图"]
        LGS["ALobbyGameState\n阶段/截止时间/PlayerArray"]
        LPC["ALobbyPlayerController\n固定镜头/UI/Ready&Start RPC"]
        LUI["ULobbyWidget\n4席卡片/倒计时"]
    end

    PS["ATPS_ShootPlayerState\n跨图身份证 (bIsHost/Slot/Ready)\nCopyProperties保留座位"]

    subgraph Match["2. 科研基地对局 (Lvl_SciFiExtraction_Expanded)"]
        Char["ATPS_ShootCharacter\n载体+输入转发"]
        Aim["UAimComponent\n开镜ADS(按需Tick)"]
        Combat["UCombatComponent\n武器槽/开火/换弹/切枪"]
        Weapon["AWeaponBase + AProjectileBase"]
        Health["UHealthComponent + UHitFeedbackComponent"]
        Enemy["AEnemyBase + AEnemyAIController\n+ UEnemyCombatComponent"]
        Interact["UInteractionComponent\n0.1s扫描 + 按E双端读条"]
        Inv["ULootInventoryComponent\n6x4网格/旋转/FFD整理/丢弃"]
        WorldObj["ALootContainerActor / AAetherCoreActor\n/ AExtractionZone"]
        GM["ATPS_ShootGameMode\n唯一撤离裁判/掉包/回厅"]
        GS["ATPS_ShootGameState\n原子结算MatchSummary/时间戳"]
        HUD["ATPSHUD -> UTPSMainHUD\n血条/弹药/准星/交互/撤离/背包"]
    end

    LGM -- "ServerTravel ?FromLobby" --> GM
    GM -- "结算8秒后 ReturnToLobby" --> LGM
    Lobby -. "共用并跨图复制" .-> PS
    Match -. "共用并跨图复制" .-> PS
    Char --> Aim
    Char --> Combat --> Weapon --> Health
    Enemy --> Health
    Char --> Interact --> WorldObj --> Inv
    WorldObj --> GM --> GS --> HUD
    Inv --> HUD
```

### 7 大模块一眼定位

| 模块 | 目录 | 核心类 | 干什么用 |
| :--- | :--- | :--- | :--- |
| **① 四人准备室** | `Lobby/` + `UI/LobbyWidget` + `TPS_ShootPlayerState` | `ALobbyGameMode`、`ALobbyGameState`、`ALobbyPlayerController`、`ALobbyStage`、`ULobbyWidget`、`ATPS_ShootPlayerState` | 4 席 Listen Server 准备室、准入拦截、3D 待机展示、3 秒开局倒计时、无缝进图与回厅保座。 |
| **② 角色与输入** | 根目录 + `Combat/AimComponent` | `ATPS_ShootCharacter`、`ATPS_ShootPlayerController`、`UAimComponent` | 玩家移动/视角、Enhanced Input 绑定（含 Tab/Esc 背包 IA）、按需 Tick 的开镜平滑过渡、断线前抢先掉包。 |
| **③ 武器与战斗** | `Combat/CombatComponent` + `TPSWeapon/` + `Projectile/` | `UCombatComponent`、`AWeaponBase`、`AProjectileBase` | 主/副武器双槽、全自动开火节流、三段定时切枪、换弹取消、物理子弹单次命中扣血。 |
| **④ 生命与受击** | `Health/` + `Effect/` | `UHealthComponent`、`UHitFeedbackComponent`、`UHitFeedbackConfig` | 点伤害缓存 + 统一单次扣血、死亡广播、局终免伤；节流 + 1 字节 `HitFlags` 广播机甲火花与音效。 |
| **⑤ 敌人 AI** | 根目录 + `AI/` + `Combat/EnemyCombat*` | `AEnemyBase`、`AEnemyAIController`、`UEnemyCombatComponent`、`UEnemyCombatConfig`、`UBTTask_EnemyAttack` | 视觉感知 + 受击仇恨防抖 + 目标丢失/死亡重索敌；服务端前摇-命中-后摇-冷却状态机 + `AttackId` 防串台。 |
| **⑥ 搜打撤与背包** | `Extraction/` + `TPS_ShootGameMode` | `UInteractionComponent`、`IInteractableInterface`、`ALootContainerActor`、`AAetherCoreActor`、`AExtractionZone`、`ULootInventoryComponent`、`ATPS_ShootGameMode`、`ATPS_ShootGameState` | 统一交互契约、防透视物资箱/舔包、6×4 空间网格背包、以太之心大金警报、撤离裁决与事务掉包。 |
| **⑦ 本地 HUD** | `UI/` + `Content/ThirdPerson/Blueprints/UI/` | `ATPSHUD`、`UTPSMainHUD`、`UBackpackWidget`、`UBackpackItemWidget`、`UExtractionStatusWidget`、`UInteractionPromptWidget`、`UAmmoWidget`、`UStateBarWidget`、`UCrosshairWidget` | 纯客户端数据绑定与事件驱动刷新；`WBP_*` 蓝图只管排版样式和表现。 |

---

## 三、6 条核心主干链路（忘掉文件数，只记这 6 条线）

### 链路 1：大厅准备 → 无缝进图 → 撤离结算 → 原队回厅
1. 房主进 `Lvl_Lobby?listen`，固定占 0 号位并自动准备；队友连入经过 `PreLogin` + `InitNewPlayer` 双重准入校验，分配 1–3 号空位。
2. 队员点准备发 `ServerSetReady`，房主全员就绪后点开始发 `ServerStartGame` → 服务端起 3 秒倒计时（期间有人退出立刻 `CancelCountdown`）。
3. 3 秒到点二次复核 → `ServerTravel("/Game/ThirdPerson/Maps/Lvl_SciFiExtraction_Expanded?FromLobby", true)`；`LobbyPlayerController::PreClientTravel` 自动拆掉大厅 UI 恢复游戏输入。
4. 扩展地图 `InitGame` 识别 `?FromLobby` 开启 `bFromLobby` 和无缝切图，`PreLogin` 拒绝局中补位（`MatchInProgress`）。
5. 局终 `FinalizeMatch` 结算停机，等 **8 秒** 后 `ReturnToLobby()` 无缝切回 `Lvl_Lobby`。`ATPS_ShootPlayerState::CopyProperties()` 只拷房主与座位号，队员回厅自动变为未准备，可直接开第二局。

### 链路 2：射击 → 命中扣血 → 机甲受击反馈
- 本地按左键 → `UCombatComponent` 发 `ServerFire` → `AWeaponBase` 扣弹并生成 `AProjectileBase` → 子弹碰撞触发 `ApplyPointDamage` → `UHealthComponent` 合并单次扣血并广播 `OnDamageTaken` / `OnDeath` → `UHitFeedbackComponent` 节流后通过 `Unreliable Multicast` 播机甲火花与受击音效。

### 链路 3：敌人感知 → 行为树追击 → 服务端近战判定
- `AEnemyAIController` 通过 Sight 视觉感知或受击上报 `NotifyDamagedBy` 选定目标写入黑板 → 行为树运行 `UBTTask_EnemyAttack` → `UEnemyCombatComponent` 在服务端推进前摇/命中窗口/后摇，命中窗口执行距离、扇形、遮挡三道校验后扣血；玩家死亡或断线时立即调用 `ReevaluateTarget` 切换视野内其他存活队友。

### 链路 4：靠近物体 → 按住 E 搜箱 / 夺大金
- 本地 `UInteractionComponent` 每 0.1s 球形扫描身边最近合法的 `IInteractableInterface`（默认探测半径与目标 `MaxInteractDistance` 均为 260cm）。
- 按住 E 本地立刻走进度条并锁定 `LocalInteractingTarget` 防跳字，同时发 `ServerStartInteract`；服务端启动权威定时器，到期二次校验后调用目标的 `ServerExecuteInteract`，最后发 `ClientNotifyInteractEnded` 驱动 HUD 结束读条或弹入包提示。

### 链路 5：6×4 空间网格背包（装填 / 整理 / 丢弃）
- **入包**：先合并同类未满堆叠 → 剩余走 `FindFirstFitPosition`（行优先扫描，长方形原方向放不下自动尝试旋转 90°）→ 搜箱时支持部分拾取，装不下的留在箱内并发 `ClientNotifyInventoryFull`。
- **整理**：`ServerSortAndRepack` 拷贝临时数组，按“大金优先 → 面积 → 品质 → 估值”降序在空白临时网格试排，**全部成功才 `MoveTemp` 原子替换**，失败原样回滚。
- **丢弃**：普通物资先确认 `GameMode` 在前方 90cm 成功生成单件掉落箱，再扣背包释格；以太之心则贴地重现并重评撤离条件。
- **UI 联动**：`Tab` / `Esc` 已统一迁至 `ATPS_ShootPlayerController` 的 Enhanced Input IA 资产；开包前强停开火/瞄准/交互/跳跃，切 `UIOnly`；通过归一化 `FAnchors` 适配任意分辨率；死亡或结算自动关包。

### 链路 6：撤离裁决与阵亡/断线事务掉包
- 大金被拾取、撤离区人数变化、玩家阵亡/离场、队伍总价值变化，全部统一收口到 **`ATPS_ShootGameMode::EvaluateExtractionState()`**：
  - 需要核心或已触发核心倒计时时：存活的持有人必须在撤离区内才开启 5s 撤离读条；
  - 否则：存活队员进圈且全队总价值达标即可撤离。
- 玩家断线时，`ATPS_ShootPlayerController::PawnLeavingGame()` 抢在销毁 Pawn 前通知 `HandlePlayerLeaving` 掉包，并用 `LootDroppedCharacters` 集合幂等防重；所有掉包均“先确认生成掉落箱成功，再清空背包”。

---

## 四、最容易忘的 8 个工程与联机要点（防踩坑 + 面试速记）

1. **网络只传最小真源**：`GridCells[24]` 不复制，客户端在 `OnRep_LootItems` 本地重建；倒计时不每秒同步，只同步服务端截止时间戳 `Deadline`，客户端用 `GetServerWorldTimeSeconds()` 自己算剩余秒数；箱子 `LootContents` 仅服务端持有防透视。
2. **物品定位用 `InstanceId` 不用数组下标**：删除或整理会导致 `TArray` 下标漂移，弱网下容易误删错装备。
3. **大厅为什么用 `GenericPlayerInitialization` 而不是 `PostLogin`**：无缝切图回厅不走 `PostLogin`，但首次登录和无缝回厅都会走 `GenericPlayerInitialization`。
4. **大厅为什么 `PreLogin` + `InitNewPlayer` 双重检查**：防高并发登录时两个人同时通过 `PreLogin` 造成超员，或登录半途房主已开始倒计时。
5. **远端客户端防对象晚到达**：`LobbyPlayerController` 用 `GameStateSetEvent` + `OnRep_PlayerState`；`BackpackWidget` 用 `EnsureMatchStateBound()` 补绑，彻底避免远端早初始化漏绑委托。
6. **断线掉包为什么覆写 `PawnLeavingGame`**：UE 5.8 中 `PlayerController::Destroyed` 会先销毁 Pawn 再进 `GameMode::Logout`，不提前处理就拿不到角色背包。
7. **局终为什么不能只靠 UI 屏蔽输入**：结算时 `FinalizeMatch()` 在服务端权威停掉所有玩家战斗/移动和所有敌人 AI，并开启 `HealthComponent` 局终免伤，防止结算背景里继续互打。
8. **历史改名蓝图无损**：6 个旧双前缀类均已在 `Config/DefaultEngine.ini` 配置 `[CoreRedirects]`，改任何暴露给蓝图的反射名都要先评估重定向。

---

## 五、“我想改或查某件事，应该去哪找？”速查表

| 你想做的事 | 直接去这里 |
| :--- | :--- |
| 改大厅人数上限 / 3 秒倒计时 / 准入规则 | [LobbyGameMode.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Private/Lobby/LobbyGameMode.cpp)、[LobbyGameState.h](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Public/Lobby/LobbyGameState.h) |
| 改大厅相机、4 个展示位、UI 卡片逻辑 | [LobbyPlayerController.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Private/Lobby/LobbyPlayerController.cpp)、[LobbyWidget.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Private/UI/LobbyWidget.cpp) |
| 改回厅等待秒数（默认 8 秒）或撤离规则 | [TPS_ShootGameMode.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Private/TPS_ShootGameMode.cpp)（`FinalizeMatch` / `EvaluateExtractionState`） |
| 改交互距离（默认 260cm）或读条逻辑 | [InteractionComponent.h](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Public/Extraction/InteractionComponent.h) + 各物体 `MaxInteractDistance`（箱子/大金） |
| 改背包格子大小（默认 6×4）、旋转、整理、丢弃 | [LootInventoryComponent.h](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Public/Extraction/LootInventoryComponent.h) / [.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Private/Extraction/LootInventoryComponent.cpp) |
| 改背包开关快捷键、输入防呆、关闭逻辑 | [TPS_ShootPlayerController.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Private/TPS_ShootPlayerController.cpp)、[BackpackWidget.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Private/UI/BackpackWidget.cpp) |
| 改武器射击、换弹、切枪或弹药复制 | [CombatComponent.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Private/Combat/CombatComponent.cpp)、[WeaponBase.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Private/TPSWeapon/WeaponBase.cpp) |
| 改敌人索敌、攻击状态机或扩展远程敌人 | [EnemyAIController.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Private/AI/EnemyAIController.cpp)、[EnemyCombatComponent.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_9/Source/TPS_Shoot/Private/Combat/EnemyCombatComponent.cpp) |
| 看详细排错调用链或历史 Bug 复盘 | [04_Extraction_Dispatch_Guide.md](04_Extraction_Dispatch_Guide.md)、[01_Extraction_Lifecycle_And_Sync_Fixes.md](优化与debug/01_Extraction_Lifecycle_And_Sync_Fixes.md) |

---

## 六、常用调试与测试命令速查

- **编辑器快速测大厅（1–4 人）**：打开 `/Game/ThirdPerson/Maps/Lvl_Lobby`，PIE 选择 `Play As Listen Server`（`Config/DefaultEngine.ini` 已配 `net.AllowPIESeamlessTravel=1`）。
- **单独调试战斗/搜撤**：直接打开 `/Game/ThirdPerson/Maps/Lvl_SciFiExtraction_Expanded` 点 Play（不带 `?FromLobby`，走独立调试模式）。
- **PIE 模拟客户端真实断线**：在 Client 窗口按 `` ` `` 输入 `disconnect`（不要直接点窗口 `×`，单进程 PIE 点 `×` 会把全房关掉）。
- **独立进程直连（Win64 Development 包）**：
  - 启动参数：`-windowed -ResX=1280 -ResY=720 -log`
  - 房主控制台：`open /Game/ThirdPerson/Maps/Lvl_Lobby?listen`
  - 远端控制台：`open 127.0.0.1:7777`（跨机换房主局域网 IPv4，端口以房主日志为准）
- **弱网压测命令**：`Net PktLag=80`、`Net PktLagVariance=20`、`Net PktLoss=2`、`stat net`

---

## 七、现在做到哪了 & 接下来怎么走

1. **已完成**：角色 3C、双槽武器射击、生命与机甲受击反馈、Whisper 近战 AI、轻量搜-打-撤核心闭环、6×4 空间网格背包与 UI、4 人准备室与无缝进图/回厅（PIE 已测）。
2. **当前卡点（M3.4）**：先打 Win64 Development 包验证**同机双进程 & 真实双机直连**（注意打包前把 `Lvl_Lobby` 加进 `MapsToCook`），跑通后接入轻量主菜单 `Lvl_MainMenu` + `UTPSSessionSubsystem`（Host / Join / Leave），后续再接 Steam 邀请。
3. **之后的两个大简历亮点**：
   - **联机网络优化（M3.3 基线 → M3.1 开火表现先行 → M3.2 精准复制与高频弹道优化 → 量化对比报告）**；
   - **敌人战斗框架扩展（策略解耦 + 远程敌人 + EQS 战术站位）**，最后补齐第三装备槽（小刀）与双端演示录屏。

