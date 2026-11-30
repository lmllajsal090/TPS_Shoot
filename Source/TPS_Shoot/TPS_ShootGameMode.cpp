// Copyright Epic Games, Inc. All Rights Reserved.

#include "TPS_ShootGameMode.h"
#include "EngineUtils.h"
#include "TPS_ShootCharacter.h"

ATPS_ShootGameMode::ATPS_ShootGameMode()
{
	GameStateClass = ATPS_ShootCharacter::StaticClass();
}

void ATPS_ShootGameMode::HandleAetherCorePickedUp(AAetherCoreActor* CoreActor, ATPS_ShootCharacter* Picker)
{
	
}

void ATPS_ShootGameMode::HandleExtractionZoneOccupancyChanged(AExtractionZone* Zone)
{
	
}

void ATPS_ShootGameMode::HandlePlayerDied(ATPS_ShootCharacter* DeadCharacter)
{
	
}

void ATPS_ShootGameMode::RestartExtractionMatch()
{
	
}

void ATPS_ShootGameMode::BeginPlay()
{
	Super::BeginPlay();
	
}
