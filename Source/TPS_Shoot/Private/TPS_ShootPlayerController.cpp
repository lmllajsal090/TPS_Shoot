// Copyright Epic Games, Inc. All Rights Reserved.


#include "TPS_ShootPlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputMappingContext.h"
#include "Blueprint/UserWidget.h"
#include "TPS_Shoot.h"
#include "TPS_ShootCharacter.h"
#include "TPS_ShootGameMode.h"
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

	// only add IMCs for local player controllers
	if (IsLocalPlayerController())
	{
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

bool ATPS_ShootPlayerController::ShouldUseTouchControls() const
{
	// are we on a mobile platform? Should we force touch?
	return SVirtualJoystick::ShouldDisplayTouchInterface() || bForceTouchControls;
}
