// Fill out your copyright notice in the Description page of Project Settings.

/**
 * 实现约定：
 * - 组件开启默认复制（SetIsReplicatedByDefault(true)）以承载挂载在玩家角色上的 Server / Client 交互 RPC。
 * - 本地客户端仅负责 0.1s 采样提示与本地读条可视化；所有距离/状态校验、定时器到期执行与最终结果回执均由服务端权威完成。
 */

#include "Extraction/InteractionComponent.h"

#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Extraction/InteractableInterface.h"
#include "Extraction/TPS_ShootGameState.h"
#include "TPS_ShootCharacter.h"

UInteractionComponent::UInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	StartDetectTimer();
}

void UInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(InteractDetectTimerHandle);
		World->GetTimerManager().ClearTimer(ServerInteractTimerHandle);
	}

	CancelLocalInteraction();
	FocusedInteractable.Reset();
	ServerInteractingTarget.Reset();

	Super::EndPlay(EndPlayReason);
}

ATPS_ShootCharacter* UInteractionComponent::GetOwnerCharacter() const
{
	return Cast<ATPS_ShootCharacter>(GetOwner());
}

bool UInteractionComponent::IsOwnerLocallyControlled() const
{
	const ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	return IsValid(OwnerChar) && OwnerChar->IsLocallyControlled();
}

bool UInteractionComponent::IsOwnerAuthority() const
{
	const AActor* OwnerActor = GetOwner();
	return IsValid(OwnerActor) && OwnerActor->HasAuthority();
}

bool UInteractionComponent::CanOwnerInteractNow() const
{
	const ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	if (!IsValid(OwnerChar) || OwnerChar->IsDead())
	{
		return false;
	}

	if (const UWorld* World = GetWorld())
	{
		if (const ATPS_ShootGameState* GS = World->GetGameState<ATPS_ShootGameState>())
		{
			if (GS->IsMatchEnded())
			{
				return false;
			}
		}
	}

	return true;
}

FText UInteractionComponent::GetFocusedInteractPrompt() const
{
	const ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	AActor* TargetActor = FocusedInteractable.Get();
	if (!IsValid(OwnerChar) || !IsValid(TargetActor) || !CanOwnerInteractNow())
	{
		return FText::GetEmpty();
	}

	if (const IInteractableInterface* Interactable = Cast<IInteractableInterface>(TargetActor))
	{
		return Interactable->GetInteractPrompt(OwnerChar);
	}

	return FText::GetEmpty();
}

float UInteractionComponent::GetInteractProgress() const
{
	if (!bIsLocallyInteracting || LocalInteractDuration <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}

	if (const UWorld* World = GetWorld())
	{
		const float Elapsed = World->GetTimeSeconds() - LocalInteractStartTime;
		return FMath::Clamp(Elapsed / LocalInteractDuration, 0.f, 1.f);
	}

	return 0.f;
}

FText UInteractionComponent::GetHUDInteractPrompt(bool& bOutHold) const
{
	bOutHold = false;
	const ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	if (!IsValid(OwnerChar) || !CanOwnerInteractNow())
	{
		return FText::GetEmpty();
	}

	const AActor* Target = bIsLocallyInteracting ? LocalInteractingTarget.Get() : FocusedInteractable.Get();
	const IInteractableInterface* Interactable = IsValid(Target) ? Cast<IInteractableInterface>(Target) : nullptr;
	if (!Interactable && !bIsLocallyInteracting)
	{
		return FText::GetEmpty();
	}

	bOutHold = bIsLocallyInteracting || Interactable->GetInteractDuration() > KINDA_SMALL_NUMBER;
	const FText Prompt = Interactable ? Interactable->GetInteractPrompt(OwnerChar) : FText::GetEmpty();
	return Prompt.IsEmpty() && bIsLocallyInteracting
		? NSLOCTEXT("TPSExtractionHUD", "GenericInteract", "交互中")
		: Prompt;
}

float UInteractionComponent::GetHUDInteractSecondsRemaining() const
{
	return bIsLocallyInteracting ? LocalInteractDuration * (1.f - GetInteractProgress()) : 0.f;
}

void UInteractionComponent::StartDetectTimer()
{
	if (!IsOwnerLocallyControlled())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		if (!World->GetTimerManager().IsTimerActive(InteractDetectTimerHandle))
		{
			World->GetTimerManager().SetTimer(
				InteractDetectTimerHandle,
				this,
				&UInteractionComponent::RefreshFocusedInteractable,
				InteractDetectInterval,
				true);
		}
	}
}

