// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 实现约定：
 * - 输入及相机表现只在本地控制角色上处理；影响装备、生命和战斗的状态由权威端管理。
 * - 本地瞄准表现与服务端复制状态分离，属性复制和权威端直接设置都需要对本地观察者提供通知。
 * - 死亡时清理角色行为，并通过蓝图恢复非复制的表现组件与播放死亡表现。
 */

#include "TPS_ShootCharacter.h"
#include "Engine/LocalPlayer.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "TPS_Shoot.h"
#include "TPSWeapon/WeaponBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Combat/CombatComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Health/HealthComponent.h"
#include "Effect/HitFeedbackComponent.h"
#include "Extraction/InteractionComponent.h"
#include "Extraction/LootInventoryComponent.h"
#include "Extraction/TPS_ShootGameState.h"
#include "TPS_ShootGameMode.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"


ATPS_ShootCharacter::ATPS_ShootCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);

	bUseControllerRotationPitch = false;//上抬下俯
	bUseControllerRotationRoll = false;//左右倾斜
	bUseControllerRotationYaw = true;//左右转向
	// 身体朝向由控制器决定
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = false;

	// Note: For faster iteration times these variables, and many more, can be tweaked in the Character Blueprint
	// instead of recompiling to adjust them
	GetCharacterMovement()->JumpZVelocity = 500.f;
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->MaxWalkSpeed = 500.f;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	// Create a camera boom (pulls in towards the player if there is a collision)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->bUsePawnControlRotation = true;

	// 配置肩部视角
	CameraBoom->TargetArmLength = 400.f;
	CameraBoom->SocketOffset = FVector(0.f, 20.f, 46.f);
	CameraBoom->bEnableCameraLag = false;
	
	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
	
	FollowCamera->bUsePawnControlRotation = false;
	FollowCamera->FieldOfView = 85.f;
	
	CombatComponent = CreateDefaultSubobject<UCombatComponent>(TEXT("CombatComponent"));
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
	HitFeedbackComponent = CreateDefaultSubobject<UHitFeedbackComponent>(TEXT("HitFeedbackComponent"));
	LootInventoryComponent = CreateDefaultSubobject<ULootInventoryComponent>(TEXT("LootInventoryComponent"));
	InteractionComponent = CreateDefaultSubobject<UInteractionComponent>(TEXT("InteractionComponent"));
}

void ATPS_ShootCharacter::BeginPlay()
{
	Super::BeginPlay();
	NormalArmLength = CameraBoom->TargetArmLength;
	NormalFOV = FollowCamera->FieldOfView;
	NormalWalkSpeed = GetCharacterMovement()->MaxWalkSpeed;
	bAimSettingsInitialized = true;
	ApplyAimingState();
	
	if (HasAuthority())
	{
		// Server-side muzzle transforms must stay current even when off screen.
		GetMesh()->VisibilityBasedAnimTickOption =EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		InitializeDefaultWeapon();
	}

	
	if (HasAuthority() && IsValid(EquippedWeapon))
	{
		const FName SocketName = EquippedWeapon->GetHandSocketName();

		if (SocketName.IsNone() || !GetMesh()->DoesSocketExist(SocketName))
		{
			UE_LOG(LogTPS_Shoot, Warning, TEXT("当前武器的持枪 Socket 不存在：%s"),
				*SocketName.ToString());
		}
	}

	if (IsValid(HealthComponent))
	{
		HealthComponent->OnDeath.AddUniqueDynamic(this, &ATPS_ShootCharacter::HandleDeath);

		// Initial replication may have arrived before the delegate was bound.
		if (IsDead())
		{
			HandleDeath();
		}
	}

	if (IsValid(InteractionComponent))
	{
		InteractionComponent->StartDetectTimer();
	}
}

void ATPS_ShootCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();

	// 联机客户端 Controller 同步可能晚于 BeginPlay，在 PawnClientRestart 兜底启动本地交互探测。
	if (IsValid(InteractionComponent))
	{
		InteractionComponent->StartDetectTimer();
	}
}

