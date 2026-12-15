# TPS_Shoot 联机功能实施计划

2026-12-15 · UE 5.8 · 分支 `upgrade/ue5.8` · 已接入四人准备室

**首版交付目标**　两台 Windows 电脑运行同一份 Development 包。房主创建对局，队友输入局域网地址加入。两人能搜箱、持宝、撤离、结算和再来一局。连错地址或房主退出后，客户端能回到可操作的菜单再次加入。

大厅采用 1 至 4 人合作 Listen Server，双机验证是第一轮验收。先完成 [M3.4 联机入口](02_Roadmap.md)，在优化前采集 M3.3 基线，再按测量结果推进 M3.1、M3.2，最后回填 M3.3。里程碑编号沿用原路线图。[原优化草案](Specs/02_Multiplayer_And_Network_Optimization.md) 中的 0 ms 和 90%+ 属于早期预期，验收采用实测结果。

## 四人大厅测试入口（2026-12-15）

1. 编辑器打开 `/Game/ThirdPerson/Maps/Lvl_Lobby`，选择 Play As Listen Server，人数 1 至 4。单进程 PIE 使用项目配置 `net.AllowPIESeamlessTravel=1`，改配置后重启编辑器。
2. 房主固定在左侧，队员准备后可取消。全员准备后房主开始，3 秒内有人退出就回到等待。尝试第五人加入及开局后加入，已有成员应保持连接。
3. 抵达扩展地图后检查每个窗口的角色、输入和 HUD。结算 8 秒后回到原座位，队员重新准备。直接运行扩展地图可继续调试原玩法。
4. 菜单接入前，离开房间会回到本地扩展地图。跨机连接、Steam 邀请和异常断线提示单独验收。

## 1. 当前起点

用户已完成上一轮双人 PIE 测试。12 月 14 日的 `Saved/Logs/TPS_Shoot.log` 中，扩展地图出现 4 次 `Welcomed by server` 和 `Join succeeded`，使用 IpNetDriver。日志能证明连接成功。下面的玩法用例留到打包版回归时逐项记录。

