// Fill out your copyright notice in the Description page of Project Settings.

#include "Extraction/AetherCoreActor.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Extraction/LootInventoryComponent.h"
#include "Extraction/LootItemDataAsset.h"
#include "Net/UnrealNetwork.h"
#include "TPS_Shoot.h"
#include "TPS_ShootGameMode.h"

AAetherCoreActor::AAetherCoreActor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	// 持有人阵亡/断线时会在新坐标贴地掉落，必须开启位移复制让客户端同步新位置。
	SetReplicateMovement(true);

	InteractionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractionSphere"));
	SetRootComponent(InteractionSphere);
	InteractionSphere->SetSphereRadius(MaxInteractDistance);
	InteractionSphere->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	InteractionSphere->SetGenerateOverlapEvents(true);

	CoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoreMesh"));
	CoreMesh->SetupAttachment(InteractionSphere);
	CoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AAetherCoreActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AAetherCoreActor, Carrier);
}

bool AAetherCoreActor::CanInteract(const ATPS_ShootCharacter* Interactor) const
{
	if (IsValid(Carrier) || !IsValid(Interactor) || Interactor->IsDead())
	{
		return false;
	}

	const float DistSq = FVector::DistSquared(Interactor->GetActorLocation(), GetActorLocation());
	return DistSq <= FMath::Square(MaxInteractDistance);
}

FText AAetherCoreActor::GetInteractPrompt(const ATPS_ShootCharacter* Interactor) const
{
	if (!CanInteract(Interactor))
	{
		return FText::GetEmpty();
	}

	return NSLOCTEXT("Extraction", "PickupAetherCorePrompt", "夺取 以太之心");
}

bool AAetherCoreActor::ServerExecuteInteract(ATPS_ShootCharacter* Interactor)
{
	return TryPickUp(Interactor);
}

bool AAetherCoreActor::TryPickUp(ATPS_ShootCharacter* Picker)
{
	// 服务端单线程原子校验：先验证配置与目标背包全部就绪，再提交 Carrier 防止配置缺失导致状态损坏。
	if (!HasAuthority() || IsValid(Carrier) || !CanInteract(Picker))
	{
		return false;
	}

	if (!IsValid(AetherCoreItemData))
	{
		UE_LOG(LogTPS_Shoot, Error, TEXT("AAetherCoreActor::TryPickUp 失败：未配置 AetherCoreItemData（%s）"), *GetNameSafe(this));
		return false;
	}

	ULootInventoryComponent* Inventory = Picker->FindComponentByClass<ULootInventoryComponent>();
	if (!IsValid(Inventory))
	{
		UE_LOG(LogTPS_Shoot, Error, TEXT("AAetherCoreActor::TryPickUp 失败：拾取者缺少 ULootInventoryComponent（%s）"), *GetNameSafe(Picker));
		return false;
	}

	// 先尝试塞进玩家 2D 网格背包；若网格空间不足则自动触发 OnInventoryFull 提示并拒绝拾取，绝不隐藏水晶或误拉警报。
	if (!Inventory->AddLootItem(AetherCoreItemData, 1))
	{
		return false;
	}

	Carrier = Picker;

	ApplyCarrierVisualState();
	ForceNetUpdate();

	if (UWorld* World = GetWorld())
	{
		if (ATPS_ShootGameMode* GM = World->GetAuthGameMode<ATPS_ShootGameMode>())
		{
			GM->HandleAetherCorePickedUp(this, Picker);
		}
	}

	return true;
}

void AAetherCoreActor::DropAtLocation(const FVector& OriginLocation)
{
	if (!HasAuthority())
	{
		return;
	}

	ATPS_ShootCharacter* PreviousCarrier = Carrier;
	if (IsValid(PreviousCarrier))
	{
		if (ULootInventoryComponent* Inventory = PreviousCarrier->FindComponentByClass<ULootInventoryComponent>())
		{
			Inventory->RemoveAetherCoreItem();
		}
	}

	Carrier = nullptr;

	FVector FinalLocation = OriginLocation;
	if (UWorld* World = GetWorld())
	{
		const FVector TraceStart = OriginLocation + FVector(0.f, 0.f, 50.f);
		const FVector TraceEnd = OriginLocation - FVector(0.f, 0.f, 500.f);

		FCollisionQueryParams QueryParams;
		QueryParams.AddIgnoredActor(this);
		if (IsValid(PreviousCarrier))
		{
			QueryParams.AddIgnoredActor(PreviousCarrier);
		}

		FHitResult HitResult;
		if (World->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, ECC_Visibility, QueryParams))
		{
			FinalLocation = HitResult.ImpactPoint + FVector(0.f, 0.f, DropGroundOffset);
		}
	}

	SetActorLocation(FinalLocation);
	ApplyCarrierVisualState();
	ForceNetUpdate();
}

void AAetherCoreActor::OnRep_Carrier()
{
	ApplyCarrierVisualState();
}

void AAetherCoreActor::ApplyCarrierVisualState()
{
	const bool bCarried = IsValid(Carrier);
	SetActorHiddenInGame(bCarried);
	SetActorEnableCollision(!bCarried);
	OnCarrierStateChanged(bCarried);
}
