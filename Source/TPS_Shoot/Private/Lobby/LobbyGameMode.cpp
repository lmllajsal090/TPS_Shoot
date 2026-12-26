/**
 * 实现约定：
 * - PreLogin 与 InitNewPlayer 双重调用 CheckAdmission()，防止并发登录时多人同时通过初审或在登录半途房主已开始倒计时。
 * - 座位分配写在 GenericPlayerInitialization 而非 PostLogin，确保首次登录与无缝回厅（HandleSeamlessTravelPlayer）走同一套保座逻辑。
 * - ServerTravel 携带 ?FromLobby 选项，供对局 ATPS_ShootGameMode::InitGame 识别来源以开启局中禁入与结算自动回厅。
 */

#include "Lobby/LobbyGameMode.h"
#include "Lobby/LobbyGameState.h"
#include "Lobby/LobbyPlayerController.h"
#include "Engine/World.h"
#include "TimerManager.h"

ALobbyGameMode::ALobbyGameMode()
{
	PlayerStateClass = ATPS_ShootPlayerState::StaticClass();
	PlayerControllerClass = ALobbyPlayerController::StaticClass();
	GameStateClass = ALobbyGameState::StaticClass();
	DefaultPawnClass = nullptr;
	bUseSeamlessTravel = true;
	bStartPlayersAsSpectators = true;
}

int32 ALobbyGameMode::FindAvailableSlot(const APlayerState* Ignore) const
{
	bool Occupied[ALobbyGameState::Capacity] = {};
	for (APlayerState* Player : GameState->PlayerArray)
	{
		const auto* Member = Cast<ATPS_ShootPlayerState>(Player);
		if (!IsValid(Member) || Member == Ignore)
		{
			continue;
		}
		const int32 Index = Member->GetLobbyPlayerInfo().LobbySlotIndex;
		if (Index >= 0 && Index < ALobbyGameState::Capacity)
		{
			Occupied[Index] = true;
		}
	}
	// 0 号位留给本地房主，队员离开时其余座位保持不动。
	for (int32 Index = 1; Index < ALobbyGameState::Capacity; ++Index)
	{
		if (!Occupied[Index])
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

FString ALobbyGameMode::CheckAdmission() const
{
	const auto* Lobby = GetGameState<ALobbyGameState>();
	if (!Lobby || Lobby->GetPhase() != ELobbyPhase::WaitingForPlayers)
	{
		return TEXT("LobbyLocked");
	}
	return FindAvailableSlot(nullptr) == INDEX_NONE ? TEXT("LobbyFull") : FString();
}

void ALobbyGameMode::PreLogin(const FString& Options, const FString& Address,
	const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (ErrorMessage.IsEmpty())
	{
		ErrorMessage = CheckAdmission();
	}
}

FString ALobbyGameMode::InitNewPlayer(APlayerController* NewPlayer, const FUniqueNetIdRepl& UniqueId,
	const FString& Options, const FString& Portal)
{
	// PreLogin 到实际登录期间可能有其他玩家抢先入座，或房主已启动倒计时。
	if (!NewPlayer->IsLocalPlayerController())
	{
		const FString Error = CheckAdmission();
		if (!Error.IsEmpty())
		{
			return Error;
		}
	}
	return Super::InitNewPlayer(NewPlayer, UniqueId, Options, Portal);
}

void ALobbyGameMode::GenericPlayerInitialization(AController* Controller)
{
	Super::GenericPlayerInitialization(Controller);
	auto* PC = Cast<APlayerController>(Controller);
	auto* Member = PC ? PC->GetPlayerState<ATPS_ShootPlayerState>() : nullptr;
	if (!Member)
	{
		return;
	}

	// 首次登录与无缝返回大厅共用此入口。返回时沿用服务端复制过来的座位。
	const bool bHost = PC->IsLocalPlayerController();
	const int32 Previous = Member->GetLobbyPlayerInfo().LobbySlotIndex;
	int32 Slot = 0;
	if (!bHost)
	{
		Slot = Previous > 0 && Previous < ALobbyGameState::Capacity ? Previous : FindAvailableSlot(Member);
	}
	Member->InitializeLobbyInfo(bHost, Slot);
	UE_LOG(LogGameMode, Log, TEXT("Lobby member joined: slot=%d host=%d"), Slot, bHost);
}

void ALobbyGameMode::HandlePlayerReadyChanged(APlayerController& Player, bool bReady)
{
	if (Player.IsLocalPlayerController() || GetGameState<ALobbyGameState>()->GetPhase() != ELobbyPhase::WaitingForPlayers)
	{
		return;
	}
	if (auto* Member = Player.GetPlayerState<ATPS_ShootPlayerState>())
	{
		Member->SetReady(bReady);
		UE_LOG(LogGameMode, Log, TEXT("Lobby ready: slot=%d ready=%d"), Member->GetLobbyPlayerInfo().LobbySlotIndex, bReady);
	}
}

bool ALobbyGameMode::CanStartGame() const
{
	bool bHostPresent = false;
	for (APlayerState* Player : GameState->PlayerArray)
	{
		const auto* Member = Cast<ATPS_ShootPlayerState>(Player);
		if (!IsValid(Member) || Member->GetLobbyPlayerInfo().LobbySlotIndex == INDEX_NONE || !Member->IsReady())
		{
			return false;
		}
		bHostPresent |= Member->IsHost();
	}
	return bHostPresent && GameState->PlayerArray.Num() <= ALobbyGameState::Capacity;
}

void ALobbyGameMode::TryStartGame(APlayerController& Requester)
{
	auto* Lobby = GetGameState<ALobbyGameState>();
	if (!Requester.IsLocalPlayerController() || Lobby->GetPhase() != ELobbyPhase::WaitingForPlayers || !CanStartGame())
	{
		return;
	}
	constexpr float Duration = 3.f;
	Lobby->SetPhase(ELobbyPhase::Starting, Lobby->GetServerWorldTimeSeconds() + Duration);
	GetWorldTimerManager().SetTimer(CountdownTimer, this, &ALobbyGameMode::FinishCountdown, Duration);
}

void ALobbyGameMode::FinishCountdown()
{
	auto* Lobby = GetGameState<ALobbyGameState>();
	if (Lobby->GetPhase() != ELobbyPhase::Starting || !CanStartGame())
	{
		CancelCountdown();
		return;
	}

	Lobby->SetPhase(ELobbyPhase::Traveling);
	if (!GetWorld()->ServerTravel(TEXT("/Game/ThirdPerson/Maps/Lvl_SciFiExtraction_Expanded?FromLobby"), true))
	{
		Lobby->SetPhase(ELobbyPhase::WaitingForPlayers);
	}
}

void ALobbyGameMode::CancelCountdown()
{
	GetWorldTimerManager().ClearTimer(CountdownTimer);
	GetGameState<ALobbyGameState>()->SetPhase(ELobbyPhase::WaitingForPlayers);
}

void ALobbyGameMode::Logout(AController* Exiting)
{
	auto* Lobby = GetGameState<ALobbyGameState>();
	if (Lobby && Lobby->GetPhase() == ELobbyPhase::Starting)
	{
		CancelCountdown();
	}
	Super::Logout(Exiting);
}

void ALobbyGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(CountdownTimer);
	Super::EndPlay(Reason);
}