bool ATPS_ShootCharacter::IsDead() const
{
	return IsValid(HealthComponent) && HealthComponent->GetIsDead();
}

bool ATPS_ShootCharacter::ShouldPlayReloadAnimation() const
{
	return !IsDead() && IsValid(EquippedWeapon) && EquippedWeapon->IsReloading();
}

void ATPS_ShootCharacter::HandleDeath()
{
	if (bDeathHandled)
	{
		return;
	}

	bDeathHandled = true;
	if (IsValid(InteractionComponent))
	{
		InteractionComponent->CancelAllInteractions();
	}
	OnCrosshairReset.Broadcast();

	if (IsValid(CombatComponent))
	{
		CombatComponent->StopFire();
		CombatComponent->CancelWeaponSwitch();
	}

	// Keep the existing reload cancellation; only the server changes weapon state.
	if (HasAuthority() && IsValid(EquippedWeapon))
	{
		EquippedWeapon->CancelReload();
	}

	bIsAiming = false;
	ApplyAimingState();

	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();

	if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
	{
		AnimInstance->StopAllMontages(0.1f);
	}

	// Each machine restores its own non-replicated magazine components.
	OnDeathPresentation();

	if (HasAuthority())
	{
		if (UWorld* World = GetWorld())
		{
			if (ATPS_ShootGameMode* GM = World->GetAuthGameMode<ATPS_ShootGameMode>())
			{
				GM->HandlePlayerDied(this);
			}
		}
	}
}

void ATPS_ShootCharacter::OnRep_EquippedWeapon()
{
	if (IsValid(CombatComponent))
	{
		CombatComponent->StopFire();
	}

	OnEquippedWeaponChanged.Broadcast(EquippedWeapon.Get());

	// Weapon replication can arrive after the health component's death notification.
	if (IsDead())
	{
		RestoreReloadVisualsOnDeath();
	}
}


void ATPS_ShootCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATPS_ShootCharacter, EquippedWeapon);
	DOREPLIFETIME(ATPS_ShootCharacter, bIsAiming);
}

