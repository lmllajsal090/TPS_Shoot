/**
 * 职责：准备室（Lvl_Lobby）与搜打撤对局（Lvl_SciFiExtraction_Expanded）共用的跨地图玩家身份载体。
 *
 * 主要功能：
 * - 复制全员可见的 FLobbyPlayerInfo（bIsHost / LobbySlotIndex / bIsReady），并在修改后主动 ForceNetUpdate()，通过 OnLobbyPlayerInfoChanged 驱动大厅刷新。
 * - 覆写 CopyProperties()：在 Seamless Travel 无缝切图（进局 / 回厅）时仅保留 bIsHost 与 LobbySlotIndex，刻意不复制 bIsReady，使队员回厅后自动重置为未准备状态。
 * - 覆写 OnRep_PlayerName()，确保玩家名称晚到同步时也能触发大厅席位卡名称刷新。
 *
 * 职责边界：只维护跨图持久的队伍身份、座位与准备状态；局内战利品明细与携带价值仍由角色上的 ULootInventoryComponent 维护。
 */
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