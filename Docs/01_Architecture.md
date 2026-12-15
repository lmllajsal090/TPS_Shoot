# TPS_Shoot 项目架构快照（基线版本）

> 本文档记录 `TPS_Shoot_Original_5_8` 当前已落地的 C++ 与蓝图架构，作为每次迭代的事实基准。
> **维护约定**：每新增或重构一个功能模块，必须同步更新本文件。

---

## 1. 技术栈与模块配置

- **引擎版本**：Unreal Engine 5.8（从 UE 5.7 升级迁移）
- **主模块**：`TPS_Shoot`（[TPS_Shoot.Build.cs](../Source/TPS_Shoot/TPS_Shoot.Build.cs)）
- **Public 依赖**：`AIModule`, `GameplayTasks`, `Core`, `CoreUObject`, `Engine`, `InputCore`, `EnhancedInput`, `UMG`, `Slate`, `Niagara`
- **启用插件**：`ModelingToolsEditorMode`, `RetargetAssistant`, `PlayFabParty`（Win64 联机支持）
- **默认关卡与模式**（`Config/DefaultEngine.ini`）：
  - 默认地图：`/Game/ThirdPerson/Maps/Lvl_SciFiExtraction_Expanded`
  - 默认 GameMode：`/Game/ThirdPerson/Blueprints/BP_ThirdPersonGameMode`

---

## 四人准备室

`Lvl_Lobby` 通过 World Settings 指定 `ALobbyGameMode`。预览使用关卡中的 `ALobbyStage` 相机和四个待机模型。它们不生成战斗角色，也不持有背包。对局与大厅共用 `ATPS_ShootPlayerState`。

| 职责 | 实现 |
| --- | --- |
| 入座和开局 | `ALobbyGameMode` 在登录前与登录时检查房间容量和阶段。普通登录与无缝返回通过 `GenericPlayerInitialization` 分配固定座位。 |
| 同步 | 成员的 `FLobbyPlayerInfo` 复制房主标记、座位和准备状态。`ALobbyGameState` 监听 `PlayerArray` 与成员变化，另行复制开局阶段和服务端截止时间。 |
| 本地显示 | `ALobbyPlayerController` 按座位控制模型可见性，显示独立的 `WBP_Lobby`。其中四个 `WBP_LobbySeat` 负责成员卡。按钮仅向所属控制器发送准备或开始请求，倒计时期间才启动数字刷新定时器。 |
| 切图 | 服务端通过 `?FromLobby` 标识整队开局。对局模式拒绝新连接，结算后整队回厅。`CopyProperties` 保留身份和座位，队员回厅后重新准备。直接打开玩法地图保留原有调试路径。 |

## 2. 所有权与网络复制拓扑（当前基线）

