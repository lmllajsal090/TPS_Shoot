// 大厅和对局共用玩家身份。全员可见座位与准备状态，背包明细仍由角色组件维护。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "TPS_ShootPlayerState.generated.h"

USTRUCT(BlueprintType)
struct FLobbyPlayerInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	bool bIsReady = false;

	UPROPERTY(BlueprintReadOnly)
	bool bIsHost = false;

	UPROPERTY(BlueprintReadOnly)
	int32 LobbySlotIndex = INDEX_NONE;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FOnLobbyPlayerInfoChanged,
	const FLobbyPlayerInfo&,
	NewInfo
);

UCLASS()
class TPS_SHOOT_API ATPS_ShootPlayerState : public APlayerState
{
	GENERATED_BODY()

public:

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps
	) const override;

	// 大厅状态变化通知
	UPROPERTY(BlueprintAssignable, Category = "Lobby")
	FOnLobbyPlayerInfoChanged OnLobbyPlayerInfoChanged;

	// ==================== 只读查询 ====================

	UFUNCTION(BlueprintPure, Category = "Lobby")
	const FLobbyPlayerInfo& GetLobbyPlayerInfo() const
	{
		return LobbyPlayerInfo;
	}

	UFUNCTION(BlueprintPure, Category = "Lobby")
	bool IsReady() const
	{
		return LobbyPlayerInfo.bIsReady;
	}

	UFUNCTION(BlueprintPure, Category = "Lobby")
	bool IsHost() const
	{
		return LobbyPlayerInfo.bIsHost;
	}

	// ==================== 服务端写入 ====================

	void InitializeLobbyInfo(bool bInIsHost, int32 InSlotIndex);

	void SetReady(bool bNewReady);

	void ResetLobbyReadyState();

protected:
	virtual void CopyProperties(APlayerState* NewPlayerState) override;
	virtual void OnRep_PlayerName() override;

private:

	UPROPERTY(ReplicatedUsing = OnRep_LobbyPlayerInfo)
	FLobbyPlayerInfo LobbyPlayerInfo;

	UFUNCTION()
	void OnRep_LobbyPlayerInfo();
};