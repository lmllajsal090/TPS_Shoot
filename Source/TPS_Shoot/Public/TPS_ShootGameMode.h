// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 职责：搜-打-撤对局的服务端权威总裁判（仅服务端存在）。
 *
 * 主要功能：
 * - 接收以太之心拾取、撤离区进出、背包价值变动、玩家阵亡与断线（PawnLeavingGame / Logout）等事实通知，统一收口到 EvaluateExtractionState() 裁决阶段流转。
 * - 管理全局警报倒计时与撤离读条的真实服务端定时器（FTimerHandle），并将阶段与截止时间戳写入 ATPS_ShootGameState 广播给全员。
 * - 处理阵亡/断线掉包防死局（先验证并生成掉落容器再提交背包转移，带幂等防重复掉包）、统一对局结束停机清理与 ServerTravel 重开。
 *
 * 职责边界：不管具体输入、箱子开闭细节或客户端特效/UI 排版；只听下层实体上报的事实，单向写入 ATPS_ShootGameState。
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Extraction/ExtractionTypes.h"
#include "TPS_ShootGameMode.generated.h"

class AAetherCoreActor;
class AExtractionZone;
class ALootContainerActor;
class ATPS_ShootCharacter;
class ATPS_ShootGameState;

UCLASS(abstract)
class TPS_SHOOT_API ATPS_ShootGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATPS_ShootGameMode();

	/** 玩家拾取以太之心后由 AAetherCoreActor（服务端）调用 */
	void HandleAetherCorePickedUp(AAetherCoreActor* CoreActor, ATPS_ShootCharacter* Picker);

	/** 玩家进出撤离区后由 AExtractionZone（服务端）调用 */
	void HandleExtractionZoneOccupancyChanged(AExtractionZone* Zone);

	/** 任意玩家背包总价值变化时由 ULootInventoryComponent（服务端）调用，重评撤离价值门槛 */
	void HandleSquadLootValueChanged();

	/** 玩家阵亡后由 ATPS_ShootCharacter::HandleDeath（服务端）调用 */
	void HandlePlayerDied(ATPS_ShootCharacter* DeadCharacter);

	/** 玩家断线离场销毁 Pawn 前由 ATPS_ShootPlayerController::PawnLeavingGame（服务端）提前调用 */
	void HandlePlayerLeaving(AController* LeavingController, ATPS_ShootCharacter* LeavingCharacter);

	/** 玩家在背包 UI 主动丢弃单件常规战利品时调用；返回 true 表示掉落容器已安全生成 */
	bool HandlePlayerDroppedSingleItem(ATPS_ShootCharacter* Character, const FLootItemEntry& DroppedEntry);

	/** 玩家在背包 UI 主动丢弃以太之心时调用（大金贴地掉落并重评撤离状态） */
	bool HandlePlayerDroppedAetherCore(ATPS_ShootCharacter* Character);

	/** 结算后由服务端处理。大厅队伍一起回厅，直接进图沿用原地重开。 */
	UFUNCTION(BlueprintCallable, Category = "Extraction")
	void RestartExtractionMatch();

protected:
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void PreLogin(const FString& Options, const FString& Address,
		const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void BeginPlay() override;
	virtual void Logout(AController* Exiting) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 拾取以太之心后触发的全局倒计时（秒）；设为 0 表示拾取大金不开启限时倒计时 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction", meta = (ClampMin = "0.0"))
	float ObjectiveCountdownDuration = 90.f;

	/** 撤离区读条时长（秒）；设为 0 表示进圈秒撤 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction", meta = (ClampMin = "0.0"))
	float ExtractionHoldDuration = 5.f;

	/** 撤离所需全队最低战利品价值（0 = 随时见好就收撤离） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction", meta = (ClampMin = "0"))
	int32 MinRequiredExtractionValue = 0;

	/** false = 随时可撤，拿以太之心属于高收益+倒计时刺激；true = 必须持有以太之心才能撤 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction")
	bool bRequireAetherCoreToExtract = false;

	/** 以太之心掉落时是否暂停全局倒计时（默认继续推进，保持撤离压迫感） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction")
	bool bPauseCountdownWhenDropped = false;

	/** 玩家阵亡或断线时在原地生成的掉落包蓝图（如 BP_DeathCrate） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction")
	TSubclassOf<ALootContainerActor> DeathCrateClass;

	/** 阵亡掉落包贴地生成时的 Z 轴抬高偏移 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction")
	float DeathCrateGroundOffset = 15.f;

private:
	ATPS_ShootGameState* GetExtractionGameState() const;
	bool IsMatchEnded() const;

	/** 统一撤离裁决：根据当前圈内玩家、大金持有状态与价值门槛，开启/保持/中断撤离读条 */
	void EvaluateExtractionState();

	/** 阵亡或断线共用的幂等掉包逻辑：贴地掉落以太之心 + 事务安全生成常规战利品掉落包 */
	void HandleCharacterLootDrop(ATPS_ShootCharacter* Character);

	/** 内部公共辅助：贴地生成一个掉落包容器（阵亡全掉与背包单件丢弃共用） */
	ALootContainerActor* SpawnLootCrateAtLocation(const ATPS_ShootCharacter* Character, const FVector& OriginLocation) const;

	/** 检查是否所有仍在场玩家均已阵亡（断线离场时排除正在离场的 Controller） */
	bool AreAllPlayersDead(const AController* ExcludedController = nullptr) const;

	/** 汇总当前所有存活玩家的战利品总价值 */
	int32 CalculateAliveSquadLootValue() const;

	bool IsCharacterInsideAnyZone(const ATPS_ShootCharacter* Character) const;
	bool HasAnyAlivePlayerInAnyZone() const;

	/** 启动或恢复全局倒计时；返回 true 表示本局存在激活的限时倒计时 */
	bool StartOrResumeCountdown();
	void HandleCountdownExpired();
	void CompleteExtraction();
	void FailMatch(EExtractionFailReason Reason);

	/** 统一对局结束收口：停定时器 -> 原子同步结算摘要 -> 权威停止所有玩家战斗/交互与敌人 AI */
	void FinalizeMatch(EExtractionMatchPhase EndPhase, EExtractionFailReason Reason, int32 ExtractedValue);
	bool bFromLobby = false;
	FTimerHandle ReturnToLobbyTimer;
	void ReturnToLobby();
	void ClearAllExtractionTimers();

	TWeakObjectPtr<AAetherCoreActor> ActiveAetherCore;
	TArray<TWeakObjectPtr<AExtractionZone>> RegisteredZones;

	/** 幂等保护：记录已完成掉包的角色，避免 PawnLeavingGame / Logout / HandleDeath 重复掉落 */
	TSet<TWeakObjectPtr<ATPS_ShootCharacter>> LootDroppedCharacters;

	FTimerHandle CountdownTimerHandle;
	FTimerHandle ExtractionTimerHandle;

	bool bCountdownTriggered = false;
	float PausedCountdownRemaining = 0.f;
};