| 已有实现 | 对下一步的影响 |
| --- | --- |
| [默认地图](../Config/DefaultEngine.ini#L2) 直接进入扩展关卡，全局使用 BP_ThirdPersonGameMode | 新建轻量菜单关卡，覆盖菜单的 GameMode，保留编辑器直接进玩法地图的调试入口。 |
| [工程配置](../TPS_Shoot.uproject#L34) 启用 PlayFabParty，当前 PIE 日志显示 NULL 在线子系统 | 项目源码中未见 Host / Join 流程。首版先做 IP 直连，房间发现和跨网络连接单独验收。 |
| [交互组件](../Source/TPS_Shoot/Private/Extraction/InteractionComponent.cpp#L308) 受理服务端请求，[背包](../Source/TPS_Shoot/Private/Extraction/LootInventoryComponent.cpp#L36) 仅向持有者复制明细 | 保留已有入包、整理、丢弃及 OnRep 刷新路径。以两人争抢最后一件物资验证一致性。 |
| [GameState](../Source/TPS_Shoot/Private/Extraction/TPS_ShootGameState.cpp#L11) 复制阶段、持有人和截止时间，[GameMode](../Source/TPS_Shoot/Private/TPS_ShootGameMode.cpp#L230) 判定撤离 | 房间连接状态独立于玩法阶段。局内 HUD 沿用服务端时间和现有委托。 |
| [离场处理](../Source/TPS_Shoot/Private/TPS_ShootPlayerController.cpp#L44) 提前掉包，[重开入口](../Source/TPS_Shoot/Private/TPS_ShootGameMode.cpp#L197) 已调用 ServerTravel | 补齐退出、失败回退、局终校验和按钮防重入，复用原有掉落与重开路径。 |

## 2. 按交付顺序开发

### 第一步 · 先接通两个独立进程（M3.4）

- [ ] 先用准备室验证网络。Win64 Development 包中，房主从控制台执行 `open /Game/ThirdPerson/Maps/Lvl_Lobby?listen`。本机第二进程用 `open 127.0.0.1:7777`，双机改用房主的局域网 IPv4。以本次打包版日志中的实际监听端口为准，PIE 的 17777 仅是此前测试记录。
- [ ] 核对地图至少有两处可用的出生位置。两端各控制自己的角色，各只有一套 HUD，远端可以移动、搜箱、打开背包。
- [ ] 核对 Cook 日志。12 月 14 日编辑器日志提示 `WBP_BackpackItem` 的注释节点缺少 NodeGuid。若打包时仍出现，单独检查该蓝图并复验，记录实际影响。

**完成条件**　同机双进程先通，再用两台电脑各当一次房主。失败时依次核对包版本、监听端口、客户端连接日志、关卡加载与角色生成，区分连接失败和进图后无控制权。

### 第二步 · 给玩家可用的入口（M3.4）

- [ ] 新增 `UTPSSessionSubsystem : UGameInstanceSubsystem`，放在 `Public/Online` 与 `Private/Online`。首版提供 `HostGame()`、`JoinByAddress()`、`LeaveGame()`、连接状态与错误委托。保留同一组 UI 接口供后续房间搜索使用。
- [ ] 新建 `Lvl_MainMenu`，菜单使用独立的轻量 GameMode 和本地控制器。将游戏默认地图切换到菜单，明确把菜单和扩展地图纳入 Cook。提供单人开始、创建对局、输入地址加入三个入口。
- [ ] 房主用 `OpenLevel` 携带 `listen` 打开 `Lvl_Lobby`。客户端验证 IPv4 和可选端口后由本地 PlayerController 调用 `ClientTravel`。只接受合法地址，过滤额外 URL 选项。
- [ ] 状态流为 `Idle → Hosting / Joining → InMatch → Leaving → Idle`。发起请求后锁定重复点击。进入目标世界、确认预期网络模式和本地控制器后才标记成功。网络失败、地图跳转失败、超时统一结束本次请求，清理委托和计时器，回菜单显示可理解的原因并允许重试。多世界 PIE 只处理所属 GameInstance 的事件。
- [x] 包括房主共四席，服务端在登录流程复核人数与阶段。只允许在大厅等待期间加入。开局后不补位，旧背包沿用掉落规则。

**完成条件**　两台电脑仅通过菜单入局。分别测试错误地址、重复点击、满员、对局进行中加入和失败后重试。用第五进程验证满员拒绝，已有四人继续游戏。

### 第三步 · 能离开，也能连续玩（M3.4）

- [ ] 客户端主动离开时只让自己返回菜单。主机继续对局，复用 `PawnLeavingGame → HandlePlayerLeaving → HandleCharacterLootDrop` 和 `Logout` 兜底。分别验证主动离开与进程意外关闭。
- [ ] 房主离开时结束本次监听会话。客户端收到断开事件后返回菜单并提示原因。正常退出和连接异常共用清理流程，避免重复跳转。首版不做房主迁移。
- [ ] 两端从 `MatchSummary` 显示同一结算结果。从大厅进入的对局结算后自动回厅，复核 `RestartExtractionMatch()` 提前回厅和重复点击。跳转失败后恢复可操作状态。
- [ ] 沿用 C++ 管状态与接口、独立 WBP 管表现的规范。菜单用 `USessionMenuWidget → WBP_SessionMenu`。局内退出和结算操作用独立组件挂入 `WBP_MainHUD`，复用现有撤离状态展示。背包打开时 Esc 优先关包，关包后再按 Esc 打开退出菜单。结算时先关包，再由结算界面接管焦点。

**完成条件**　同一组玩家连续完成两局。第二局背包、核心、箱子、倒计时、鼠标焦点与 HUD 委托重新初始化。房主中途退出后，原客户端可直接创建新对局。

### 第四步 · 留下优化前的数据（M3.3 前半）

- [ ] 固定同一构建、地图、两名玩家、相同路线和敌人数量。每次先空闲 30 秒，再做 60 秒相同操作，包含搜箱、整理和交火。拾取核心和撤离另做完整对局回归。每种网络条件跑三次，记录中位数和异常样本。
- [ ] 一组关闭模拟，另一组在远端客户端出站方向增加 80 ms 延迟、2% 丢包。记录施加方向和实际 RTT，避免双端叠加。用 `stat net` 观察流量，使用 Networking Insights 定位高开销对象、属性和 RPC。
- [ ] 主机与远端分开记数据。客户端以本地输入到首个本地视听反馈的时间为准，服务端记录发往该客户端的流量。对照同一版本、同一场景，性能数据与玩法错误分开记录。

| 记录项 | 常规基线 | 弱网基线 | 优化后同条件 |
| --- | --- | --- | --- |
| 实测 RTT / 丢包率 | 待测 | 待测 | 待测 |
| 远端输入到首个反馈的延迟，ms | 待测 | 待测 | 待测 |
| 服务端每连接平均 / 峰值发送量，KB/s | 待测 | 待测 | 待测 |
| 主要复制对象与 RPC 的字节占比 | 待测 | 待测 | 待测 |
| 重复反馈、掉包异常、结算不一致次数 | 待测 | 待测 | 待测 |

### 第五步 · 逐项优化并回归（M3.1 → M3.2 → M3.3 收尾）

1. **远端操作反馈**。从 [TryFire](../Source/TPS_Shoot/Private/Combat/CombatComponent.cpp#L190) 到 [广播表现](../Source/TPS_Shoot/Private/TPSWeapon/WeaponBase.cpp#L193) 量出等待时间。优先分离可立即播放的本地表现和服务器确认的结果。覆盖主机操作、远端操作、服务端拒绝和连续输入，确保反馈无双播、结果以服务端为准。
2. **复制范围**。审核 [当前复制字段](../Source/TPS_Shoot/Private/TPSWeapon/WeaponBase.cpp#L263) 的读取者与归属链。只供本人 HUD 使用的字段优先评估 OwnerOnly。队友可见状态、观战需求和切换归属时的首次同步单独复核。
3. **高频对象**。用追踪数据确认移动复制、短生命周期 Actor、RPC 各占多少。每次只改一个高成本项。背包明细已按所有者复制，只有整理或批量入包造成可复现流量峰值时，再评估增量复制。
4. **复测与取舍**。重复第四步测试，记录前后差值、版本和副作用。出现丢物品、重复结算、队友表现缺失或无可测收益时，回退对应改动。保留打包版双机演示录像和可复查的数据表。

## 3. 双机验收清单

| 场景 | 通过标准 |
| --- | --- |
| 两人同时搜只剩一件物资的箱子 | 仅一人获得该物品，双方箱子状态一致，各自背包独立。 |
| 满包、取消、整理后丢弃 | 未放入的物品留在箱内，取消无收益，丢弃命中选中的 InstanceId。 |
| 远端持宝，主机先入圈 | 触发核心倒计时后，只有持宝者进圈才开始撤离。出圈取消，再入圈重启。 |
| 持宝者死亡或断线 | 核心仅掉落一次，有普通物资时确认 BP_ThirdPersonGameMode 的 DeathCrateClass 有效且仅生成一个掉落包。队友可重拾并完成撤离。 |
| 超时、全灭、成功 | 双方终局阶段、失败原因或带出总价值一致，局终不再入包。 |
| 背包打开时结算、连续重开 | 结算按钮可用，第二局输入正常，无重复 UI、旧数据或残留定时器。 |
| 主机退出、加入失败后重试 | 返回菜单，保留一次明确错误提示，再次加入或创建成功。 |

## 4. 首版完成之后

需要让同一局域网内的玩家免输 IP 时，增加创建、发现、加入和销毁 LAN Session。需要跨网络邀请时，再验证 Steam 好友邀请、身份、连接和打包流程。房主迁移、断线恢复原背包、独立服务器分别立项。

参考 [Epic 多人地图跳转](https://dev.epicgames.com/documentation/unreal-engine/travelling-in-multiplayer-in-unreal-engine) · [网络模拟](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-network-emulation-in-unreal-engine) · [Networking Insights](https://dev.epicgames.com/documentation/unreal-engine/networking-insights-in-unreal-engine)
