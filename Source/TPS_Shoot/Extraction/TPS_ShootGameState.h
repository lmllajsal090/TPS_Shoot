/**
 * 职责：搜-打-撤对局的联机状态广播站（Server 写 / All Clients 读，继承 AGameStateBase 与 GameMode 匹配）。
 *
 * 主要功能：
 * - 通过单个原子结构体 MatchSummary 向全员复制对局阶段、失败原因与带出总价值，保证结算数据同帧一致。
 * - 不每秒同步倒计时，而是由客户端调用 GetRemainingCountdownSeconds / GetRemainingExtractionSeconds / GetExtractionProgress 结合 GetServerWorldTimeSeconds() 本地插值计算。
 * - 通过 OnMatchPhaseChanged 与 OnObjectiveCarrierChanged 动态多播委托驱动 HUD 零 Tick 刷新。
 *
 * 职责边界：只做状态公告与本地时间查询，不做任何规则裁决；真实到期定时器与阶段切换完全由 ATPS_ShootGameMode 控制。
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Extraction/ExtractionTypes.h"
#include "TPS_ShootCharacter.h"
#include "TPS_ShootGameState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FOnExtractionPhaseChanged,
	EExtractionMatchPhase, NewPhase,
	EExtractionFailReason, FailReason);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FOnObjectiveCarrierChanged,
	ATPS_ShootCharacter*, NewCarrier);

/**
 * 搜打撤全局对局状态（与 ATPS_ShootGameMode : AGameModeBase 成对，必须继承 AGameStateBase）。
 * 倒计时与撤离读条只复制一次“截止服务器时间戳”，客户端本地用 GetServerWorldTimeSeconds() 实时插值。
 */
UCLASS()
class TPS_SHOOT_API ATPS_ShootGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(BlueprintAssignable, Category = "Extraction")
	FOnExtractionPhaseChanged OnMatchPhaseChanged;

	UPROPERTY(BlueprintAssignable, Category = "Extraction")
	FOnObjectiveCarrierChanged OnObjectiveCarrierChanged;

	// ==================== 客户端 & 蓝图只读查询 ====================

	UFUNCTION(BlueprintPure, Category = "Extraction")
	const FExtractionMatchSummary& GetMatchSummary() const { return MatchSummary; }

	UFUNCTION(BlueprintPure, Category = "Extraction")
	EExtractionMatchPhase GetMatchPhase() const { return MatchSummary.MatchPhase; }

	UFUNCTION(BlueprintPure, Category = "Extraction")
	EExtractionFailReason GetFailReason() const { return MatchSummary.FailReason; }

	UFUNCTION(BlueprintPure, Category = "Extraction")
	bool IsMatchEnded() const
	{
		return MatchSummary.MatchPhase == EExtractionMatchPhase::Extracted
			|| MatchSummary.MatchPhase == EExtractionMatchPhase::Failed;
	}

	UFUNCTION(BlueprintPure, Category = "Extraction")
	ATPS_ShootCharacter* GetObjectiveCarrier() const { return ObjectiveCarrier; }

	UFUNCTION(BlueprintPure, Category = "Extraction")
	bool HasObjectiveCarrier() const { return IsValid(ObjectiveCarrier); }

	UFUNCTION(BlueprintPure, Category = "Extraction")
	int32 GetSquadExtractedTotalValue() const { return MatchSummary.SquadExtractedTotalValue; }

	UFUNCTION(BlueprintPure, Category = "Extraction")
	float GetRemainingCountdownSeconds() const;

	UFUNCTION(BlueprintPure, Category = "Extraction")
	float GetRemainingExtractionSeconds() const;

	/** 返回 0.0 ~ 1.0，供撤离进度条直接使用 */
	UFUNCTION(BlueprintPure, Category = "Extraction")
	float GetExtractionProgress() const;

	// ==================== 服务端权威写入接口（由 GameMode 调用） ====================

	/** 原子更新对局阶段、失败原因与结算带出总价值 */
	void SetMatchSummary(
		EExtractionMatchPhase NewPhase,
		EExtractionFailReason NewFailReason = EExtractionFailReason::None,
		int32 NewSquadExtractedTotalValue = 0);

	void SetMatchPhase(EExtractionMatchPhase NewPhase, EExtractionFailReason NewFailReason = EExtractionFailReason::None);
	void SetObjectiveCarrier(ATPS_ShootCharacter* NewCarrier);
	void SetCountdownEndServerTime(float NewEndServerTime);
	void SetExtractionWindow(float NewEndServerTime, float NewHoldDuration);
	void ClearExtractionWindow();
	void SetSquadExtractedTotalValue(int32 NewTotalValue);

private:
	/** 单结构体原子复制，杜绝客户端收到新阶段时 FailReason 或带出总价值尚未同步的问题 */
	UPROPERTY(ReplicatedUsing = OnRep_MatchSummary)
	FExtractionMatchSummary MatchSummary;

	UPROPERTY(ReplicatedUsing = OnRep_ObjectiveCarrier)
	TObjectPtr<ATPS_ShootCharacter> ObjectiveCarrier = nullptr;

	/** 拿到以太之心后的全局倒计时截止时间（ServerWorldTimeSeconds） */
	UPROPERTY(Replicated)
	float CountdownEndServerTime = 0.f;

	/** 进入撤离区后的读条截止时间（ServerWorldTimeSeconds） */
	UPROPERTY(Replicated)
	float ExtractionEndServerTime = 0.f;

	/** 本次撤离读条总时长（用于算 0~1 进度百分比） */
	UPROPERTY(Replicated)
	float ExtractionHoldDuration = 0.f;

	UFUNCTION()
	void OnRep_MatchSummary();

	UFUNCTION()
	void OnRep_ObjectiveCarrier();
};
