// Fill out your copyright notice in the Description page of Project Settings.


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
	
	LobbyPlayerInfo.bIsHost = bInIsHost;
	LobbyPlayerInfo.LobbySlotIndex = InSlotIndex;
}

void ATPS_ShootPlayerState::SetReady(bool bNewReady)
{
	if (!HasAuthority() || LobbyPlayerInfo.bIsReady == bNewReady)
	{
		return;
	}

	LobbyPlayerInfo.bIsReady = bNewReady;
	OnLobbyPlayerInfoChanged.Broadcast(LobbyPlayerInfo);
}

void ATPS_ShootPlayerState::ResetLobbyReadyState()
{
	SetReady(false);
}

void ATPS_ShootPlayerState::OnRep_LobbyPlayerInfo()
{
	OnLobbyPlayerInfoChanged.Broadcast(LobbyPlayerInfo);
}
