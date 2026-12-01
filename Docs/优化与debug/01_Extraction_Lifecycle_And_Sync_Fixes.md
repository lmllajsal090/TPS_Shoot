# 01：搜-打-撤系统生命周期、状态同步与 AI 索敌问题复盘与修复记录

> **日期**：2026-12-01
> **涉及模块**：`TPS_ShootGameMode`、`TPS_ShootGameState`、`TPS_ShootPlayerController`、`TPS_ShootCharacter`、`LootInventoryComponent`、`AetherCoreActor`、`HealthComponent`、`AEnemyAIController`
> **验证结果**：`TPS_ShootEditor Win64 DebugGame` UBT 编译 `0 Error / 0 Warning`

---

## 一、高优先级问题（P1）复盘与修复

### P1-1：玩家断线时，战利品与以太之心可能无法正常掉落

- **当时犯的错**：
  - 把断线掉包逻辑只放在了 `ATPS_ShootGameMode::Logout(AController* Exiting)` 中，以为只要写在 `Super::Logout(Exiting)` 之前就一定能拿到 `Exiting->GetPawn()`。
- **为什么会出错（UE 5.8 引擎生命周期根因）**：
  - 核查 UE 5.8 源码后，客户端断线销毁控制器的实际顺序可能是：
    ```text
    APlayerController::Destroyed()
      -> PawnLeavingGame() [直接销毁 Pawn]
      -> AController::Destroyed()
      -> AGameModeBase::Logout() [此时 GetPawn() 可能已为 nullptr!]
    ```
  - 一旦 `Pawn` 在 `Logout()` 前已被销毁，就会导致普通战利品不生成掉落包、以太之心不掉落、存活队友陷入死局。
- **如何修复**：
  1. 在 [TPS_ShootPlayerController.h](../../Source/TPS_Shoot/TPS_ShootPlayerController.h) / [TPS_ShootPlayerController.cpp](../../Source/TPS_Shoot/TPS_ShootPlayerController.cpp) 覆写 `PawnLeavingGame()`，在 `Super::PawnLeavingGame()` 销毁 Pawn **之前**，服务端提前调用 `ATPS_ShootGameMode::HandlePlayerLeaving(this, LeavingChar)`。
  2. 在 [TPS_ShootGameMode.h](../../Source/TPS_Shoot/TPS_ShootGameMode.h) 引入 `TSet<TWeakObjectPtr<ATPS_ShootCharacter>> LootDroppedCharacters`，使 `HandleCharacterLootDrop()` 具备**幂等性**；`Logout()` 保留作兜底，但绝不会与 `PawnLeavingGame()` 或 `HandlePlayerDied()` 重复掉包。
- **沉淀的工程原则**：
  - **涉及 Pawn 数据回收的离场钩子必须放在 `PawnLeavingGame()`，且所有“死亡/断线”共用清理入口必须做幂等保护。**

---

### P1-2：对局结束（撤离成功 / 失败）后，战斗、交互、伤害与敌人 AI 未在服务端真正停止

- **当时犯的错**：
  - `CompleteExtraction()` 与 `FailMatch()` 只清掉了撤离计时器并修改了 `GameState` 阶段，以为结算弹窗屏蔽本地输入就够了。
- **为什么会出错**：
  - 客户端 UI 禁止输入无法替代服务端权威停机：结算画面弹出后，玩家仍可能继续收到延迟 RPC 开火/换弹/交互，场上已激活的怪物仍会继续追击挥砍，甚至在“撤离成功”后把玩家打死导致状态混乱。
- **如何修复**：
  1. 在 [TPS_ShootGameMode.cpp](../../Source/TPS_Shoot/TPS_ShootGameMode.cpp) 建立统一终局收口 `FinalizeMatch(EndPhase, Reason, ExtractedValue)`，由 `CompleteExtraction()` 和 `FailMatch()` 共用：
     - 清理所有撤离与倒计时定时器；
     - 原子写入 `GameState` 结算摘要；
     - 遍历全部 `ATPS_ShootCharacter` 调用 `HandleMatchEnded()`（服务端停交互、停火、取消换弹/切枪、禁移动，并下发 `ClientHandleMatchEnded()` RPC 同步停止客户端本地射击/交互/准星）；
     - 遍历全部 `AEnemyBase` 取消当前攻击（`CancelAttack()`）并调用 `AAEnemyAIController::StopAI("MatchEnded")` 停止行为树与感知。
  2. 在 [TPS_ShootCharacter.cpp](../../Source/TPS_Shoot/TPS_ShootCharacter.cpp) 的开火/换弹/切枪/交互入口及 [HealthComponent.cpp](../../Source/TPS_Shoot/Health/HealthComponent.cpp) 的 `ApplyDamageInternal()` 统一加 `GameState->IsMatchEnded()` 守卫。