void UInteractionComponent::RefreshFocusedInteractable()
{
	ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	if (!IsValid(OwnerChar) || !OwnerChar->IsLocallyControlled() || !CanOwnerInteractNow())
	{
		FocusedInteractable.Reset();
		CancelLocalInteraction();
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(OwnerChar);

	const FVector OwnerLocation = OwnerChar->GetActorLocation();
	World->OverlapMultiByObjectType(
		Overlaps,
		OwnerLocation,
		FQuat::Identity,
		FCollisionObjectQueryParams::AllObjects,
		FCollisionShape::MakeSphere(InteractDetectRadius),
		QueryParams);

	AActor* BestActor = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	TSet<AActor*> VisitedActors;

	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		if (!IsValid(Candidate) || VisitedActors.Contains(Candidate))
		{
			continue;
		}
		VisitedActors.Add(Candidate);

		const IInteractableInterface* Interactable = Cast<IInteractableInterface>(Candidate);
		if (!Interactable || !Interactable->CanInteract(OwnerChar))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(OwnerLocation, Candidate->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestActor = Candidate;
		}
	}

	FocusedInteractable = BestActor;

	// 本地读条期间若目标失效、已被他人开启或走出了交互距离，立即结束本地读条并通知服务端取消。
	if (bIsLocallyInteracting)
	{
		AActor* ActiveTarget = LocalInteractingTarget.Get();
		const IInteractableInterface* ActiveInteractable = IsValid(ActiveTarget)
			? Cast<IInteractableInterface>(ActiveTarget)
			: nullptr;

		if (!ActiveInteractable || !ActiveInteractable->CanInteract(OwnerChar))
		{
			CancelLocalInteraction();
			ServerCancelInteract();
		}
	}
}

void UInteractionComponent::StartInteract()
{
	ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	if (!IsValid(OwnerChar) || !OwnerChar->IsLocallyControlled() || !CanOwnerInteractNow())
	{
		return;
	}

	// 按下瞬间立刻刷新一次探测，消除 0.1s 采样间隔带来的手感延迟。
	RefreshFocusedInteractable();

	AActor* TargetActor = FocusedInteractable.Get();
	const IInteractableInterface* Interactable = IsValid(TargetActor)
		? Cast<IInteractableInterface>(TargetActor)
		: nullptr;

	if (!Interactable || !Interactable->CanInteract(OwnerChar))
	{
		return;
	}

	const float Duration = Interactable->GetInteractDuration();
	if (Duration > KINDA_SMALL_NUMBER)
	{
		if (const UWorld* World = GetWorld())
		{
			bIsLocallyInteracting = true;
			LocalInteractingTarget = TargetActor;
			LocalInteractStartTime = World->GetTimeSeconds();
			LocalInteractDuration = Duration;
		}
	}

	ServerStartInteract(TargetActor);
}

void UInteractionComponent::StopInteract()
{
	if (!IsOwnerLocallyControlled())
	{
		return;
	}

	if (bIsLocallyInteracting)
	{
		CancelLocalInteraction();
		ServerCancelInteract();
	}
}

void UInteractionComponent::CancelLocalInteraction()
{
	bIsLocallyInteracting = false;
	LocalInteractingTarget.Reset();
	LocalInteractStartTime = 0.f;
	LocalInteractDuration = 0.f;
}

void UInteractionComponent::CancelAllInteractions()
{
	CancelLocalInteraction();
	FocusedInteractable.Reset();
	ServerInteractingTarget.Reset();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ServerInteractTimerHandle);
	}
}

void UInteractionComponent::ServerStartInteract_Implementation(AActor* TargetActor)
{
	ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	if (!CanOwnerInteractNow() || !IsValid(TargetActor))
	{
		ClientNotifyInteractEnded(TargetActor, false);
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ServerInteractTimerHandle);
	}
	ServerInteractingTarget.Reset();

	IInteractableInterface* Interactable = Cast<IInteractableInterface>(TargetActor);
	if (!Interactable || !Interactable->CanInteract(OwnerChar))
	{
		ClientNotifyInteractEnded(TargetActor, false);
		return;
	}

	const float Duration = Interactable->GetInteractDuration();
	if (Duration <= KINDA_SMALL_NUMBER)
	{
		const bool bSucceeded = Interactable->ServerExecuteInteract(OwnerChar);
		ClientNotifyInteractEnded(TargetActor, bSucceeded);
		return;
	}

	ServerInteractingTarget = TargetActor;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			ServerInteractTimerHandle,
			this,
			&UInteractionComponent::HandleServerInteractComplete,
			Duration,
			false);
	}
}

void UInteractionComponent::ServerCancelInteract_Implementation()
{
	AActor* CancelledTarget = ServerInteractingTarget.Get();
	ServerInteractingTarget.Reset();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ServerInteractTimerHandle);
	}

	if (IsValid(CancelledTarget))
	{
		ClientNotifyInteractEnded(CancelledTarget, false);
	}
}

void UInteractionComponent::ClientNotifyInteractEnded_Implementation(AActor* TargetActor, bool bSucceeded)
{
	if (!bSucceeded || LocalInteractingTarget.Get() == TargetActor)
	{
		CancelLocalInteraction();
	}

	OnInteractResult.Broadcast(TargetActor, bSucceeded);
}

void UInteractionComponent::HandleServerInteractComplete()
{
	AActor* TargetActor = ServerInteractingTarget.Get();
	ServerInteractingTarget.Reset();

	ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	if (!IsOwnerAuthority() || !CanOwnerInteractNow() || !IsValid(TargetActor))
	{
		ClientNotifyInteractEnded(TargetActor, false);
		return;
	}

	// 读条结束时二次权威校验：防止读条期间跑出距离、死亡或被队友抢先开启。
	bool bSucceeded = false;
	if (IInteractableInterface* Interactable = Cast<IInteractableInterface>(TargetActor))
	{
		if (Interactable->CanInteract(OwnerChar))
		{
			bSucceeded = Interactable->ServerExecuteInteract(OwnerChar);
		}
	}

	ClientNotifyInteractEnded(TargetActor, bSucceeded);
}
