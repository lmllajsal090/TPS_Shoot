#include "UI/LobbyWidget.h"
#include "TPS_Shoot.h"
#include "Lobby/LobbyGameState.h"
#include "Lobby/LobbyPlayerController.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/World.h"
#include "TimerManager.h"

void ULobbySeatWidget::Refresh(const ATPS_ShootPlayerState* Player)
{
	MemberName->SetText(Player ? FText::FromString(Player->GetPlayerName()) : FText::GetEmpty());
	// WBP_LobbySeat 中的状态顺序为空位、房主、待准备、已准备。
	int32 Status = 0;
	if (Player)
	{
		Status = Player->IsHost() ? 1 : (Player->IsReady() ? 3 : 2);
	}
	MemberStatus->SetActiveWidgetIndex(Status);
}

void ULobbyWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	ActionButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleAction);
	LeaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLeave);
}

void ULobbyWidget::Refresh(ALobbyGameState& Lobby, const TArray<ATPS_ShootPlayerState*>& Seats)
{
	ULobbySeatWidget* Cards[] = {Seat0, Seat1, Seat2, Seat3};
	int32 Count = 0;
	bool bAllReady = true;
	for (int32 Index = 0; Index < ALobbyGameState::Capacity; ++Index)
	{
		const auto* Member = Seats[Index];
		Cards[Index]->Refresh(Member);
		if (Member)
		{
			++Count;
			bAllReady &= Member->IsReady();
		}
	}
	PartySize->SetText(FText::Format(NSLOCTEXT("Lobby", "PartySize", "{0} / {1}"), Count, ALobbyGameState::Capacity));

	const auto* Local = GetOwningPlayerState<ATPS_ShootPlayerState>();
	const bool bWaiting = Lobby.GetPhase() == ELobbyPhase::WaitingForPlayers;
	ActionButton->SetIsEnabled(bWaiting && Local && (!Local->IsHost() || bAllReady));
	LeaveButton->SetIsEnabled(Lobby.GetPhase() != ELobbyPhase::Traveling);
	int32 Label = 0;
	if (!bWaiting)
	{
		Label = Lobby.GetPhase() == ELobbyPhase::Starting ? 3 : 4;
	}
	else if (Local && !Local->IsHost())
	{
		Label = Local->IsReady() ? 2 : 1;
	}
	ActionLabel->SetActiveWidgetIndex(Label);

	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.ClearTimer(CountdownTimer);
	const bool bStarting = Lobby.GetPhase() == ELobbyPhase::Starting;
	Countdown->SetVisibility(bStarting ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (bStarting)
	{
		RefreshCountdown();
		Timers.SetTimer(CountdownTimer, this, &ThisClass::RefreshCountdown, 0.1f, true);
	}
}

void ULobbyWidget::RefreshCountdown()
{
	if (const auto* Lobby = GetWorld()->GetGameState<ALobbyGameState>())
	{
		Countdown->SetText(FText::AsNumber(Lobby->GetSecondsRemaining()));
	}
}

void ULobbyWidget::HandleAction()
{
	auto* PC = GetOwningPlayer<ALobbyPlayerController>();
	const auto* Local = GetOwningPlayerState<ATPS_ShootPlayerState>();
	UE_LOG(LogTPS_Shoot, Verbose, TEXT("Lobby action: controller=%s member=%s"), *GetNameSafe(PC), *GetNameSafe(Local));
	if (!PC || !Local)
	{
		return;
	}
	if (Local->IsHost())
	{
		PC->ServerStartGame();
	}
	else
	{
		PC->ServerSetReady(!Local->IsReady());
	}
}

void ULobbyWidget::HandleLeave()
{
	if (auto* PC = GetOwningPlayer<ALobbyPlayerController>())
	{
		PC->LeaveLobby();
	}
}

void ULobbyWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CountdownTimer);
	}
	Super::NativeDestruct();
}
