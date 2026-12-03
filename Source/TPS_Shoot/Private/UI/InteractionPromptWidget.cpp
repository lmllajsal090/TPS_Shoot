#include "UI/InteractionPromptWidget.h"

#include "Engine/World.h"
#include "Extraction/TPS_ShootGameState.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "TPS_ShootCharacter.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "Extraction/InteractionComponent.h"
#include "Extraction/LootContainerActor.h"

void UInteractionPromptWidget::SetObservedCharacter(ATPS_ShootCharacter* Character)
{
	if (ObservedCharacter.Get() == Character && IsValid(Character))
	{
		return;
	}
	if (UInteractionComponent* OldInteraction = ObservedInteractionComponent.Get())
	{
		OldInteraction->OnInteractResult.RemoveDynamic(this, &UInteractionPromptWidget::HandleInteractResult);
	}
	ObservedCharacter = Character;
	ObservedInteractionComponent = IsValid(Character) ? Character->GetInteractionComponent() : nullptr;
	LastLootSuccessTime = -1.0;
	if (UInteractionComponent* Interaction = ObservedInteractionComponent.Get())
	{
		Interaction->OnInteractResult.AddUniqueDynamic(this, &UInteractionPromptWidget::HandleInteractResult);
	}
}

void UInteractionPromptWidget::NativeConstruct()
{
	Super::NativeConstruct();

	UWorld* World = GetWorld();
	const APlayerController* Player = GetOwningPlayer();
	if (World && Player && Player->IsLocalController())
	{
		FTimerManagerTimerParameters Parameters;
		Parameters.bLoop = true;
		Parameters.bMaxOncePerFrame = true;
		World->GetTimerManager().SetTimer(RefreshTimer, this, &UInteractionPromptWidget::RefreshPresentation, 0.05f, Parameters);
		RefreshPresentation();
	}
}

void UInteractionPromptWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
	SetObservedCharacter(nullptr);
	Super::NativeDestruct();
}

void UInteractionPromptWidget::HandleInteractResult(AActor* TargetActor, bool bSucceeded)
{
	if (const UWorld* World = GetWorld(); World && bSucceeded && Cast<ALootContainerActor>(TargetActor))
	{
		LastLootSuccessTime = World->GetTimeSeconds();
	}
}

// 汇总交互提示数据供蓝图 HUD 使用：
// Prompt=提示文本；InputKey=交互按键显示名；bHold=是否长按；
// bInteracting=是否正在交互；Progress=交互进度(0~1)；
// RemainingSeconds=剩余交互时间；SecondsSinceLootSuccess=距上次搜刮成功秒数(-1=无)
void UInteractionPromptWidget::ReadInteractionData(FText& Prompt, FText& InputKey, bool& bHold, bool& bInteracting,
	float& Progress, float& RemainingSeconds, float& SecondsSinceLootSuccess) const
{
	Prompt = FText::GetEmpty();
	InputKey = FText::GetEmpty();
	bHold = false;
	bInteracting = false;
	Progress = 0.f;
	RemainingSeconds = 0.f;
	SecondsSinceLootSuccess = -1.f;

	const UWorld* World = GetWorld();
	const ATPS_ShootCharacter* Character = ObservedCharacter.Get();
	if (!World || !IsValid(Character) || Character->IsDead())
	{
		return;
	}
	const ATPS_ShootGameState* State = World->GetGameState<ATPS_ShootGameState>();
	if (IsValid(State) && State->IsMatchEnded())
	{
		return;
	}

	const UInteractionComponent* Interaction = Character->GetInteractionComponent();
	if (!IsValid(Interaction))
	{
		return;
	}
	Prompt = Interaction->GetHUDInteractPrompt(bHold);
	bInteracting = Interaction->IsInteracting();
	Progress = Interaction->GetInteractProgress();
	RemainingSeconds = Interaction->GetHUDInteractSecondsRemaining();
	if (LastLootSuccessTime >= 0.0)
	{
		SecondsSinceLootSuccess = static_cast<float>(World->GetTimeSeconds() - LastLootSuccessTime);
	}

	const APlayerController* Player = GetOwningPlayer();
	if (Prompt.IsEmpty() || !Player || !Character->GetInteractInputAction())
	{
		return;
	}
	const UEnhancedInputLocalPlayerSubsystem* Input =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player->GetLocalPlayer());
	if (!Input)
	{
		return;
	}
	for (const FKey& Key : Input->QueryKeysMappedToAction(Character->GetInteractInputAction()))
	{
		if (Key.IsValid() && (InputKey.IsEmpty() || !Key.IsGamepadKey()))
		{
			InputKey = Key.GetDisplayName(false);
			if (!Key.IsGamepadKey())
			{
				break;
			}
		}
	}
}
