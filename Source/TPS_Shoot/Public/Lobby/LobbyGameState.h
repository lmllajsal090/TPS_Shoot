/**
 * 职责：四人准备室的公共状态同步中心（服务端写入，全员只读复制）。
 *
 * 主要功能：
 * - 通过 FLobbyStartState（Phase + Deadline）向全员同步大厅阶段（WaitingForPlayers / Starting / Traveling）与开局倒计时服务端截止时间戳。
 * - 不另建玩家数组，直接复用 AGameStateBase::PlayerArray，并在 AddPlayerState / RemovePlayerState 中自动订阅/解绑每个 ATPS_ShootPlayerState 的状态变更。
 * - 将阶段变更、成员进出与准备状态变化统一汇流为单播/多播事件 OnLobbyChanged，供本地 ALobbyPlayerController 一处订阅即可刷新模型与 UI。
 * - 提供 GetSecondsRemaining()，由各端基于 GetServerWorldTimeSeconds() 本地计算倒计时剩余秒数，避免服务端高频同步倒计时数字。
 *
 * 职责边界：不执行准入拦截、座位分配或切图裁决（由 ALobbyGameMode 负责），也不直接持有或操作任何 Widget。
 */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "TPS_ShootPlayerState.h"
#include "LobbyGameState.generated.h"

UENUM(BlueprintType)
enum class ELobbyPhase : uint8
{
	WaitingForPlayers,
	Starting,
	Traveling
};

USTRUCT()
struct FLobbyStartState
{
	GENERATED_BODY()

	UPROPERTY()
	ELobbyPhase Phase = ELobbyPhase::WaitingForPlayers;

	UPROPERTY()
	double Deadline = 0.0;
};

UCLASS()
class TPS_SHOOT_API ALobbyGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	static constexpr int32 Capacity = 4;
	DECLARE_EVENT(ALobbyGameState, FLobbyChanged)
	FLobbyChanged OnLobbyChanged;

	virtual void AddPlayerState(APlayerState* Player) override;
	virtual void RemovePlayerState(APlayerState* Player) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	ELobbyPhase GetPhase() const { return StartState.Phase; }
	int32 GetSecondsRemaining() const;
	void SetPhase(ELobbyPhase Phase, double Deadline = 0.0);

private:
	UPROPERTY(ReplicatedUsing = OnRep_StartState)
	FLobbyStartState StartState;

	UFUNCTION()
	void OnRep_StartState();

	UFUNCTION()
	void HandleMemberChanged(const FLobbyPlayerInfo& Info);
};
