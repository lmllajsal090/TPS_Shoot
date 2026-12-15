// 大厅公共阶段与截止时间由服务端写入。成员列表复用 PlayerArray。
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