- **沉淀的工程原则**：
  - **对局结束是权威服务端生命周期事件，必须由 GameMode 统一冻结玩家行动、伤害结算与 AI 逻辑，UI 只负责展示。**

---

### P1-3：阵亡掉落包生成失败时，玩家背包已被提前清空导致物资凭空消失

- **当时犯的错**：
  - `HandleCharacterLootDrop()` 原先的执行顺序是：先调 `Inventory->ExtractAllItemsForDrop()` 清空背包，再去检查 `DeathCrateClass` 是否配置并调用 `SpawnActor()`。
- **为什么会出错**：
  - 如果蓝图漏配 `DeathCrateClass` 或生成 Actor 失败（碰撞/世界状态异常），玩家背包已经被清空，所有物资永久丢失。
- **如何修复**：
  1. 在 [LootInventoryComponent.h](../../Source/TPS_Shoot/Extraction/LootInventoryComponent.h) 新增只读检查 `HasDroppableItems(bool bExcludeAetherCore)`（不修改背包）。
  2. 在 [TPS_ShootGameMode.cpp](../../Source/TPS_Shoot/TPS_ShootGameMode.cpp) 改为**事务型顺序**：先校验 `HasDroppableItems` 与 `DeathCrateClass` -> 射线找地面 -> 成功 `SpawnActor<ALootContainerActor>` -> 确认容器有效后**最后**才调用 `ExtractAllItemsForDrop()` 提交清空并注入掉落包；若前面任意一步失败，原背包保持不变并输出日志告警。
- **沉淀的工程原则**：
  - **跨对象状态转移（如掉包/交易/装备）必须遵循“先校验并准备好目标 -> 再提交源端扣减”，避免半截失败丢数据。**

---

### P1-4：敌人丢失或击杀当前目标后，不会主动切换追击仍在视野内的其他玩家

- **当时犯的错**：
  - [AEnemyAIController.cpp](../../Source/TPS_Shoot/AI/AEnemyAIController.cpp) 在 `HandleSightUpdated()` 中，当当前目标 `CurrentTarget` 脱离视野时只执行了 `BlackboardComponent->ClearValue(TargetActorKey)`。
- **为什么会出错**：
  - UE 的 `UAISense_Sight` 默认仅在感知状态发生变化（`OnPerceptionChange`）时触发回调；如果玩家 B 早已在视野中且状态未变，玩家 A 脱离视野或死亡后，不会再为玩家 B 触发新的感知事件，敌人就会原地发呆无视眼前的玩家 B。
- **如何修复**：
  1. 在 [AEnemyAIController.h](../../Source/TPS_Shoot/AI/AEnemyAIController.h) / [AEnemyAIController.cpp](../../Source/TPS_Shoot/AI/AEnemyAIController.cpp) 新增 `SelectBestPerceivedTarget()`（通过 `GetAIPerceptionComponent()->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(), PerceivedActors)` 主动筛选视野内最近的存活玩家）与 `ReevaluateTarget(ExcludedTarget)`。
  2. 丢失当前目标时立即调用 `ReevaluateTarget(Player)`；同时在 `GameMode::HandlePlayerDied()` 和 `HandlePlayerLeaving()` 时通知场上所有敌人调用 `ReevaluateTarget()`，玩家阵亡或掉线瞬间无缝切火存活队友。
- **沉淀的工程原则**：
  - **依赖边缘触发（Edge-Triggered）感知事件做索敌时，每当当前目标失效，必须主动扫描当前已感知集合兜底重选。**

---

## 二、中优先级问题（P2）复盘与修复

