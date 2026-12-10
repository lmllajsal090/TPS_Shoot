// Copyright Epic Games, Inc. All Rights Reserved.


#include "TPS_ShootPlayerController.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Blueprint/UserWidget.h"
#include "Components/InputComponent.h"
#include "TPS_Shoot.h"
#include "TPS_ShootCharacter.h"
#include "TPS_ShootGameMode.h"
#include "UI/BackpackWidget.h"
#include "UI/TPSHUD.h"
#include "UI/TPSMainHUD.h"
#include "Widgets/Input/SVirtualJoystick.h"

void ATPS_ShootPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// only spawn touch controls on local player controllers
	if (ShouldUseTouchControls() && IsLocalPlayerController())
	{
		// spawn the mobile controls widget
		MobileControlsWidget = CreateWidget<UUserWidget>(this, MobileControlsWidgetClass);

		if (MobileControlsWidget)
		{
			// add the controls to the player screen
			MobileControlsWidget->AddToPlayerScreen(0);

		} else {

			UE_LOG(LogTPS_Shoot, Error, TEXT("Could not spawn mobile controls widget."));

		}

	}
}

void ATPS_ShootPlayerController::PawnLeavingGame()
{
	// UE 5.8 中 PlayerController::Destroyed 会在 GameMode::Logout 之前调用 PawnLeavingGame 并销毁 Pawn，
	// 因此必须在 Super::PawnLeavingGame() 销毁 Pawn 前先由服务端完成掉包与大金归还。
	if (HasAuthority())
	{
		if (ATPS_ShootCharacter* LeavingChar = Cast<ATPS_ShootCharacter>(GetPawn()))
		{
			if (UWorld* World = GetWorld())
			{
				if (ATPS_ShootGameMode* GM = World->GetAuthGameMode<ATPS_ShootGameMode>())
				{
					GM->HandlePlayerLeaving(this, LeavingChar);
				}
			}
		}
	}

	Super::PawnLeavingGame();
}

void ATPS_ShootPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	// only add IMCs and bind local UI actions for local player controllers
	if (IsLocalPlayerController())
	{
		if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent))
		{
			if (ToggleBackpackAction)
			{
				EnhancedInputComponent->BindAction(
					ToggleBackpackAction,
					ETriggerEvent::Started,
					this,
					&ATPS_ShootPlayerController::ToggleBackpack);
			}
			if (CloseBackpackAction)
			{
				EnhancedInputComponent->BindAction(
					CloseBackpackAction,
					ETriggerEvent::Started,
					this,
					&ATPS_ShootPlayerController::CloseBackpack);
			}
		}

		// Add Input Mapping Contexts
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			for (UInputMappingContext* CurrentContext : DefaultMappingContexts)
			{
				Subsystem->AddMappingContext(CurrentContext, 0);
			}

			// only add these IMCs if we're not using mobile touch input
			if (!ShouldUseTouchControls())
			{
				for (UInputMappingContext* CurrentContext : MobileExcludedMappingContexts)
				{
					Subsystem->AddMappingContext(CurrentContext, 0);
				}
			}
		}
	}
}

void ATPS_ShootPlayerController::ToggleBackpack()
{
	const ATPSHUD* HUD = GetHUD<ATPSHUD>();
	if (HUD && IsValid(HUD->MainHUD) && IsValid(HUD->MainHUD->BackpackWidget))
	{
		HUD->MainHUD->BackpackWidget->ToggleBackpack();
	}
}

void ATPS_ShootPlayerController::CloseBackpack()
{
	const ATPSHUD* HUD = GetHUD<ATPSHUD>();
	if (HUD && IsValid(HUD->MainHUD) && IsValid(HUD->MainHUD->BackpackWidget))
	{
		HUD->MainHUD->BackpackWidget->CloseBackpack();
	}
}

bool ATPS_ShootPlayerController::ShouldUseTouchControls() const
{
	// are we on a mobile platform? Should we force touch?
	return SVirtualJoystick::ShouldDisplayTouchInterface() || bForceTouchControls;
}
