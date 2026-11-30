# 搜-打-撤调度系统全景指南（类职责、边界与调用链路）

> **为什么写这份文档？**
> 玩法代码变多后，最累的不是“看不懂某一行”，而是“不知道改一个需求会牵连谁”。
> 本指南用**一张单向数据流图 + 一张类边界表 + 5 条单步调用链 + 一份改需求速查表**，让你 1 分钟恢复整个搜-打-撤系统的全局地图，永远不需要硬背 500 行 `.cpp`。

---

## 1. 一张图看懂整个调度系统（严格单向数据流）

本系统遵循**单向数据流（Unidirectional Data Flow）**原则：**世界里的东西只上报事实 -> `GameMode` 唯一裁决 -> `GameState` 唯一广播 -> HUD/蓝图纯表现**，绝不反向回写。

```mermaid
flowchart TD
    subgraph ClientInput["① 本地输入层（仅本地客户端）"]
        CharLocal["ATPS_ShootCharacter\n每0.1s球形探测 + 按住E读条"]
    end

    subgraph WorldEntities["② 世界交互与区域层（服务端权威）"]
        Crate["ALootContainerActor\n地图物资箱 / 阵亡舔包\n(实现 IInteractableInterface)"]
        Core["AAetherCoreActor\n全图大金·以太之心\n(实现 IInteractableInterface)"]
        Zone["AExtractionZone\n撤离区触发盒\n(仅服务端追踪圈内玩家)"]
        Inv["ULootInventoryComponent\n玩家轻量背包\n(LootItems: COND_OwnerOnly)"]
    end

    subgraph Referee["③ 权威总裁判（仅服务端）"]
        GM["ATPS_ShootGameMode\n唯一裁决收口: EvaluateExtractionState()\n管理倒计时 / 撤离读条 / 阵亡与断线掉包 / 重开"]
    end

    subgraph Broadcast["④ 联机状态广播站（Server -> All Clients）"]
        GS["ATPS_ShootGameState\n同步阶段 / 持有人 / 截止时间戳 / 带出总价值\n客户端本地算剩余秒数与0~1进度"]
    end

    subgraph Presentation["⑤ 纯表现层（客户端蓝图 / UMG）"]
        HUD["WBP_MainHUD / 子控件\n订阅委托零Tick刷新"]
        VFX["BP_LootCrate / BP_AetherCore / BP_ExtractionZone\n外观开关 / 光柱特效 / 音效"]
    end

    CharLocal -- "ServerStartInteract RPC" --> Crate
    CharLocal -- "ServerStartInteract RPC" --> Core
    Crate -- "AddLootItems" --> Inv
    Core -- "AddLootItem" --> Inv
    Core -- "HandleAetherCorePickedUp" --> GM
    Zone -- "HandleExtractionZoneOccupancyChanged" --> GM
    CharLocal -- "HandleDeath -> HandlePlayerDied / Logout" --> GM
    GM -- "DropAtLocation / Spawn DeathCrate" --> Core
    GM -- "ExtractAllItemsForDrop" --> Inv
    GM -- "SetMatchPhase / SetCountdownEndServerTime /\nSetExtractionWindow / SetSquadExtractedTotalValue" --> GS
    GS -- "OnMatchPhaseChanged / OnObjectiveCarrierChanged" --> HUD
    Inv -- "OnInventoryUpdated" --> HUD
    Crate -. "OnLootedStateChanged" .-> VFX
    Core -. "OnCarrierStateChanged" .-> VFX
```

---

## 2. 各个类的「唯一职责」与「绝不越界的红线」

记住原则：**只看每个类“管什么”和“不管什么”**，就能立刻判断新功能该放哪，不怕牵一发动全身。