void ATPS_ShootCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent)) {
		
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ATPS_ShootCharacter::Move);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &ATPS_ShootCharacter::Look);

		// Looking
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &ATPS_ShootCharacter::Look);
		
		// Fire
		EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Started, this, &ATPS_ShootCharacter::Fire);
		EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Completed, this, &ATPS_ShootCharacter::FireReleased);
		EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Canceled, this, &ATPS_ShootCharacter::FireReleased);
		
		// Reload
		EnhancedInputComponent->BindAction(ReloadAction, ETriggerEvent::Started, this, &ATPS_ShootCharacter::Reload);
		
		if (EquipPrimaryAction)
		{
			EnhancedInputComponent->BindAction(
				EquipPrimaryAction,
				ETriggerEvent::Started,
				this,
				&ATPS_ShootCharacter::EquipPrimary
			);
		}

		if (EquipSecondaryAction)
		{
			EnhancedInputComponent->BindAction(
				EquipSecondaryAction,
				ETriggerEvent::Started,
				this,
				&ATPS_ShootCharacter::EquipSecondary
			);
		}
		
		if (AimAction)
		{
			EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Started, this, &ATPS_ShootCharacter::StartAiming);
			EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Completed, this, &ATPS_ShootCharacter::StopAiming);
			EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Canceled, this, &ATPS_ShootCharacter::StopAiming);
		}

		if (InteractAction)
		{
			EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Started, this, &ATPS_ShootCharacter::StartInteract);
			EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Completed, this, &ATPS_ShootCharacter::StopInteract);
			EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Canceled, this, &ATPS_ShootCharacter::StopInteract);
		}
	}
	else
	{
		UE_LOG(LogTPS_Shoot, Error, TEXT("'%s' Failed to find an Enhanced Input component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}

void ATPS_ShootCharacter::Move(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D MovementVector = Value.Get<FVector2D>();

	// route the input
	DoMove(MovementVector.X, MovementVector.Y);
}

void ATPS_ShootCharacter::Look(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	// route the input
	DoLook(LookAxisVector.X, LookAxisVector.Y);
}

void ATPS_ShootCharacter::Fire(const FInputActionValue& Value)
{
	if (!IsLocallyControlled() || !IsValid(CombatComponent) || IsDead() || IsMatchEnded())
	{
		return;
	}

	CombatComponent->StartFire();
}

void ATPS_ShootCharacter::FireReleased(const FInputActionValue& Value)
{
	if (!IsLocallyControlled() || !IsValid(CombatComponent))
	{
		return;
	}

	CombatComponent->StopFire();
}


void ATPS_ShootCharacter::StartAiming()
{
	SetAiming(true);
}

void ATPS_ShootCharacter::StopAiming()
{
	SetAiming(false);
}

void ATPS_ShootCharacter::SetAiming(bool bNewAiming)
{
	if (!IsLocallyControlled() || (bNewAiming && IsDead()))
	{
		return;
	}

	// Apply locally for responsive input; the server owns the replicated state.
	bIsAiming = bNewAiming;
	ApplyAimingState();
	if (!HasAuthority())
	{
		ServerSetAiming(bNewAiming);
	}
}

void ATPS_ShootCharacter::ServerSetAiming_Implementation(bool bNewAiming)
{
	bIsAiming = bNewAiming && !IsDead();
	ApplyAimingState();
}

void ATPS_ShootCharacter::OnRep_IsAiming()
{
	ApplyAimingState();
}

void ATPS_ShootCharacter::ApplyAimingState()
{
	// A late aiming update must not re-enable aiming after death.
	if (IsDead())
	{
		bIsAiming = false;
	}

	if (!bAimSettingsInitialized)
	{
		return;
	}

	GetCharacterMovement()->MaxWalkSpeed = bIsAiming ? AimWalkSpeed : NormalWalkSpeed;
	if (IsLocallyControlled())
	{
		bCameraTransitioning = true;
	}
}

void ATPS_ShootCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	
	if (!IsLocallyControlled() || !bCameraTransitioning)
	{
		return;
	}
	
	const float TargetArm =bIsAiming ? AimArmLength : NormalArmLength;

	const float TargetFOV =bIsAiming ? AimFOV : NormalFOV;
	
	const bool bArmFinished = FMath::IsNearlyEqual(
	CameraBoom->TargetArmLength, TargetArm, 0.1f);

	const bool bFOVFinished = FMath::IsNearlyEqual(
		FollowCamera->FieldOfView, TargetFOV, 0.01f);

	if (bArmFinished && bFOVFinished)
	{
		CameraBoom->TargetArmLength = TargetArm;
		FollowCamera->SetFieldOfView(TargetFOV);

		bCameraTransitioning = false;
	}else
	{
		CameraBoom->TargetArmLength = FMath::FInterpTo(
			CameraBoom->TargetArmLength,
			TargetArm,
			DeltaSeconds,
			AimSpeed
		);

		FollowCamera->SetFieldOfView(FMath::FInterpTo(
			FollowCamera->FieldOfView,
			TargetFOV,
			DeltaSeconds,
			AimSpeed
		));
	}
	
}

void ATPS_ShootCharacter::ServerReload_Implementation()
{
	if (IsDead() || IsMatchEnded())
	{
		return;
	}

	if (IsValid(CombatComponent))
	{
		CombatComponent->Reload();
	}
}

FVector ATPS_ShootCharacter::GetAimPoint() const
{
	if (!IsValid(EquippedWeapon))
	{
		return GetPawnViewLocation();
	}

	const FVector Start = FollowCamera->GetComponentLocation();
	FVector End=Start+FollowCamera->GetForwardVector()*EquippedWeapon->GetTraceDistance();
	
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(EquippedWeapon);
	
	FHitResult Hit;
	bool bHit=GetWorld()->LineTraceSingleByChannel(
		Hit,
		Start,
		End,
		ECollisionChannel::ECC_Visibility,
		Params
		);
	
	return bHit ? Hit.ImpactPoint : End;
}

void ATPS_ShootCharacter::DoMove(float Right, float Forward)
{
	if (GetController() != nullptr)
	{
		// find out which way is forward
		const FRotator Rotation = GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// get forward vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		// get right vector 
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		// add movement 
		AddMovementInput(ForwardDirection, Forward);
		AddMovementInput(RightDirection, Right);
	}
}

void ATPS_ShootCharacter::DoLook(float Yaw, float Pitch)
{
	if (GetController())
	{
		const float Multiplier =
			bIsAiming ? AimLookMultiplier : 1.f;

		AddControllerYawInput(Yaw * Multiplier);
		AddControllerPitchInput(Pitch * Multiplier);
	}
}

void ATPS_ShootCharacter::Reload(const FInputActionValue& Value)
{
	if (!IsLocallyControlled() ||
		IsDead() ||
		IsMatchEnded() ||
		!IsValid(CombatComponent) ||
		!IsValid(EquippedWeapon))
	{
		return;
	}

	CombatComponent->StopFire();
	ServerReload();
}

void ATPS_ShootCharacter::InitializeDefaultWeapon()
{
	if (!DefaultWeaponClass)
	{
		UE_LOG(LogTPS_Shoot, Warning, TEXT("未设置默认武器类"));
		return;
	}
	
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.Instigator = this;
	
	AWeaponBase* DefaultWeapon = GetWorld()->SpawnActor<AWeaponBase>(
		DefaultWeaponClass,
		GetActorTransform(), 
		SpawnParams
		);
	
	if (IsValid(DefaultWeapon))
	{
		SetEquippedWeapon(DefaultWeapon);
		EquippedWeapon->AttachToComponent(
		GetMesh(),
		FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		EquippedWeapon->GetHandSocketName()
		);
		
		if (IsValid(CombatComponent))
		{
			CombatComponent->RegisterInitialWeapon(EquippedWeapon.Get());
			
			if (SecondaryWeaponClass)
			{
				AWeaponBase* SecondaryWeapon = GetWorld()->SpawnActor<AWeaponBase>(
					SecondaryWeaponClass,
					GetActorTransform(),
					SpawnParams
				);

				if (IsValid(SecondaryWeapon))
				{
					// 暂时先挂在持枪插槽上，但隐藏备用武器。
					SecondaryWeapon->AttachToComponent(
						GetMesh(),
						FAttachmentTransformRules::SnapToTargetNotIncludingScale,
						SecondaryWeapon->GetHandSocketName()
						);

					SecondaryWeapon->SetActorHiddenInGame(true);

					// 默认武器已成功登记时，备用武器会位于槽位 1。
					CombatComponent->RegisterInitialWeapon(SecondaryWeapon);
				}
			}
		}
	}
}

void ATPS_ShootCharacter::DoJumpStart()
{
	// signal the character to jump
	Jump();
}

void ATPS_ShootCharacter::DoJumpEnd()
{
	// signal the character to stop jumping
	StopJumping();
}

void ATPS_ShootCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	OnEquippedWeaponChanged.Broadcast(nullptr);
	Super::EndPlay(EndPlayReason);
}

void ATPS_ShootCharacter::SetEquippedWeapon(AWeaponBase* NewWeapon)
{
	if (!HasAuthority() || !IsValid(NewWeapon))
	{
		return;
	}

	EquippedWeapon = NewWeapon;
	
	// Authority does not receive OnRep; notify local observers here as well.
	OnEquippedWeaponChanged.Broadcast(EquippedWeapon.Get());
}

void ATPS_ShootCharacter::ApplyRecoil(float PitchAmount, float YawRange) const
{
	if (!IsLocallyControlled())
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!IsValid(PC) || !IsValid(PC->PlayerCameraManager))
	{
		return;
	}
	
	FRotator Rotation = PC->GetControlRotation();

	Rotation.Pitch = FMath::ClampAngle(
		Rotation.Pitch + PitchAmount,
		PC->PlayerCameraManager->ViewPitchMin,
		PC->PlayerCameraManager->ViewPitchMax
	);

	Rotation.Yaw = FRotator::NormalizeAxis(
		Rotation.Yaw + FMath::FRandRange(-YawRange, YawRange)
	);

	PC->SetControlRotation(Rotation);
}


