# TPS_Shoot 全项目思维导图：类职责、关系流转与完整游戏流程

> **适用范围**：当前已落地的全部系统（角色 3C、双槽武器与射击、生命与机甲受击反馈、敌人 AI 近战框架、轻量级「搜-打-撤」全闭环、HUD 委托体系）。
> **阅读建议**：从图 1 建立“每个类管什么”的全局地图 -> 图 2 看“谁调用谁、数据怎么在客户端和服务端流转” -> 图 3/4 看“一局游戏从开局到结算完整怎么跑”。

---

## 1. 全项目类职责思维导图（按 6 大子系统分层）

```mermaid
flowchart LR
    ROOT["TPS_Shoot 多人联机搜打撤 TPS"]

    ROOT --> G1["① 角色与输入层"]
    ROOT --> G2["② 战斗与武器层"]
    ROOT --> G3["③ 生命与受击反馈层"]
    ROOT --> G4["④ 敌人与 AI 战斗层"]
    ROOT --> G5["⑤ 搜-打-撤核心闭环层"]
    ROOT --> G6["⑥ HUD 表现层 (纯客户端)"]

    G1 --> C_Char["ATPS_ShootCharacter\n双端核心载体: EnhancedInput 绑定 / ADS 镜头插值\n本地 0.1s 交互探测 / 按 E 权威读条 RPC / 死亡上报"]
    G1 --> C_PC["ATPS_ShootPlayerController\n输入映射 IMC 加载 / 本地玩家控制桥接"]

    G2 --> C_Combat["UCombatComponent (Server权威)\n武器槽管理 / 全自动开火节流 / 三段定时切枪状态机"]
    G2 --> C_Weapon["AWeaponBase (Server权威)\n开火生成子弹 / 弹药与换弹状态 / 枪口特效与弹孔 Multicast"]
    G2 --> C_Proj["AAProjectileBase (Server权威)\n物理飞行碰撞 / bHasHit 单次命中守卫 / ApplyPointDamage"]

    G3 --> C_Health["UHealthComponent (Server权威)\nOnTakePointDamage缓存 + OnTakeAnyDamage单次扣血\n广播 OnHealthChanged / OnDamageTaken / OnDeath"]
    G3 --> C_HitFB["UHitFeedbackComponent\n订阅 OnDamageTaken / 高频节流(致死豁免)\n1字节 HitFlags Unreliable Multicast 播机甲粒子与音效"]
    G3 --> C_HitCfg["UHitFeedbackConfig (DataAsset)\n配置受击/爆头/致死 Niagara 与音效衰减并发"]

    G4 --> C_Enemy["AEnemyBase\n敌人实体: 挂载 Health / HitFeedback / EnemyCombat\n受击上报仇恨 / 死亡停 AI 与溶解表现"]
    G4 --> C_AIC["AAEnemyAIController (仅Server)\nSight 视觉感知 / 受击索敌 / 多人仇恨防抖\n写入 Blackboard TargetActor 驱动行为树"]
    G4 --> C_ECombat["UEnemyCombatComponent + Config\n服务端前摇-命中窗口-后摇-冷却状态机\nAttackId 防串台 + 距离/扇形/遮挡三道校验"]
    G4 --> C_BTTask["UBTTask_EnemyAttack\n行为树节点: 触发招式并等待 OnAttackFinished"]

    G5 --> C_Types["ExtractionTypes.h + ULootItemDataAsset\n对局阶段/失败枚举 + 战利品静态配置(价值/品质/是否大金)"]
    G5 --> C_Int["IInteractableInterface\n统一多态交互契约: CanInteract / Prompt / Duration / ServerExecute"]
    G5 --> C_Inv["ULootInventoryComponent\n玩家轻量背包: LootItems(COND_OwnerOnly)\nTotalLootValue 全员可见 / 死亡导出常规战利品"]
    G5 --> C_Crate["ALootContainerActor (实现接口)\n地图物资箱 + 阵亡舔包复用\n内容仅服务端持有防透视 / 蓝图钩子 OnLootedStateChanged"]
    G5 --> C_Core["AAetherCoreActor (实现接口)\n顶级大金以太之心: 原子防同帧抢拾\nSetReplicateMovement 向下射线贴地掉落"]
    G5 --> C_Zone["AExtractionZone (仅Server判定)\nECC_Pawn 过滤圈内存活玩家 / 进出通知 GameMode"]
    G5 --> C_GM["ATPS_ShootGameMode (仅Server权威总裁判)\nEvaluateExtractionState 唯一裁决收口\n管倒计时/撤离读条/Logout与阵亡掉包/ServerTravel重开"]
    G5 --> C_GS["ATPS_ShootGameState (Server写/All读)\n同步阶段/持有人/截止时间戳/带出总价值\n客户端本地 GetServerWorldTimeSeconds 算剩余秒数"]

    G6 --> C_HUD["AATPSHUD + UUTPSMainHUD\n监听 Pawn 变更绑定武器与血量委托\n驱动弹药/准星/血条 + 即将接入搜打撤 HUD"]
```