| 实体 / 组件 | 权威端 | 复制属性 / 同步机制 | 说明与待优化点 |
| :--- | :--- | :--- | :--- |
| **`ATPS_ShootCharacter`** | 服务端（角色移动由 CMC 预测） | `EquippedWeapon`（`OnRep_EquippedWeapon`）；RPC：`ServerSwitchWeapon`、`ServerReload`、`ClientHandleMatchEnded` | 关闭常驻 `Tick`；挂载 `UCombatComponent`、`UAimComponent`、`UHealthComponent`、`UHitFeedbackComponent`、`ULootInventoryComponent`、`UInteractionComponent`，负责输入路由与死亡/局终收口 |
| **`UAimComponent`** | 服务端状态权威，本地预测 | `bIsAiming`（`OnRep_IsAiming`）；RPC：`ServerSetAiming` | 从角色抽离的 ADS 瞄准组件；默认关闭 `Tick`，仅在开/关镜镜头与 FOV 过渡期间按需开启并在到位后立刻关闭；统一提供 `GetAimPoint()` 与灵敏度倍率 |
| **`UCombatComponent`** | 服务端 | `bIsSwitchingWeapon`（Replicated）；RPC：`ServerFire(FVector_NetQuantize)`、`MulticastPlayWeaponSwitch(Reliable)` | 管理 `WeaponSlots`（当前 2 槽：冲锋枪/手枪）、全自动射击定时器、三段定时切枪状态机（Hide -> Commit -> Finish） |
| **`AWeaponBase`** | 服务端 | `CurrentAmmo` / `ReserveAmmo` / `bIsReloading`（`OnRep_WeaponState`）；RPC：`MulticastPlayFireEffects(Unreliable)`、`MulticastPlayImpactDecal(Unreliable)` | **已识别优化点**：弹药目前无条件全端复制（应改 `COND_OwnerOnly`）；客户端开火等整圈 RTT 回播表现（应改本地表现先行）；`SetReplicateMovement(true)` 附着后冗余；每发 Spawn Replicated Projectile Actor |
| **`AProjectileBase`** | 服务端 | 物理球形碰撞 `OnHit` + `bHasHit` 单次命中守卫 | 命中后通过 `ApplyPointDamage` 扣血并回调 `AWeaponBase::HandleProjectileImpact` 广播弹孔贴花 |
| **`UHealthComponent`** | 服务端 | `MaxHealth` / `CurrentHealth`（`OnRep_HealthValues`）、`bIsDead`（`OnRep_IsDead`） | 挂载在玩家与 `AEnemyBase` 上；通过 `OnTakePointDamage` 缓存 + `OnTakeAnyDamage` 消费实现单次扣血，统一广播 `OnHealthChanged`、`OnDamageTaken(FDamageTakenEvent)` 与 `OnDeath` |
| **`UHitFeedbackComponent` + `UHitFeedbackConfig`** | 服务端触发，客户端表现 | `NetMulticast, Unreliable`（`FVector_NetQuantize` + `FVector_NetQuantizeNormal` + 1 字节 `HitFlags`） | 挂载在玩家与 `AEnemyBase` 上；订阅 `UHealthComponent::OnDamageTaken`，支持 `MinFeedbackInterval` 高频节流（致命一击豁免）、`ENCPoolMethod::AutoRelease` Niagara 池化与音效并发控制 |
| **`AEnemyBase` + `AEnemyAIController`** | 服务端 | 服务端运行 `BehaviorTree` 与 `UAIPerceptionComponent`（Sight） | 支持受击索敌（`NotifyDamagedBy`）、**多人仇恨防抖**（`TargetSwitchDistanceRatio = 0.8` + `TargetSwitchDistanceAdvantage = 150cm`）、死亡立即 `StopAIOnDeath()` |
| **`UEnemyCombatComponent` + `UEnemyCombatConfig`** | 服务端 | `bIsAttacking`（Replicated）；RPC：`MulticastPlayAttackMontage` / `MulticastStopAttackMontage`（`Unreliable`） | 服务端完整维护前摇-单次命中-后摇-冷却状态机（`CurrentAttackId` 防串台 + 距离/扇形/遮挡三道几何校验）；当前仅实现近战逻辑，下一步抽象扩展远程攻击 |
| **`ATPSHUD` + `UTPSMainHUD`** | 仅本地客户端 | 无复制，事件驱动 | 监听 `OnPossessedPawnChanged` -> `SetObservedCharacter` -> 订阅武器与血量委托，驱动 `UAmmoWidget`、`UCrosshairWidget`、`UStateBarWidget` |
| **`ATPS_ShootGameMode` + `ATPS_ShootGameState`** | 服务端权威（`GameMode` 写 / `GameState` 复制） | 单结构体原子复制 `FExtractionMatchSummary MatchSummary`（含 `MatchPhase`/`FailReason`/`SquadExtractedTotalValue`）、`ObjectiveCarrier`、`CountdownEndServerTime`、`ExtractionEndServerTime`、`ExtractionHoldDuration` | `EvaluateExtractionState()` 统一裁决撤离并监听背包价值变化；`ATPS_ShootPlayerController::PawnLeavingGame` 提前触发幂等掉包防 UE 5.8 提前毁 Pawn；先生成掉落容器再清空背包事务保护；`FinalizeMatch()` 统一终止战斗、交互、伤害与敌人 AI |
| **`ULootInventoryComponent` + `ULootItemDataAsset`** | 服务端写入 | `LootItems`（**`COND_OwnerOnly`**，含 `GridX/GridY/bRotated/InstanceId`）、`TotalLootValue`、`bCarryingAetherCore`；`GridCells` 不复制由客户端本地重建 | 2D 空间网格背包（默认 `6×4`）；实现 First-Fit 自动装填、长方形 90° 自动旋转、开箱部分拾取、一键 FFD 降序整理（失败回滚）与事务安全丢弃（含大金主动丢弃） |
| **`UInteractionComponent`** | 服务端权威执行，本地客户端探测 | 默认开启组件复制以承载 `ServerStartInteract` / `ServerCancelInteract` / `ClientNotifyInteractEnded` RPC | 从 `ATPS_ShootCharacter` 抽离的独立交互组件；本地 0.1s 球形扫描 `IInteractableInterface` 并驱动读条进度与 `OnInteractResult` 回执 |
| **`ALootContainerActor` + `AAetherCoreActor` + `AExtractionZone`** | 服务端权威 | 箱子复制 `bIsLooted`/`ContainerDisplayName`/`SearchDuration`（不复制未开物品列表防透视）；以太之心复制 `Carrier` + 开启 `SetReplicateMovement(true)` | 前两者统一实现 `IInteractableInterface` 供角色 `ServerStartInteract` 多态分发；`AExtractionZone` 仅服务端以 `ECC_Pawn` 追踪圈内存活玩家 |

