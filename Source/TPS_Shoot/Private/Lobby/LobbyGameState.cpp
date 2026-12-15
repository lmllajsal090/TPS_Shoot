#include "Lobby/LobbyGameState.h"
#include "Net/UnrealNetwork.h"

void ALobbyGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALobbyGameState, StartState);
}

void ALobbyGameState::AddPlayerState(APlayerState* Player)
{
	Super::AddPlayerState(Player);
	if (ATPS_ShootPlayerState* Member = Cast<ATPS_ShootPlayerState>(Player))
	{
		Member->OnLobbyPlayerInfoChanged.AddUniqueDynamic(this, &ALobbyGameState::HandleMemberChanged);
		OnLobbyChanged.Broadcast();
	}
}

void ALobbyGameState::RemovePlayerState(APlayerState* Player)
{
	if (ATPS_ShootPlayerState* Member = Cast<ATPS_ShootPlayerState>(Player))
	{
		Member->OnLobbyPlayerInfoChanged.RemoveDynamic(this, &ALobbyGameState::HandleMemberChanged);
	}
	Super::RemovePlayerState(Player);
	OnLobbyChanged.Broadcast();
}

void ALobbyGameState::HandleMemberChanged(const FLobbyPlayerInfo& Info)
{
	OnLobbyChanged.Broadcast();
}

int32 ALobbyGameState::GetSecondsRemaining() const
{
	return FMath::Max(0, FMath::CeilToInt(StartState.Deadline - GetServerWorldTimeSeconds()));
}

void ALobbyGameState::SetPhase(ELobbyPhase Phase, double Deadline)
{
	if (!HasAuthority() || StartState.Phase == Phase)
	{
		return;
	}
	StartState.Phase = Phase;
	StartState.Deadline = Deadline;
	ForceNetUpdate();
	OnLobbyChanged.Broadcast();
}

void ALobbyGameState::OnRep_StartState()
{
	OnLobbyChanged.Broadcast();
}