| 类 / 文件 | 所在端 | 它唯一负责的事（DO） | 它的硬边界（DON'T） |
| :--- | :--- | :--- | :--- |
| **`ExtractionTypes.h`** | 双端 | 定义枚举（`EExtractionMatchPhase`、`EExtractionFailReason`、`ELootRarity`）与条目结构 `FLootItemEntry` | 不写任何业务逻辑 |
| **`ULootItemDataAsset`** | 双端资产 | 定义单个战利品的静态配置（名称、品质、估值、是否以太之心、图标） | 不存运行时数量或持有人状态 |
| **`IInteractableInterface`** | 双端契约 | 统一“可交互物”的 4 个标准口：`CanInteract` / `GetInteractPrompt` / `GetInteractDuration` / `ServerExecuteInteract` | 不关心具体是箱子、大金还是未来医疗包 |
| **`ULootInventoryComponent`** | 双端（`LootItems` 仅 Owner） | 管单个玩家的战利品清单、自动合并同类物品、汇总 `TotalLootValue` 与 `bCarryingAetherCore`、死亡时导出全部常规物品并清空 | **不知道** `GameMode`、撤离点、地图或 UI 的存在 |
| **`ALootContainerActor`** | 双端（内容仅 Server） | 管理单个箱子或阵亡舔包的开启状态（`bIsLooted`），服务端防抢箱并把物品转进玩家背包，通过 `OnLootedStateChanged` 通知蓝图换表现 | **不复制**箱内未开物品列表（防透视）；**不通知** `GameMode`；不直接画 UI |
| **`AAetherCoreActor`** | 双端（开启位移复制） | 管理全图唯一大金的实体、防双人同帧抢拾、把大金写入背包、阵亡/断线时向下射线贴地掉落，拾取时上报 `GameMode` | **不管**全局倒计时秒数、不管撤离条件、不管胜负结算 |
| **`AExtractionZone`** | 仅服务端判定 | 用 `ECC_Pawn` 过滤并维护圈内存活玩家集合（`TWeakObjectPtr` 防野指针），人数变化时通知 `GameMode` | **不决定**能不能撤离、不管读条时长、不知道以太之心在哪 |
| **`ATPS_ShootGameMode`** | **仅服务端** | 唯一总裁判：收口所有事件进 `EvaluateExtractionState()`，管倒计时/撤离定时器、阵亡与断线掉包、团灭/超时判负、全队结算与 `ServerTravel` 重开 | 不做任何本地表现/UI；不直接读客户端输入 |
| **`ATPS_ShootGameState`** | Server 写 / All 读 | 向全员同步对局阶段、失败原因、大金持有人、倒计时/撤离截止时间戳与带出总价值；客户端本地用 `GetServerWorldTimeSeconds()` 算剩余秒数 | **不做**任何业务规则裁决（永远只听 `GameMode` 写入） |
| **`ATPS_ShootCharacter`** | 双端 | 挂载 `ULootInventoryComponent`；本地 0.1s 探测最近可交互物；处理按住 `E` 读条与 `ServerStartInteract`/`ServerCancelInteract` RPC；服务端死亡时上报 `GameMode` | 不写具体开箱/抢大金逻辑（全交给 `IInteractableInterface` 多态分发） |

---

## 3. 5 条核心运行时调用链（Rider `F10` 断点追踪路线）

想彻底把代码变成自己脑子里的“活地图”，**不要从头读文件**，直接按下面 5 条场景打断点跟一遍即可：

### 链路 1：玩家按住 `E` 搜物资箱（1.5s）
1. 本地客户端 `ATPS_ShootCharacter::RefreshFocusedInteractable()`（每 0.1s）扫描身边 260cm，选中最近的 `ALootContainerActor` -> HUD 读取 `GetFocusedInteractPrompt()` 显示“搜索 物资箱”。
2. 按下 `E` -> `StartInteract()` 启动本地读条进度 + 发 `ServerStartInteract(Target)`。
3. 服务端校验 `CanInteract(this)` -> 启动 1.5s `ServerInteractTimerHandle`（若途中松开 `E`/走远/死亡则走 `ServerCancelInteract` 取消）。
4. 1.5s 到期 -> `HandleServerInteractComplete()` 二次校验 `CanInteract` -> 多态调用 `ALootContainerActor::ServerExecuteInteract(this)`。
5. 箱子把 `LootContents` 写入 `ULootInventoryComponent::AddLootItems()` -> `RecalculateSummary()` 重算 `TotalLootValue` 并触发 `OnInventoryUpdated`（HUD 钱数刷新） -> 箱子置 `bIsLooted = true` 触发蓝图 `OnLootedStateChanged(true)`。

### 链路 2：玩家夺取东区顶级大金「以太之心」
1. 按 `E` 走同一套 `ServerStartInteract` -> 多态落到 `AAetherCoreActor::ServerExecuteInteract` -> `TryPickUp(Picker)`。
2. `TryPickUp` 原子校验 `!IsValid(Carrier)`（防双人同帧抢拾）-> `Carrier = Picker` -> 把 `DA_Loot_AetherCore` 写入玩家背包 -> 隐藏地面模型并关闭碰撞。
3. 调用 `ATPS_ShootGameMode::HandleAetherCorePickedUp(this, Picker)`：
   - 写 `GameState->SetObjectiveCarrier(Picker)`；
   - `StartOrResumeCountdown()` 写截止时间戳 `CountdownEndServerTime` 并启动 `CountdownTimerHandle`；
   - 切阶段 `Exploring -> CountdownActive` -> 调 `EvaluateExtractionState()`。

