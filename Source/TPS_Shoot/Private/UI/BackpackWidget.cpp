#include "UI/BackpackWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Combat/AimComponent.h"
#include "Combat/CombatComponent.h"
#include "Components/Button.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "Extraction/InteractionComponent.h"
#include "Extraction/LootInventoryComponent.h"
#include "Extraction/LootItemDataAsset.h"
#include "Extraction/TPS_ShootGameState.h"
#include "GameFramework/PlayerController.h"
#include "Health/HealthComponent.h"
#include "TPS_ShootCharacter.h"
#include "TPS_ShootPlayerController.h"

namespace
{
	FAnchors GridBounds(int32 X, int32 Y, int32 Width, int32 Height, int32 Columns, int32 Rows)
	{
		return FAnchors(
			static_cast<float>(X) / Columns, static_cast<float>(Y) / Rows,
			static_cast<float>(X + Width) / Columns, static_cast<float>(Y + Height) / Rows);
	}
}

UBackpackWidget::UBackpackWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

void UBackpackWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (CloseButton)
	{
		CloseButton->OnClicked.AddUniqueDynamic(this, &UBackpackWidget::CloseBackpack);
	}
	if (SortButton)
	{
		SortButton->OnClicked.AddUniqueDynamic(this, &UBackpackWidget::SortItems);
	}
	if (DropButton)
	{
		DropButton->OnClicked.AddUniqueDynamic(this, &UBackpackWidget::DropSelectedItem);
	}
}

void UBackpackWidget::SetObservedCharacter(ATPS_ShootCharacter* Character)
{
	if (Character && Character == ObservedCharacter.Get())
	{
		return;
	}

	CloseBackpack();
	if (ULootInventoryComponent* PreviousInventory = Inventory.Get())
	{
		PreviousInventory->OnInventoryUpdated.RemoveDynamic(this, &UBackpackWidget::HandleInventoryUpdated);
		PreviousInventory->OnInventoryFull.RemoveDynamic(this, &UBackpackWidget::HandleInventoryFull);
	}
	if (UHealthComponent* PreviousHealth = Health.Get())
	{
		PreviousHealth->OnDeath.RemoveDynamic(this, &UBackpackWidget::CloseBackpack);
	}
	if (ATPS_ShootGameState* PreviousState = MatchState.Get())
	{
		PreviousState->OnMatchPhaseChanged.RemoveDynamic(this, &UBackpackWidget::HandleMatchPhaseChanged);
	}

	ObservedCharacter = Character;
	Inventory.Reset();
	Health.Reset();
	MatchState.Reset();
	bInventoryFull = false;
	if (!IsValid(Character))
	{
		return;
	}

	if (ULootInventoryComponent* NewInventory = Character->GetLootInventoryComponent())
	{
		Inventory = NewInventory;
		NewInventory->OnInventoryUpdated.AddUniqueDynamic(this, &UBackpackWidget::HandleInventoryUpdated);
		NewInventory->OnInventoryFull.AddUniqueDynamic(this, &UBackpackWidget::HandleInventoryFull);
	}
	if (UHealthComponent* NewHealth = Character->FindComponentByClass<UHealthComponent>())
	{
		Health = NewHealth;
		NewHealth->OnDeath.AddUniqueDynamic(this, &UBackpackWidget::CloseBackpack);
	}
	EnsureMatchStateBound();
}

void UBackpackWidget::EnsureMatchStateBound()
{
	if (MatchState.IsValid())
	{
		return;
	}

	const ATPS_ShootCharacter* Character = ObservedCharacter.Get();
	UWorld* World = Character ? Character->GetWorld() : GetWorld();
	if (ATPS_ShootGameState* NewState = World ? World->GetGameState<ATPS_ShootGameState>() : nullptr)
	{
		MatchState = NewState;
		NewState->OnMatchPhaseChanged.AddUniqueDynamic(this, &UBackpackWidget::HandleMatchPhaseChanged);
	}
}

void UBackpackWidget::NativeDestruct()
{
	SetObservedCharacter(nullptr);
	Super::NativeDestruct();
}

bool UBackpackWidget::CanUseBackpack(const APlayerController* Player, const ATPS_ShootCharacter* Character) const
{
	const UWorld* World = GetWorld();
	const ATPS_ShootGameState* State = World ? World->GetGameState<ATPS_ShootGameState>() : nullptr;
	return IsValid(Player) && Player->IsLocalController() && Character && Player->GetPawn() == Character
		&& !Character->IsDead() && Inventory.IsValid() && (!State || !State->IsMatchEnded());
}

void UBackpackWidget::ToggleBackpack()
{
	if (bIsOpen)
	{
		CloseBackpack();
		return;
	}
	APlayerController* Player = GetOwningPlayer();
	ATPS_ShootCharacter* Character = ObservedCharacter.Get();
	if (!CanUseBackpack(Player, Character))
	{
		return;
	}

	EnsureMatchStateBound();

	if (UCombatComponent* Combat = Character->FindComponentByClass<UCombatComponent>())
	{
		Combat->StopFire();
	}
	if (UAimComponent* Aim = Character->GetAimComponent())
	{
		Aim->StopAiming();
	}
	if (UInteractionComponent* Interaction = Character->GetInteractionComponent())
	{
		Interaction->StopInteract();
	}
	Character->StopJumping();
	bPreviousMouseVisibility = Player->bShowMouseCursor;
	bIsOpen = true;
	UpdateOpenState(true);
	BuildGrid();
	RefreshItems();
	Player->bShowMouseCursor = true;
	UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(Player, this, EMouseLockMode::DoNotLock, true);
}

