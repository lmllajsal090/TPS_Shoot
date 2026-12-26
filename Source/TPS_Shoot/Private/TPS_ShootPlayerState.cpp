/**
 * 实现约定：
 * - 无缝切图（进局/回厅）期间引擎通过 CopyProperties 将旧 PlayerState 数据迁至新实例；此处仅复制 bIsHost 与 LobbySlotIndex，不复制 bIsReady 以自动重置队员准备状态。
 */

#include "TPS_ShootPlayerState.h"

#include "Net/UnrealNetwork.h"

void ATPS_ShootPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATPS_ShootPlayerState, LobbyPlayerInfo);
}

void ATPS_ShootPlayerState::InitializeLobbyInfo(bool bInIsHost, int32 InSlotIndex)
{
	if (!HasAuthority())
	{
		return;
	}
	
	if (LobbyPlayerInfo.bIsHost == bInIsHost && LobbyPlayerInfo.LobbySlotIndex == InSlotIndex
		&& LobbyPlayerInfo.bIsReady == bInIsHost)
	{
		return;
	}

	LobbyPlayerInfo.bIsHost = bInIsHost;
	LobbyPlayerInfo.LobbySlotIndex = InSlotIndex;
	LobbyPlayerInfo.bIsReady = bInIsHost;
	ForceNetUpdate();
	OnLobbyPlayerInfoChanged.Broadcast(LobbyPlayerInfo);
}

void ATPS_ShootPlayerState::SetReady(bool bNewReady)
{
	if (!HasAuthority() || LobbyPlayerInfo.bIsReady == bNewReady)
	{
		return;
	}

	LobbyPlayerInfo.bIsReady = bNewReady;
	ForceNetUpdate();
	OnLobbyPlayerInfoChanged.Broadcast(LobbyPlayerInfo);
}

void ATPS_ShootPlayerState::ResetLobbyReadyState()
{
	SetReady(false);
}

void ATPS_ShootPlayerState::CopyProperties(APlayerState* NewPlayerState)
{
	Super::CopyProperties(NewPlayerState);
	if (auto* Next = Cast<ATPS_ShootPlayerState>(NewPlayerState))
	{
		// 切图只传递座位身份，返回大厅时重新准备。
		Next->LobbyPlayerInfo.bIsHost = LobbyPlayerInfo.bIsHost;
		Next->LobbyPlayerInfo.LobbySlotIndex = LobbyPlayerInfo.LobbySlotIndex;
	}
}

void ATPS_ShootPlayerState::OnRep_PlayerName()
{
	Super::OnRep_PlayerName();
	OnLobbyPlayerInfoChanged.Broadcast(LobbyPlayerInfo);
}

void ATPS_ShootPlayerState::OnRep_LobbyPlayerInfo()
{
	OnLobbyPlayerInfoChanged.Broadcast(LobbyPlayerInfo);
}
