// Fill out your copyright notice in the Description page of Project Settings.

#include "Extraction/LootContainerActor.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Extraction/LootInventoryComponent.h"
#include "Net/UnrealNetwork.h"
#include "TPS_ShootCharacter.h"

ALootContainerActor::ALootContainerActor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	ContainerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ContainerMesh"));
	SetRootComponent(ContainerMesh);
	ContainerMesh->SetCollisionProfileName(TEXT("BlockAll"));

	InteractionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractionSphere"));
	InteractionSphere->SetupAttachment(ContainerMesh);
	InteractionSphere->SetSphereRadius(MaxInteractDistance);
	InteractionSphere->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	InteractionSphere->SetGenerateOverlapEvents(true);
}

void ALootContainerActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALootContainerActor, ContainerDisplayName);
	DOREPLIFETIME(ALootContainerActor, SearchDuration);
	DOREPLIFETIME(ALootContainerActor, bIsLooted);
}

void ALootContainerActor::BeginPlay()
{
	Super::BeginPlay();

	// LootContents 仅服务端持有；必须加 HasAuthority()，否则客户端会误把所有箱子标成已搜空。
	if (HasAuthority() && LootContents.IsEmpty())
	{
		bIsLooted = true;
	}

	OnLootedStateChanged(bIsLooted);
}

void ALootContainerActor::InitializeAsDeathCrate(const TArray<FLootItemEntry>& DroppedItems, const FText& CrateDisplayName)
{
	if (!HasAuthority())
	{
		return;
	}

	LootContents = DroppedItems;
	SearchDuration = 0.6f;
	ContainerDisplayName = CrateDisplayName;
	bIsLooted = LootContents.IsEmpty();

	OnLootedStateChanged(bIsLooted);
	ForceNetUpdate();
}

bool ALootContainerActor::CanInteract(const ATPS_ShootCharacter* Interactor) const
{
	if (bIsLooted || !IsValid(Interactor) || Interactor->IsDead())
	{
		return false;
	}

	const float DistSq = FVector::DistSquared(Interactor->GetActorLocation(), GetActorLocation());
	return DistSq <= FMath::Square(MaxInteractDistance);
}

FText ALootContainerActor::GetInteractPrompt(const ATPS_ShootCharacter* Interactor) const
{
	if (!CanInteract(Interactor))
	{
		return FText::GetEmpty();
	}

	if (SearchDuration > 0.f)
	{
		return FText::Format(NSLOCTEXT("Extraction", "SearchPrompt", "搜索 {0}"), ContainerDisplayName);
	}

	return FText::Format(NSLOCTEXT("Extraction", "LootPrompt", "拾取 {0}"), ContainerDisplayName);
}

bool ALootContainerActor::ServerExecuteInteract(ATPS_ShootCharacter* Interactor)
{
	if (!HasAuthority() || !CanInteract(Interactor))
	{
		return false;
	}

	ULootInventoryComponent* Inventory = Interactor->FindComponentByClass<ULootInventoryComponent>();
	if (!IsValid(Inventory))
	{
		return false;
	}

	// 支持 2D 网格部分拾取：装得下的入包，装不下的留在箱内，等玩家丢弃腾格后可再次拾取。
	TArray<FLootItemEntry> RemainingItems;
	const int32 TotalAdded = Inventory->AddLootItemsWithRemainder(LootContents, RemainingItems);
	if (TotalAdded <= 0)
	{
		return false;
	}

	LootContents = MoveTemp(RemainingItems);
	if (LootContents.IsEmpty())
	{
		bIsLooted = true;
		OnLootedStateChanged(true);
		ForceNetUpdate();
	}

	return true;
}

void ALootContainerActor::OnRep_IsLooted()
{
	OnLootedStateChanged(bIsLooted);
}