| 编号 | 当时的问题 | 根因与风险 | 修复方案与代码位置 |
| :--- | :--- | :--- | :--- |
| **P2-1** | 启用非零撤离价值门槛时，玩家已在撤离圈内等待、队友随后搜满价值不会自动开撤 | `EvaluateExtractionState()` 仅在进出圈/拿大金/阵亡时触发，未监听普通背包价值变化 | 在 [LootInventoryComponent.cpp](../../Source/TPS_Shoot/Extraction/LootInventoryComponent.cpp) `RecalculateSummary()` 总价值变化时回调 `ATPS_ShootGameMode::HandleSquadLootValueChanged()` 动态重评 |
| **P2-2** | `MatchPhase`、`FailReason`、`SquadExtractedTotalValue` 分开复制，结算瞬间存在属性顺序竞态风险 | 依赖服务端赋值先后不能严格保证客户端在同一个 `OnRep` 回调里同时读到完整结算字段 | 在 [ExtractionTypes.h](../../Source/TPS_Shoot/Extraction/ExtractionTypes.h) 新增原子结构体 `FExtractionMatchSummary`，在 [TPS_ShootGameState.h](../../Source/TPS_Shoot/Extraction/TPS_ShootGameState.h) 改为单属性 `ReplicatedUsing = OnRep_MatchSummary`（对外 Getter 与委托零破坏） |
| **P2-3** | 客户端本地自行推进交互读条，服务端拒绝或中途取消时没有明确结果回执 | 客户端进度条可能跑到头显得像“已成功”，实际未拿到物资 | 在 [TPS_ShootCharacter.h](../../Source/TPS_Shoot/TPS_ShootCharacter.h) / `.cpp` 新增 `ClientNotifyInteractEnded(TargetActor, bSucceeded)` Client RPC 与 `OnInteractResult` 委托，所有拒绝/取消/完成路径均显式回传结果 |
| **P2-4** | `AAetherCoreActor::TryPickUp()` 先赋值 `Carrier` 再判断 `AetherCoreItemData` 和背包组件 | 若资产漏配，仍会隐藏以太之心并错误拉响倒计时警报 | 在 [AetherCoreActor.cpp](../../Source/TPS_Shoot/Extraction/AetherCoreActor.cpp) 将 `IsValid(AetherCoreItemData)` 与 `IsValid(Inventory)` 前置校验移到写入 `Carrier` 之前，失败直接报错返回 `false` |
| **P2-5** | `ObjectiveCountdownDuration` 允许填 `0`，但 `StartOrResumeCountdown()` 提前返回导致进入无计时器的 `CountdownActive` | 配置语义与状态机流转矛盾 | 在 [TPS_ShootGameMode.cpp](../../Source/TPS_Shoot/TPS_ShootGameMode.cpp) 将 `StartOrResumeCountdown()` 改为返回 `bool`，明确 `0` 表示“无倒计时限制”，不置 `bCountdownTriggered` 也不切入 `CountdownActive` |

---

## 三、开发阶段顺带踩过的典型 UE 5.8 / 联机小坑备忘

1. **客户端 `BeginPlay` 误清空非复制容器**：`ALootContainerActor::LootContents` 仅服务端持有防透视，`BeginPlay()` 若不加 `HasAuthority()` 守卫，客户端会把所有箱子本地误判为空并锁死交互。
2. **动态移动的目标物忘开位移复制**：`AAetherCoreActor` 掉落在新坐标时必须开启 `SetReplicateMovement(true)`，否则客户端看到的实体仍停留在旧底座。
3. **`UActorComponent` 忘开默认复制**：`ULootInventoryComponent` 构造函数必须写 `SetIsReplicatedByDefault(true)`，否则 `DOREPLIFETIME` 静默失效。
4. **联机客户端 `BeginPlay` 晚于/早于 Controller 同步**：`ATPS_ShootCharacter` 本地交互探测定时器需在 `PawnClientRestart()` 兜底启动，避免纯客户端上 `BeginPlay` 时 `IsLocallyControlled()` 尚为 `false`。
5. **`const` 成员函数调 `AAIController::GetPerceptionComponent()` 编译失败**：`GetPerceptionComponent()` 在引擎声明中非 `const`，在 `const` 查询函数里应调用 `GetAIPerceptionComponent()`。
6. **蓝图新增视觉组件残留物理碰撞**：通过脚本给已有场景蓝图挂载光柱网格时，必须同时配置模板与已有场景实例的 `NoCollision` 与 `override_materials`，防止光柱变成隐形墙挡人和挡子弹。

---

## 四、后续专项优化待办（本目录后续递增记录）

- **`02_Network_Optimization_Report.md`（Phase 3 专项）**：先做弱网 `stat net` 基线压测，再依次落地客户端开火表现先行、弹药 `COND_OwnerOnly`、全自动子弹信道优化、武器附着冗余位移清理与骨骼更新权衡，形成量化对比表。
- **架构瘦身重构（已完成）**：已将 `ATPS_ShootCharacter` 中的交互探测、读条与相关 RPC 抽离为独立 `Source/TPS_Shoot/Extraction/InteractionComponent.h/.cpp`（零蓝图破坏，角色源码从 1,014 行降至 ~760 行）。