---

## 3. 核心业务数据流

### 3.1 玩家射击与伤害流（当前版本）
```text
玩家按下 FireAction (EnhancedInput)
  -> UCombatComponent::StartFire() -> TryFire() [客户端本地校验弹药/换弹与连发间隔]
    -> ServerFire(FVector_NetQuantize AimPoint) [RPC 到服务端]
      -> AWeaponBase::Fire(AimPoint) [服务端校验冷却/弹药 -> 生成 AProjectileBase -> 扣弹 -> MulticastPlayFireEffects]
        -> AProjectileBase::OnHit() [单次命中 -> ApplyPointDamage + HandleProjectileImpact]
          -> 目标 UHealthComponent::HandleTakeAnyDamage() [扣血 -> OnRep_HealthValues -> 触发 OnDeath]
          -> 若目标为 AEnemyBase -> NotifyDamagedBy 触发仇恨 / 死亡时 StopAIOnDeath + OnDeathPresentation(溶解)
```

### 3.2 敌人 AI 战斗执行流（当前版本）
```text
AEnemyAIController (Sight 感知 / NotifyDamagedBy 受击索敌 + 仇恨防抖)
  -> 写入 Blackboard TargetActor -> BT_Enemy 追击
    -> UBTTask_EnemyAttack (独立实例内存 FBTEnemyAttackMemory)
      -> UEnemyCombatComponent::TryStartAttack() [按距离+权重从 UEnemyCombatConfig 选招]
        -> WindupTimer -> HandleAttackHitWindow(AttackId) [距离 + 扇形 + 遮挡校验 -> ApplyPointDamage]
        -> FinishTimer -> HandleAttackComplete(AttackId) [随机冷却偏差 -> 广播 OnAttackFinished]
```

---

## 4. C++ 源码目录索引（`Source/TPS_Shoot/Public/` & `Private/` 镜像分层）

> 所有 `.h` 统一位于 `Source/TPS_Shoot/Public/`，所有 `.cpp` 位于镜像结构的 `Source/TPS_Shoot/Private/`，由 UBT 自动托管包含路径。