---

## 2. 类之间关系与单向数据流转图（含联机边界）

```mermaid
flowchart TD
    subgraph ClientSide["本地客户端 (Owning Client)"]
        Input["玩家输入\nFire / Reload / Switch / Aim / E(Interact)"]
        CharC["ATPS_ShootCharacter\n本地表现: 镜头ADS / 准星 / 0.1s探测最近交互物"]
        HUDC["UUTPSMainHUD / 搜打撤 UI\n纯监听委托与 Pure Getter，零 Tick 改逻辑"]
    end

    subgraph ServerCombat["服务端战斗链 (Authority)"]
        CombatS["UCombatComponent\nServerFire / SwitchWeapon / Reload"]
        WeaponS["AWeaponBase\n扣弹 / 生成子弹 / Multicast特效"]
        ProjS["AAProjectileBase\nOnHit -> ApplyPointDamage"]
        HealthS["UHealthComponent\n单次扣血 -> OnDamageTaken / OnDeath"]
        HitFBS["UHitFeedbackComponent\n节流 -> Unreliable Multicast 机甲火花"]
        AIS["AAEnemyAIController + UEnemyCombatComponent\n感知/仇恨 -> 行为树 -> 近战三道校验 -> ApplyPointDamage"]
    end

    subgraph ServerExtraction["服务端搜打撤闭环 (Authority)"]
        InvS["ULootInventoryComponent\nAddLootItems / ExtractAllItemsForDrop"]
        CrateS["ALootContainerActor\n开箱/舔包 -> 转入背包 -> bIsLooted=true"]
        CoreS["AAetherCoreActor\nTryPickUp防抢拾 -> 写入大金 -> DropAtLocation贴地"]
        ZoneS["AExtractionZone\nBegin/EndOverlap(ECC_Pawn) 维护圈内集合"]
        GMS["ATPS_ShootGameMode (唯一总裁判)\nHandleAetherCorePickedUp / HandleZoneChanged\nHandlePlayerDied / Logout\n==> 统一收口 EvaluateExtractionState()"]
    end

    subgraph ReplicatedState["联机同步层 (Server -> Clients)"]
        GSS["ATPS_ShootGameState\nMatchPhase / FailReason / ObjectiveCarrier\nCountdownEndServerTime / ExtractionEndServerTime\nSquadExtractedTotalValue"]
    end

    Input --> CharC
    CharC -- "RPC: ServerFire / ServerReload / ServerSwitchWeapon" --> CombatS
    CombatS --> WeaponS --> ProjS --> HealthS
    HealthS -- "OnDamageTaken" --> HitFBS
    HealthS -- "受击上报 NotifyDamagedBy" --> AIS
    AIS -- "近战命中 ApplyPointDamage" --> HealthS

    CharC -- "RPC: ServerStartInteract / ServerCancelInteract" --> CrateS
    CharC -- "RPC: ServerStartInteract (多态接口)" --> CoreS
    CrateS --> InvS
    CoreS --> InvS
    CoreS -- "HandleAetherCorePickedUp" --> GMS
    ZoneS -- "HandleExtractionZoneOccupancyChanged" --> GMS
    HealthS -- "OnDeath -> Character::HandleDeath -> HandlePlayerDied" --> GMS
    GMS -- "阵亡/断线掉包: DropAtLocation / Spawn DeathCrate" --> CoreS
    GMS -- "ExtractAllItemsForDrop" --> InvS
    GMS -- "仅由 GameMode 写入状态与时间戳" --> GSS

    GSS -- "OnRep_MatchPhase / OnRep_ObjectiveCarrier" --> HUDC
    InvS -- "COND_OwnerOnly OnInventoryUpdated" --> HUDC
    HealthS -- "OnHealthChanged" --> HUDC
    WeaponS -- "OnWeaponStateChanged" --> HUDC
    HitFBS -. "Multicast 粒子与音效" .-> CharC
```

---

## 3. 完整单局游戏流程（状态流转全景）