void ATPS_ShootCharacter::EquipPrimary(const FInputActionValue& Value)
{
	if (!IsLocallyControlled() || IsDead() || IsMatchEnded() || !IsValid(CombatComponent))
	{
		return;
	}

	CombatComponent->StopFire();
	ServerSwitchWeapon(0);
}

void ATPS_ShootCharacter::EquipSecondary(const FInputActionValue& Value)
{
	if (!IsLocallyControlled() || IsDead() || IsMatchEnded() || !IsValid(CombatComponent))
	{
		return;
	}

	CombatComponent->StopFire();
	ServerSwitchWeapon(1);
}

void ATPS_ShootCharacter::ServerSwitchWeapon_Implementation(int32 SlotIndex)
{
	if (IsDead() || IsMatchEnded() || !IsValid(CombatComponent))
	{
		return;
	}

	CombatComponent->StopFire();
	CombatComponent->SwitchWeapon(SlotIndex);
}

void ATPS_ShootCharacter::NotifyCrosshairShot(float SpreadPerShot, float MaximumSpread, float RecoverySpeed)
{
	if (IsLocallyControlled() && !IsDead())
	{
		OnCrosshairShot.Broadcast(SpreadPerShot, MaximumSpread, RecoverySpeed);
	}
}


FText ATPS_ShootCharacter::GetFocusedInteractPrompt() const
{
	return IsValid(InteractionComponent) ? InteractionComponent->GetFocusedInteractPrompt() : FText::GetEmpty();
}

