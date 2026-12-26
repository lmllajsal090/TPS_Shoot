/**
 * 实现约定：
 * - 远端客户端进入大厅时 Controller、GameState 与 PlayerState 复制到达顺序不保证；通过 GameStateSetEvent + OnRep_PlayerState 兜底触发 RefreshLobby。
 * - PreClientTravel 与 EndPlay 均调用 CloseLobby()，保证无缝切图、主动离开或异常断线时彻底释放 WBP_Lobby、委托与光标状态。
 */

#include "Lobby/LobbyPlayerController.h"
#include "Lobby/LobbyGameMode.h"
#include "Lobby/LobbyGameState.h"
#include "Lobby/LobbyStage.h"
#include "TPS_Shoot.h"
#include "UI/LobbyWidget.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

ALobbyPlayerController::ALobbyPlayerController()
{
	bAutoManageActiveCameraTarget = false;
}

void ALobbyPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalPlayerController())
	{
		return;
	}

	TActorIterator<ALobbyStage> It(GetWorld());
	if (!It || !It->LobbyWidgetClass || It->Displays.Num() != ALobbyGameState::Capacity)
	{
		UE_LOG(LogTPS_Shoot, Error, TEXT("Lobby needs a camera with four displays and a lobby widget"));
		return;
	}

	Stage = *It;
	SetViewTarget(*It);
	Panel = CreateWidget<ULobbyWidget>(this, It->LobbyWidgetClass);
	if (!Panel)
	{
		return;
	}
	Panel->AddToPlayerScreen();
	bShowMouseCursor = true;
	SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
	GetWorld()->GameStateSetEvent.AddUObject(this, &ThisClass::BindLobby);
	BindLobby(GetWorld()->GetGameState());
}

void ALobbyPlayerController::BindLobby(AGameStateBase* State)
{
	if (BoundLobby.IsValid())
	{
		BoundLobby->OnLobbyChanged.RemoveAll(this);
	}
	BoundLobby = Cast<ALobbyGameState>(State);
	if (BoundLobby.IsValid())
	{
		BoundLobby->OnLobbyChanged.AddUObject(this, &ThisClass::RefreshLobby);
		RefreshLobby();
	}
}

void ALobbyPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	RefreshLobby();
}

void ALobbyPlayerController::RefreshLobby()
{
	if (!Panel || !Stage.IsValid() || !BoundLobby.IsValid())
	{
		return;
	}
	TArray<ATPS_ShootPlayerState*> Seats;
	Seats.Init(nullptr, ALobbyGameState::Capacity);
	for (APlayerState* Entry : BoundLobby->PlayerArray)
	{
		auto* Member = Cast<ATPS_ShootPlayerState>(Entry);
		if (IsValid(Member))
		{
			const int32 Slot = Member->GetLobbyPlayerInfo().LobbySlotIndex;
			if (Seats.IsValidIndex(Slot))
			{
				Seats[Slot] = Member;
			}
		}
	}

	for (int32 Index = 0; Index < Seats.Num(); ++Index)
	{
		if (ASkeletalMeshActor* Display = Stage->Displays[Index])
		{
			Display->GetSkeletalMeshComponent()->SetVisibility(Seats[Index] != nullptr, true);
		}
	}
	Panel->Refresh(*BoundLobby, Seats);
}

void ALobbyPlayerController::ServerSetReady_Implementation(bool bReady)
{
	if (auto* Mode = GetWorld()->GetAuthGameMode<ALobbyGameMode>())
	{
		Mode->HandlePlayerReadyChanged(*this, bReady);
	}
}

void ALobbyPlayerController::ServerStartGame_Implementation()
{
	if (auto* Mode = GetWorld()->GetAuthGameMode<ALobbyGameMode>())
	{
		Mode->TryStartGame(*this);
	}
}

void ALobbyPlayerController::LeaveLobby()
{
	if (IsLocalPlayerController())
	{
		UGameplayStatics::OpenLevel(this, TEXT("/Game/ThirdPerson/Maps/Lvl_SciFiExtraction_Expanded"), true);
	}
}

void ALobbyPlayerController::CloseLobby()
{
	GetWorld()->GameStateSetEvent.RemoveAll(this);
	if (BoundLobby.IsValid())
	{
		BoundLobby->OnLobbyChanged.RemoveAll(this);
		BoundLobby.Reset();
	}
	if (Panel)
	{
		Panel->RemoveFromParent();
		Panel = nullptr;
		bShowMouseCursor = false;
		SetInputMode(FInputModeGameOnly());
	}
}

void ALobbyPlayerController::PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bSeamlessTravel)
{
	CloseLobby();
	Super::PreClientTravel(PendingURL, TravelType, bSeamlessTravel);
}

void ALobbyPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	CloseLobby();
	Super::EndPlay(Reason);
}
