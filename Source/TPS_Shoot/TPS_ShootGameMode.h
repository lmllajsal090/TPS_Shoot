// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 职责：搜-打-撤对局的服务端权威总裁判（GameMode）。
 * 负责维护全局阶段流转、以太之心倒计时、撤离点读条判定、玩家阵亡/断线掉落包与重开。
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

	/** 玩家阵亡后由 ATPS_ShootCharacter::HandleDeath（服务端）调用 */
	void HandlePlayerDied(ATPS_ShootCharacter* DeadCharacter);

	/** 结算界面的重开入口（仅服务端 ServerTravel 重开当前关卡） */
	UFUNCTION(BlueprintCallable, Category = "Extraction")
	void RestartExtractionMatch();

protected:
	virtual void BeginPlay() override;
	virtual void Logout(AController* Exiting) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 拾取以太之心后触发的全局倒计时（秒） */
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

	/** 阵亡或断线共用的掉落逻辑：独立贴地掉落以太之心 + 生成常规战利品掉落包 */
	void HandleCharacterLootDrop(ATPS_ShootCharacter* Character);

	/** 检查是否所有仍在场玩家均已阵亡（Logout 时排除正在离场的 Controller） */
	bool AreAllPlayersDead(const AController* ExcludedController = nullptr) const;

	/** 汇总当前所有存活玩家的战利品总价值 */
	int32 CalculateAliveSquadLootValue() const;

	bool IsCharacterInsideAnyZone(const ATPS_ShootCharacter* Character) const;
	bool HasAnyAlivePlayerInAnyZone() const;

	void StartOrResumeCountdown();
	void HandleCountdownExpired();
	void CompleteExtraction();
	void FailMatch(EExtractionFailReason Reason);
	void ClearAllExtractionTimers();

	TWeakObjectPtr<AAetherCoreActor> ActiveAetherCore;
	TArray<TWeakObjectPtr<AExtractionZone>> RegisteredZones;

	FTimerHandle CountdownTimerHandle;
	FTimerHandle ExtractionTimerHandle;

	bool bCountdownTriggered = false;
	float PausedCountdownRemaining = 0.f;
};