### 链路 3：进出撤离点 & 撤离成功结算
1. 玩家踏入 `AExtractionZone` -> 服务端 `HandleZoneBeginOverlap` 加入 `OverlappingPlayers` -> 通知 `GameMode::HandleExtractionZoneOccupancyChanged(this)` -> 调 **`EvaluateExtractionState()`**。
2. `EvaluateExtractionState()` 一处统一裁决：
   - 若已拿以太之心（或勾选必须携带）：必须**持有人本人活着在圈内**；
   - 否则：任意存活玩家在圈内且全队身价 `>= MinRequiredExtractionValue`（默认 0，随时见好就收）。
3. 满足条件 -> 写 `GameState->SetExtractionWindow(EndTime, HoldDuration)` -> 切 `Extracting` -> 启 `ExtractionTimerHandle`。
4. 读条期间离开圈 -> `HandleZoneEndOverlap` -> `EvaluateExtractionState()` 清定时器、清窗口、退回 `CountdownActive` 或 `Exploring`。
5. 读条归零 -> `CompleteExtraction()` -> 汇总存活全队 `TotalLootValue` -> **先** `SetSquadExtractedTotalValue` **再** `SetMatchPhase(Extracted)`（同包同步到所有客户端弹结算）。

### 链路 4：玩家阵亡或突然断线（防死局核心）
- **阵亡入口**：`UHealthComponent::OnDeath` -> `ATPS_ShootCharacter::HandleDeath()`（取消交互 + 服务端调 `GameMode::HandlePlayerDied(this)`）。
- **断线入口**：`ATPS_ShootGameMode::Logout(Exiting)`（**必须在 `Super::Logout` 前**取 `Exiting->GetPawn()`）。
- **共用处理 `HandleCharacterLootDrop(Char)`**：
  1. 若是当前以太之心持有人 -> `ActiveAetherCore->DropAtLocation(...)`（扣除原持有人背包大金 + 向下射线贴地显示 + `SetReplicateMovement` 同步新坐标）+ `GameState->SetObjectiveCarrier(nullptr)`；
  2. 调 `Inventory->ExtractAllItemsForDrop(/*bExcludeAetherCore=*/true)` -> 若有常规战利品则在地面生成 `DeathCrateClass`（`ALootContainerActor` 复用为可舔掉落包）。
- **收尾裁决**：`AreAllPlayersDead()` 全灭则 `FailMatch(AllPlayersDead)`（收益清零）；否则 `EvaluateExtractionState()`（若死的是撤离圈关键人则立刻中断撤离读条）。

### 链路 5：结算后一键重开
- 房主 UI 按钮调用 `ATPS_ShootGameMode::RestartExtractionMatch()` -> 清理全部 `FTimerHandle` -> `UGameplayStatics::GetCurrentLevelName(this, true)` 去掉 PIE 前缀 -> `World->ServerTravel(LevelName + "?listen")` 全员重新载入新一局。

---

## 4. 改需求速查表（以后改玩法，只打开对应那 1 个文件）

| 你以后想改的需求 | 只需要打开哪 1 个文件 / 蓝图 | 其他文件需要动吗？ |
| :--- | :--- | :--- |
| 调倒计时秒数 / 撤离读条秒数 / 改成必须拿大金才能撤 / 设撤离最低门槛价值 | `BP_ThirdPersonGameMode`（Details 面板） | **0 行 C++** |
| 改成“必须全队存活成员全部进圈才能撤离” | [TPS_ShootGameMode.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_8/Source/TPS_Shoot/TPS_ShootGameMode.cpp) 的 `EvaluateExtractionState()`（仅 10 行） | 不用动其他类 |
| 加新战利品（如显卡、加密硬盘、金条） | 新建 `ULootItemDataAsset`（`DA_Loot_*`） | **0 行 C++** |
| 加一种新的可交互物（如弹药补给箱、医疗终端、开关门） | 新建 Actor 实现 [InteractableInterface.h](file:///c:/UEProjects/TPS_Shoot_Original_5_8/Source/TPS_Shoot/Extraction/InteractableInterface.h) | 不用改 `Character` / `GameMode` |
| 改箱子开盖动画、以太之心光柱、撤离点烟雾 | 子蓝图 `OnLootedStateChanged` / `OnCarrierStateChanged` / `BP_ExtractionZone` | **0 行 C++** |
| 调整交互提示条、倒计时样式、结算界面排版 | UMG 蓝图（监听 `GameState` 与 `LootInventoryComponent` 委托） | **0 行 C++** |
| v2 扩展：拿到以太之心后刷增援敌人 / 敌人狂暴 | 在 [TPS_ShootGameMode.cpp](file:///c:/UEProjects/TPS_Shoot_Original_5_8/Source/TPS_Shoot/TPS_ShootGameMode.cpp) 的 `HandleAetherCorePickedUp()` 挂一个新组件或委托 | 不影响箱子/背包/撤离区 |