bool ATPS_ShootCharacter::HasFocusedInteractable() const
{
	return IsValid(InteractionComponent) && InteractionComponent->HasFocusedInteractable();
}

bool ATPS_ShootCharacter::IsInteracting() const
{
	return IsValid(InteractionComponent) && InteractionComponent->IsInteracting();
}

float ATPS_ShootCharacter::GetInteractProgress() const
{
	return IsValid(InteractionComponent) ? InteractionComponent->GetInteractProgress() : 0.f;
}

void ATPS_ShootCharacter::StartInteract()
{
	if (IsValid(InteractionComponent))
	{
		InteractionComponent->StartInteract();
	}
}

void ATPS_ShootCharacter::StopInteract()
{
	if (IsValid(InteractionComponent))
	{
		InteractionComponent->StopInteract();
	}
}

void ATPS_ShootCharacter::HandleMatchEnded()
{
	if (!HasAuthority())
	{
		return;
	}

	StopActionsForMatchEnd();

	if (IsValid(EquippedWeapon))
	{
		EquippedWeapon->CancelReload();
	}

	ClientHandleMatchEnded();
}

void ATPS_ShootCharacter::ClientHandleMatchEnded_Implementation()
{
	StopActionsForMatchEnd();
}

bool ATPS_ShootCharacter::IsMatchEnded() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const ATPS_ShootGameState* GS = World->GetGameState<ATPS_ShootGameState>())
		{
			return GS->IsMatchEnded();
		}
	}
	return false;
}

void ATPS_ShootCharacter::StopActionsForMatchEnd()
{
	if (IsValid(InteractionComponent))
	{
		InteractionComponent->CancelAllInteractions();
	}
	OnCrosshairReset.Broadcast();

	if (IsValid(CombatComponent))
	{
		CombatComponent->StopFire();
		CombatComponent->CancelWeaponSwitch();
	}

	bIsAiming = false;
	ApplyAimingState();

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->DisableMovement();
	}
}
