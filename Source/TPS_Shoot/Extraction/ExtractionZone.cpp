// Fill out your copyright notice in the Description page of Project Settings.


#include "Extraction/ExtractionZone.h"

#include "TPS_ShootCharacter.h"
#include "TPS_ShootGameMode.h"
#include "Components/BoxComponent.h"

// Sets default values
AExtractionZone::AExtractionZone()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	
	ZoneVolume = CreateDefaultSubobject<UBoxComponent>("ZoneVolume");
	SetRootComponent(ZoneVolume);
	ZoneVolume->InitBoxExtent(FVector(250.f, 250.f, 150.f));
	
	ZoneVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ZoneVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	ZoneVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	ZoneVolume->SetGenerateOverlapEvents(true);
}

bool AExtractionZone::IsCharacterInside(const ATPS_ShootCharacter* Character) const
{
	if (!IsValid(Character) || Character->IsDead())
	{
		return false;
	}
	for (const TWeakObjectPtr<ATPS_ShootCharacter>& WeakChar : OverlappingPlayers)
	{
		if (WeakChar.Get() == Character)
		{
			return true;
		}
	}
	return false;
}

bool AExtractionZone::HasAnyAlivePlayerInside() const
{
	return GetAlivePlayersInside().Num() > 0;
}

TArray<ATPS_ShootCharacter*> AExtractionZone::GetAlivePlayersInside() const
{
	TArray<ATPS_ShootCharacter*> AlivePlayerArray;
	for (const  TWeakObjectPtr<ATPS_ShootCharacter>WeakChar : OverlappingPlayers)
	{
		ATPS_ShootCharacter* Char = WeakChar.Get();
		if (IsValid(Char)&&!Char->IsDead())
		{
			AlivePlayerArray.Add(Char);
		}
	}
	return AlivePlayerArray;
}

void AExtractionZone::HandleZoneBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority())return;
	
	if (ATPS_ShootCharacter* PlayerChar = Cast<ATPS_ShootCharacter>(OtherActor))
	{
		OverlappingPlayers.Add(PlayerChar);
		NotifyOccupancyChanged();   // 通知 GameMode 重新裁决撤离状态
	}
}

void AExtractionZone::HandleZoneEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (!HasAuthority()) return;

	if (ATPS_ShootCharacter* PlayerChar = Cast<ATPS_ShootCharacter>(OtherActor))
	{
		OverlappingPlayers.Remove(PlayerChar);
		NotifyOccupancyChanged();
	}
}

void AExtractionZone::NotifyOccupancyChanged()
{
	if (!HasAuthority())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		if (ATPS_ShootGameMode* GM = World->GetAuthGameMode<ATPS_ShootGameMode>())
		{
			GM->HandleExtractionZoneOccupancyChanged(this);
		}
	}
}

// Called when the game starts or when spawned
void AExtractionZone::BeginPlay()
{
	Super::BeginPlay();
	
	if (HasAuthority())
	{
		ZoneVolume->OnComponentBeginOverlap.AddDynamic(this, &AExtractionZone::HandleZoneBeginOverlap);
		ZoneVolume->OnComponentEndOverlap.AddDynamic(this,&AExtractionZone::HandleZoneEndOverlap);
	}
}

