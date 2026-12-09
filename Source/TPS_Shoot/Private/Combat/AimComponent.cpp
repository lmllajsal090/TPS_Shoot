// Fill out your copyright notice in the Description page of Project Settings.

/**
 * 实现约定：
 * - 组件开启默认复制（SetIsReplicatedByDefault(true)）以承载 bIsAiming 复制与 ServerSetAiming RPC。
 * - 组件默认关闭 Tick，仅在本地控制角色发生开/关镜镜头过渡时按需开启，插值到位后立即关闭，保证常态零每帧开销。
 */

#include "Combat/AimComponent.h"

#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "Extraction/TPS_ShootGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Net/UnrealNetwork.h"
#include "TPSWeapon/WeaponBase.h"
#include "TPS_ShootCharacter.h"

UAimComponent::UAimComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

void UAimComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UAimComponent, bIsAiming);
}

void UAimComponent::BeginPlay()
{
	Super::BeginPlay();

	if (ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter(); IsValid(OwnerChar))
	{
		if (const USpringArmComponent* CameraBoom = OwnerChar->GetCameraBoom())
		{
			NormalArmLength = CameraBoom->TargetArmLength;
		}
		if (const UCameraComponent* FollowCamera = OwnerChar->GetFollowCamera())
		{
			NormalFOV = FollowCamera->FieldOfView;
		}
		if (const UCharacterMovementComponent* MoveComp = OwnerChar->GetCharacterMovement())
		{
			NormalWalkSpeed = MoveComp->MaxWalkSpeed;
		}

		bAimSettingsInitialized = true;
		bIsAiming = bIsAiming && CanAimNow(*OwnerChar);
		ApplyAimingState(*OwnerChar);
	}
}

ATPS_ShootCharacter* UAimComponent::GetOwnerCharacter() const
{
	return Cast<ATPS_ShootCharacter>(GetOwner());
}

bool UAimComponent::CanAimNow(const ATPS_ShootCharacter& OwnerChar) const
{
	if (OwnerChar.IsDead())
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

void UAimComponent::StartAiming()
{
	SetAiming(true);
}

void UAimComponent::StopAiming()
{
	SetAiming(false);
}

void UAimComponent::ForceStopAiming()
{
	bIsAiming = false;
	if (ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter(); IsValid(OwnerChar))
	{
		ApplyAimingState(*OwnerChar);
	}
}

void UAimComponent::SetAiming(bool bNewAiming)
{
	ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	if (!IsValid(OwnerChar) || !OwnerChar->IsLocallyControlled())
	{
		return;
	}

	if (bNewAiming && !CanAimNow(*OwnerChar))
	{
		return;
	}

	if (bIsAiming == bNewAiming)
	{
		return;
	}

	// 本地先应用开镜表现保证手感想应，再同步给权威服务端。
	bIsAiming = bNewAiming;
	ApplyAimingState(*OwnerChar);

	if (!OwnerChar->HasAuthority())
	{
		ServerSetAiming(bNewAiming);
	}
}

void UAimComponent::ServerSetAiming_Implementation(bool bNewAiming)
{
	ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	if (!IsValid(OwnerChar))
	{
		bIsAiming = false;
		return;
	}

	bIsAiming = bNewAiming && CanAimNow(*OwnerChar);
	ApplyAimingState(*OwnerChar);
}

void UAimComponent::OnRep_IsAiming()
{
	if (ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter(); IsValid(OwnerChar))
	{
		// 延迟到达的网络同步不得在死亡或局终后重新开启瞄准。
		bIsAiming = bIsAiming && CanAimNow(*OwnerChar);
		ApplyAimingState(*OwnerChar);
	}
}

void UAimComponent::ApplyAimingState(ATPS_ShootCharacter& OwnerChar)
{
	if (!bAimSettingsInitialized)
	{
		return;
	}

	if (UCharacterMovementComponent* MoveComp = OwnerChar.GetCharacterMovement())
	{
		MoveComp->MaxWalkSpeed = bIsAiming ? AimWalkSpeed : NormalWalkSpeed;
	}

	OnAimStateChanged.Broadcast(bIsAiming);

	// 仅在本地控制角色且当前镜头尚未到达目标值时按需开启 Tick。
	if (OwnerChar.IsLocallyControlled())
	{
		const USpringArmComponent* CameraBoom = OwnerChar.GetCameraBoom();
		const UCameraComponent* FollowCamera = OwnerChar.GetFollowCamera();
		const float TargetArm = bIsAiming ? AimArmLength : NormalArmLength;
		const float TargetFOV = bIsAiming ? AimFOV : NormalFOV;

		const bool bNeedsTransition =
			(IsValid(CameraBoom) && !FMath::IsNearlyEqual(CameraBoom->TargetArmLength, TargetArm, 0.1f)) ||
			(IsValid(FollowCamera) && !FMath::IsNearlyEqual(FollowCamera->FieldOfView, TargetFOV, 0.01f));

		SetComponentTickEnabled(bNeedsTransition);
	}
}

void UAimComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	if (!IsValid(OwnerChar) || !OwnerChar->IsLocallyControlled())
	{
		SetComponentTickEnabled(false);
		return;
	}

	USpringArmComponent* CameraBoom = OwnerChar->GetCameraBoom();
	UCameraComponent* FollowCamera = OwnerChar->GetFollowCamera();
	if (!IsValid(CameraBoom) || !IsValid(FollowCamera))
	{
		SetComponentTickEnabled(false);
		return;
	}

	const float TargetArm = bIsAiming ? AimArmLength : NormalArmLength;
	const float TargetFOV = bIsAiming ? AimFOV : NormalFOV;

	const bool bArmFinished = FMath::IsNearlyEqual(CameraBoom->TargetArmLength, TargetArm, 0.1f);
	const bool bFOVFinished = FMath::IsNearlyEqual(FollowCamera->FieldOfView, TargetFOV, 0.01f);

	if (bArmFinished && bFOVFinished)
	{
		CameraBoom->TargetArmLength = TargetArm;
		FollowCamera->SetFieldOfView(TargetFOV);
		SetComponentTickEnabled(false);
		return;
	}

	CameraBoom->TargetArmLength = FMath::FInterpTo(
		CameraBoom->TargetArmLength,
		TargetArm,
		DeltaTime,
		AimSpeed);

	FollowCamera->SetFieldOfView(FMath::FInterpTo(
		FollowCamera->FieldOfView,
		TargetFOV,
		DeltaTime,
		AimSpeed));
}

FVector UAimComponent::GetAimPoint() const
{
	const ATPS_ShootCharacter* OwnerChar = GetOwnerCharacter();
	if (!IsValid(OwnerChar))
	{
		return FVector::ZeroVector;
	}

	const AWeaponBase* EquippedWeapon = OwnerChar->EquippedWeapon;
	const UCameraComponent* FollowCamera = OwnerChar->GetFollowCamera();
	const UWorld* World = GetWorld();

	if (!IsValid(EquippedWeapon) || !IsValid(FollowCamera) || !World)
	{
		return OwnerChar->GetPawnViewLocation();
	}

	const FVector Start = FollowCamera->GetComponentLocation();
	const FVector End = Start + FollowCamera->GetForwardVector() * EquippedWeapon->GetTraceDistance();

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(OwnerChar);
	Params.AddIgnoredActor(EquippedWeapon);

	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(
		Hit,
		Start,
		End,
		ECollisionChannel::ECC_Visibility,
		Params);

	return bHit ? Hit.ImpactPoint : End;
}