- **根级**：`TPS_Shoot.h/.cpp`、`TPS_ShootCharacter.h/.cpp`、`TPS_ShootGameMode.h/.cpp`、`TPS_ShootPlayerController.h/.cpp`、`EnemyBase.h/.cpp`
- **`AI/`**：`EnemyAIController.h/.cpp`、`BTTask_EnemyAttack.h/.cpp`
- **`Combat/`**：`AimComponent.h/.cpp`、`CombatComponent.h/.cpp`、`EnemyCombatComponent.h/.cpp`、`EnemyCombatConfig.h/.cpp`
- **`Effect/`**：`HitFeedbackConfig.h/.cpp`、`HitFeedbackComponent.h/.cpp`
- **`Extraction/`**：`ExtractionTypes.h`、`LootItemDataAsset.h`、`InteractableInterface.h`、`InteractionComponent.h/.cpp`、`LootInventoryComponent.h/.cpp`、`TPS_ShootGameState.h/.cpp`、`LootContainerActor.h/.cpp`、`AetherCoreActor.h/.cpp`、`ExtractionZone.h/.cpp`
- **`Health/`**：`HealthComponent.h/.cpp`
- **`Projectile/`**：`ProjectileBase.h/.cpp`
- **`TPSTarget/`**：`TPSTarget.h/.cpp`（靶标 Actor）
- **`TPSWeapon/`**：`WeaponBase.h/.cpp`
- **`UI/`**：`TPSHUD.h/.cpp`、`TPSMainHUD.h/.cpp`、`AmmoWidget.h/.cpp`、`CrosshairWidget.h/.cpp`、`StateBarWidget.h/.cpp`、`ExtractionStatusWidget.h/.cpp`、`InteractionPromptWidget.h/.cpp`
  - **搜撤表现**：`WBP_MainHUD` 装配独立的 `WBP_ExtractionStatus` 和 `WBP_InteractionPrompt`，`UTPSMainHUD` 在切换 Pawn 时把角色传给搜撤子组件。
  - **战利品背包**：主 HUD 同时注入本地角色给 `UBackpackWidget`。组件委托驱动数据刷新，`WBP_Backpack` 负责网格和详情的布局，`WBP_BackpackItem` 负责图标、品质和选中样式。点击整理或丢弃时复用 `ULootInventoryComponent` 请求，沿用现有复制和服务器裁决。
  - **`UExtractionStatusWidget`** 读取对局阶段、计时与结算数据。`UInteractionPromptWidget` 读取交互进度和输入映射并维护当前角色的交互结果委托。两个 C++ 类各自管理显示数据的刷新生命周期，子蓝图负责样式、格式化和可见状态。

---

## 5. 核心蓝图与内容资产索引（`Content/ThirdPerson/`）

- **关卡**：`Lvl_ThirdPerson.umap`（原测试关卡）、`Maps/Lvl_SciFiExtraction.umap`（基于 `ModularScifiHallways` 拼装的三区环线科幻搜打撤大地图，含 6 枢纽/双通道环线/东翼以太之心宝库/北翼撤离大厅/全图 NavMesh）
- **玩家与模式**：`BP_ThirdPersonGameMode`、`BP_ThirdPersonPlayerController`、`BP_TrooperPlayer_Polished`、`ABP_TPS_CoherentAimCalibration`
- **敌人与 AI**：`BP_EnemyBase`、`BP_Whisper`、`ABP_EnemyBase`、`ABP_Whisper`、`AIC_EnemyController`、`BB_Enemy`、`BT_Enemy`、`BTS_UpdateTargetDistance`、`BTT_SetMoveSpeed`、`BTT_WhisperAttack`、`Data/DA_WhisperCombatConfig`
- **UI**：`BP_TpsHUD`、`WBP_MainHUD`、`WBP_AimStar`、`WBP_Ammo`、`WBP_StateWidget`
- **受击反馈资产**：`Content/ThirdPerson/Data/DA_PlayerHitFeedConfig`、`Content/FX/Impact/NS_MechHitImpact`、`NS_MechHitOverload`（及 4 个程序化机甲材质 `M_MechHit_Sparks` / `M_MechHit_ElectricArc` / `M_MechHit_CoreFlash` / `M_MechHit_ScorchSmoke`）
- **搜打撤光柱信标特效（`Content/FX/Extraction/`）**：母材质 `M_SciFiBeaconBeam`（顶底盖自动剔除 + 菲涅尔边缘/实心切换 + 上升扫描纹）与 `M_SciFiGroundRing`（战术双环 + 旋转雷达刻度 + 扩散波纹），衍生 6 个材质实例并装配到 `BP_ExtractionZone`（翡翠青全息撤离光柱）与 `BP_AetherCore`（炽金青核心大金信标）
- **其他资源目录**：`BloodPack/`（Niagara 受击血液特效包）、`Weapons/`、`Weapons_Free/`、`M1911/`、`TPS_Trooper/`、`SciFITrooper_Man_03/`、`Whisper/`、`FX/`、`Audio/`、`Target/`