```mermaid
stateDiagram-v2
    [*] --> MatchStart: 玩家进入 Lvl_SciFiExtraction_Expanded\nGameMode 初始化注册撤离点与以太之心\nCharacter 生成主/副武器 + 启动 0.1s 交互探测

    MatchStart --> Exploring: 阶段 = Exploring (自由搜打撤)

    state Exploring {
        [*] --> RoamAndLoot
        RoamAndLoot --> Combat: 遭遇敌人(视线感知/受击仇恨)\n射击/换弹/切枪/受击火花
        Combat --> RoamAndLoot: 击杀敌人(溶解)或脱离交火
        RoamAndLoot --> SearchCrate: 靠近物资箱/舔包按住 E 读条
        SearchCrate --> RoamAndLoot: 搜刮完成 -> 战利品入包，身价上涨
    }

    Exploring --> Extracting: 路线A·见好就收\n存活玩家进入 BP_ExtractionZone\n(且全队身价 >= MinRequiredValue)
    Extracting --> Exploring: 离开撤离区 (未触发以太之心)\n读条中断并清空窗口

    Exploring --> CountdownActive: 路线B·贪心冲大金\n任意玩家拾取「以太之心」\n触发全局 90s 倒计时警报
    CountdownActive --> Extracting: 以太之心持有人活着进入撤离区\n开启 5s 撤离读条
    Extracting --> CountdownActive: 持有人离开撤离区或阵亡/断线\n读条中断 + 大金原地贴地掉落\n(倒计时继续，队友可重拾接力)

    Exploring --> Failed: 全队阵亡 (AllPlayersDead)
    CountdownActive --> Failed: 全局倒计时归零 (CountdownExpired)\nOR 全队阵亡 (AllPlayersDead)
    Extracting --> Failed: 全局倒计时归零 (CountdownExpired)\nOR 全队阵亡 (AllPlayersDead)

    Extracting --> Extracted: 撤离读条归零!\n汇总存活全队战利品总价值\n同包同步 SquadExtractedTotalValue + Extracted

    Extracted --> MatchStart: 结算弹窗点击重开\nGameMode::RestartExtractionMatch (ServerTravel)
    Failed --> MatchStart: 收益清零 -> 结算弹窗点击重开\nGameMode::RestartExtractionMatch (ServerTravel)
```

---

## 4. 关键联机场景时序流转（含推荐 Rider `F10` 断点）

```mermaid
sequenceDiagram
    autonumber
    actor P1 as 玩家1 (客户端)
    actor P2 as 玩家2 (队友)
    participant Char as ATPS_ShootCharacter (Server)
    participant Entity as Crate / AetherCore / Zone (Server)
    participant GM as ATPS_ShootGameMode (唯一裁判)
    participant GS as ATPS_ShootGameState (同步广播)

    Note over P1,GS: 场景1: 按住 E 搜刮物资箱 (1.5s)
    P1->>Char: ServerStartInteract(BP_LootContainer)
    Char->>Char: 校验 CanInteract -> 启动 1.5s Timer
    Char->>Entity: 到时二次校验 -> ServerExecuteInteract()
    Entity->>Char: Inventory->AddLootItems() (COND_OwnerOnly 同步给P1)
    Entity-->>P1: bIsLooted=true (蓝图关高亮/换开盖外观)

    Note over P1,GS: 场景2: 夺取顶级大金「以太之心」
    P1->>Char: ServerStartInteract(BP_AetherCore)
    Char->>Entity: TryPickUp(P1) [原子锁防双人抢拾]
    Entity->>Char: 写入 DA_Loot_AetherCore (+1,000,000) & 隐藏实体/光柱
    Entity->>GM: HandleAetherCorePickedUp(Core, P1)
    GM->>GS: SetObjectiveCarrier(P1) + SetCountdownEndServerTime(Now+90)
    GM->>GS: SetMatchPhase(CountdownActive)
    GS-->>P1: OnRep 触发全局 90s 倒计时 UI
    GS-->>P2: OnRep 同步全队警报倒计时 UI

    Note over P1,GS: 场景3: 玩家1 阵亡掉包，玩家2 接力救援
    Char->>GM: HandleDeath() -> HandlePlayerDied(P1)
    GM->>Entity: Core->DropAtLocation(P1位置) [射线贴地 + 光柱重亮]
    GM->>Entity: Spawn BP_DeathCreat [装入 P1 常规战利品]
    GM->>GS: SetObjectiveCarrier(nullptr)
    GM->>GM: AreAllPlayersDead() == false -> EvaluateExtractionState()
    P2->>Entity: 舔 P1 掉落包 + 重拾地面以太之心
    Entity->>GM: HandleAetherCorePickedUp(Core, P2)

    Note over P2,GS: 场景4: 玩家2 带大金进入撤离光柱完成撤离
    P2->>Entity: 踏入 BP_ExtractionZone (ECC_Pawn Overlap)
    Entity->>GM: HandleExtractionZoneOccupancyChanged(Zone)
    GM->>GM: EvaluateExtractionState() -> 持有人在圈内!
    GM->>GS: SetExtractionWindow(Now+5, 5) + SetMatchPhase(Extracting)
    GS-->>P1: 全员显示 5s 撤离进度条
    GS-->>P2: 全员显示 5s 撤离进度条
    GM->>GM: 5s Timer 到期 -> CompleteExtraction()
    GM->>GS: 先写 SquadExtractedTotalValue 再切 Extracted (同包到达)
    GS-->>P1: 弹撤离成功结算 + 总带出价值 + 重开按钮
    GS-->>P2: 弹撤离成功结算 + 总带出价值 + 重开按钮
```