void UBackpackWidget::CloseBackpack()
{
	if (!bIsOpen)
	{
		return;
	}

	bIsOpen = false;
	SelectedInstanceId = INDEX_NONE;
	UpdateOpenState(false);
	if (APlayerController* Player = GetOwningPlayer(); IsValid(Player) && Player->IsLocalController())
	{
		Player->bShowMouseCursor = bPreviousMouseVisibility;
		UWidgetBlueprintLibrary::SetInputMode_GameOnly(Player, true);
	}
}

bool UBackpackWidget::IsBackpackCloseKey(const FKey& Key) const
{
	if (!Key.IsValid())
	{
		return false;
	}

	const ATPS_ShootPlayerController* PC = Cast<ATPS_ShootPlayerController>(GetOwningPlayer());
	const UEnhancedInputLocalPlayerSubsystem* Input = PC
		? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer())
		: nullptr;

	bool bHasConfiguredCloseAction = false;
	if (PC && Input)
	{
		if (const UInputAction* ToggleAction = PC->GetToggleBackpackAction())
		{
			if (Input->QueryKeysMappedToAction(ToggleAction).Contains(Key))
			{
				return true;
			}
		}
		if (const UInputAction* CloseAction = PC->GetCloseBackpackAction())
		{
			bHasConfiguredCloseAction = true;
			if (Input->QueryKeysMappedToAction(CloseAction).Contains(Key))
			{
				return true;
			}
		}
	}

	// 若尚未在蓝图中配置 CloseBackpackAction，则保留 Esc 兜底，防止 UIOnly 模式下无法关包。
	return !bHasConfiguredCloseAction && Key == EKeys::Escape;
}

FReply UBackpackWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (bIsOpen && IsBackpackCloseKey(KeyEvent.GetKey()))
	{
		if (!KeyEvent.IsRepeat())
		{
			CloseBackpack();
		}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
}

void UBackpackWidget::SelectItem(int32 InstanceId)
{
	const ULootInventoryComponent* Source = Inventory.Get();
	if (bIsOpen && Source && Source->GetLootItems().ContainsByPredicate(
		[InstanceId](const FLootItemEntry& Entry) { return Entry.InstanceId == InstanceId; }))
	{
		SelectedInstanceId = InstanceId;
		RefreshItems();
	}
}

void UBackpackWidget::SortItems()
{
	if (bIsOpen && CanUseBackpack(GetOwningPlayer(), ObservedCharacter.Get()) && !Inventory->IsEmpty())
	{
		Inventory->RequestSortAndRepack();
	}
}

void UBackpackWidget::DropSelectedItem()
{
	if (bIsOpen && SelectedInstanceId > 0 && CanUseBackpack(GetOwningPlayer(), ObservedCharacter.Get()))
	{
		Inventory->RequestDropItemByInstanceId(SelectedInstanceId);
	}
}

void UBackpackWidget::BuildGrid()
{
	const int32 Columns = Inventory->GetGridColumns();
	const int32 Rows = Inventory->GetGridRows();
	ResetGridCells();
	for (int32 Y = 0; Y < Rows; ++Y)
	{
		for (int32 X = 0; X < Columns; ++X)
		{
			AddGridCell(GridBounds(X, Y, 1, 1, Columns, Rows));
		}
	}
}

void UBackpackWidget::RefreshItems()
{
	const ULootInventoryComponent* Source = Inventory.Get();
	if (!bIsOpen || !Source)
	{
		return;
	}

	const auto& Entries = Source->GetLootItems();
	const int32 Columns = Source->GetGridColumns();
	const int32 Rows = Source->GetGridRows();
	UpdateGridSummary(Source->GetUsedCellCount(), Source->GetTotalCellCount(), Source->GetTotalLootValue(), !Entries.IsEmpty());
	const FLootItemEntry* Selection = nullptr;
	for (const FLootItemEntry& Entry : Entries)
	{
		if (!IsValid(Entry.ItemData) || Entry.Quantity <= 0 || Entry.InstanceId <= 0)
		{
			continue;
		}
		int32 Width, Height;
		ULootInventoryComponent::GetEntryEffectiveSize(Entry, Width, Height);
		if (Entry.GridX < 0 || Entry.GridY < 0 || Entry.GridX + Width > Columns || Entry.GridY + Height > Rows)
		{
			continue;
		}
		const bool bSelected = Entry.InstanceId == SelectedInstanceId;
		if (bSelected)
		{
			Selection = &Entry;
		}
		AddGridItem(Entry, GridBounds(Entry.GridX, Entry.GridY, Width, Height, Columns, Rows), bSelected);
	}
	if (Selection)
	{
		UpdateSelectedItem(true, Selection->ItemData->DisplayName, Selection->Quantity,
			static_cast<int64>(Selection->ItemData->BaseValue) * Selection->Quantity);
	}
	else
	{
		SelectedInstanceId = INDEX_NONE;
		UpdateSelectedItem(false, FText::GetEmpty(), 0, 0);
	}
	UpdateFullNotice(bInventoryFull);
}

void UBackpackWidget::HandleInventoryUpdated(int32 TotalValue)
{
	bInventoryFull = false;
	RefreshItems();
}

void UBackpackWidget::HandleInventoryFull(ULootItemDataAsset* RejectedItem)
{
	bInventoryFull = true;
	if (bIsOpen)
	{
		UpdateFullNotice(true);
	}
}

void UBackpackWidget::HandleMatchPhaseChanged(EExtractionMatchPhase Phase, EExtractionFailReason FailReason)
{
	if (Phase == EExtractionMatchPhase::Extracted || Phase == EExtractionMatchPhase::Failed)
	{
		CloseBackpack();
	}
}
