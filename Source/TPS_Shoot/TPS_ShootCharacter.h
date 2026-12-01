// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 职责：玩家角色总载体，负责移动、EnhancedInput 按键绑定、肩部相机/ADS 表现、组件装配与交互/死亡上报入口。
 *
 * 主要功能：
 * - 装配并串联 CombatComponent、HealthComponent、HitFeedbackComponent、LootInventoryComponent 等核心组件。
 * - 将本地输入路由到移动、瞄准、射击/切枪/换弹（CombatComponent）与按 E 搜刮交互（IInteractableInterface）。
 * - 本地客户端每 0.1s 球形探测最近可交互目标并维护按住 E 的服务端权威读条 RPC；死亡时做本地清理并由服务端上报 ATPS_ShootGameMode。
 *
 * 职责边界：连发射频与切枪流程归 CombatComponent，单把武器弹药归 WeaponBase，背包存储归 LootInventoryComponent，
 * 具体开箱/抢大金逻辑下沉给各 IInteractableInterface 实现类，对局裁决归 GameMode，不负责具体 HUD 排版或伤害数值结算。
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "TPS_ShootCharacter.generated.h"

class UCombatComponent;
class USpringArmComponent;
class UCameraComponent;
class UInputAction;
class AWeaponBase;
struct FInputActionValue;
class UHealthComponent;
class UHitFeedbackComponent;
class ULootInventoryComponent;
class UAnimMontage;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

DECLARE_MULTICAST_DELEGATE_OneParam(FOnEquippedWeaponChanged, AWeaponBase*);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnCrosshairShot, float, float, float);
DECLARE_MULTICAST_DELEGATE(FOnCrosshairReset);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnInteractResult, AActor*, TargetActor, bool, bSucceeded);

/**
 *  A simple player-controllable third person character
 *  Implements a controllable orbiting camera
 */
UCLASS(abstract)
class ATPS_ShootCharacter : public ACharacter
{
	GENERATED_BODY()

	
public:
	/** Constructor */
	ATPS_ShootCharacter();	

	FVector GetAimPoint() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const;

	UFUNCTION(BlueprintPure, Category = "HitFeedback")
	UHitFeedbackComponent* GetHitFeedbackComponent() const { return HitFeedbackComponent; }

	UFUNCTION(BlueprintPure, Category = "Loot")
	ULootInventoryComponent* GetLootInventoryComponent() const { return LootInventoryComponent; }

	/** 当前准星/身边可交互目标的 HUD 提示文案（无目标时返回空文本） */
	UFUNCTION(BlueprintPure, Category = "Extraction|Interact")
	FText GetFocusedInteractPrompt() const;

	UFUNCTION(BlueprintPure, Category = "Extraction|Interact")
	bool HasFocusedInteractable() const { return FocusedInteractable.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "Extraction|Interact")
	bool IsInteracting() const { return bIsLocallyInteracting; }

	/** 当前交互读条进度（0.0 ~ 1.0），供 HUD 读条控件直接读取 */
	UFUNCTION(BlueprintPure, Category = "Extraction|Interact")
	float GetInteractProgress() const;

	/** 服务端权威返回本次交互结果（成功/失败/取消），供 HUD 立即关闭读条或弹提示 */
	UPROPERTY(BlueprintAssignable, Category = "Extraction|Interact")
	FOnInteractResult OnInteractResult;

	/** 对局结束时由服务端 GameMode 统一调用，权威终止本角色战斗、交互与移动 */
	void HandleMatchEnded();

	UFUNCTION(BlueprintPure, Category = "Combat|Animation")
	bool ShouldPlayReloadAnimation() const;
	
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(float Right, float Forward);
	
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoLook(float Yaw, float Pitch);

	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd();

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> EquipPrimaryAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> EquipSecondaryAction;

	void EquipPrimary(const FInputActionValue& Value);
	void EquipSecondary(const FInputActionValue& Value);

	UFUNCTION(Server, Reliable)
	void ServerSwitchWeapon(int32 SlotIndex);
	
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PawnClientRestart() override;
	
	// 蓝图里选择开局生成哪一种武器
	
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	TSubclassOf<AWeaponBase> DefaultWeaponClass;

	// 游戏运行时实际生成的那一把武器
	UPROPERTY(ReplicatedUsing=OnRep_EquippedWeapon,VisibleInstanceOnly,BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<AWeaponBase> EquippedWeapon;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UCombatComponent> CombatComponent;
	
	UFUNCTION()
	void OnRep_EquippedWeapon();
	
	/** Returns CameraBoom subobject **/
	FORCEINLINE class USpringArmComponent* GetCameraBoom() const { return CameraBoom; }

	/** Returns FollowCamera subobject **/
	FORCEINLINE class UCameraComponent* GetFollowCamera() const { return FollowCamera; }

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	
	// Local notification: authority setter and client replication both broadcast.
	FOnEquippedWeaponChanged OnEquippedWeaponChanged;
	FOnCrosshairShot OnCrosshairShot;
	FOnCrosshairReset OnCrosshairReset;

	void SetEquippedWeapon(AWeaponBase* NewWeapon);
	
	void ApplyRecoil(float PitchAmount, float YawRange) const;
	void NotifyCrosshairShot(float SpreadPerShot, float MaximumSpread, float RecoverySpeed);
protected:
	UFUNCTION()
	void HandleDeath();

	// Restore Blueprint-owned magazines after combat montages are interrupted.
	UFUNCTION(BlueprintImplementableEvent, Category = "Combat|Death")
	void OnDeathPresentation();

	UFUNCTION(BlueprintImplementableEvent, Category = "Combat|Death")
	void RestoreReloadVisualsOnDeath();
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Death")
	TObjectPtr<UAnimMontage> DeathMontage;

	// Local guard: each machine handles this character's death once.
	bool bDeathHandled = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UHealthComponent> HealthComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UHitFeedbackComponent> HitFeedbackComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<ULootInventoryComponent> LootInventoryComponent;
	
	/** Camera boom positioning the camera behind the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;

	/** Follow camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FollowCamera;
	
	/*Fire Input Action*/
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> FireAction;
	
	/** Jump Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> JumpAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> MouseLookAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ReloadAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction|Interact", meta = (ClampMin = "50.0"))
	float InteractDetectRadius = 260.f;

	/** 本地客户端探测附近可交互物的刷新间隔（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction|Interact", meta = (ClampMin = "0.02"))
	float InteractDetectInterval = 0.1f;

	// 开局时生成并放入备用槽的武器
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	TSubclassOf<AWeaponBase> SecondaryWeaponClass;
	
	void Reload(const FInputActionValue& Value);
	
	void InitializeDefaultWeapon();

	/** Initialize input action bindings */
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;
	
	/** Called for movement input */
	void Move(const FInputActionValue& Value);

	/** Called for looking input */
	void Look(const FInputActionValue& Value);

	/*Callled for Fire*/
	void Fire(const FInputActionValue& Value);
	void FireReleased(const FInputActionValue& Value);
	
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> AimAction;

	UPROPERTY(ReplicatedUsing = OnRep_IsAiming, VisibleInstanceOnly, BlueprintReadOnly, Category = "Camera|Aim")
	bool bIsAiming = false;

	UPROPERTY(EditDefaultsOnly, Category = "Camera|Aim")
	float AimArmLength = 280.f;

	UPROPERTY(EditDefaultsOnly, Category = "Camera|Aim")
	float AimSpeed = 12.f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Aim")
	float AimFOV = 65.f;

	// 缓存你实际配置的普通视角
	float NormalArmLength = 0.f;
	float NormalFOV = 0.f;

	bool bCameraTransitioning = false;
	
	void StartAiming();
	void StopAiming();
	void SetAiming(bool bNewAiming);
	void ApplyAimingState();

	UFUNCTION(Server, Reliable)
	void ServerSetAiming(bool bNewAiming);

	UFUNCTION()
	void OnRep_IsAiming();

	bool bAimSettingsInitialized = false;

	virtual void Tick(float DeltaSeconds) override;
	
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Aim",
	meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float AimLookMultiplier = 0.65f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Aim",
		meta = (ClampMin = "0"))
	float AimWalkSpeed = 270.f;

	float NormalWalkSpeed = 0.f;

	
	UFUNCTION(Server, Reliable)
	void ServerReload();

	// ==================== 搜打撤交互系统（客户端探测 + 服务端权威读条） ====================

	void StartInteract();
	void StopInteract();
	void EnsureInteractDetectTimerStarted();
	void RefreshFocusedInteractable();
	void CancelLocalInteraction();
	void CancelAllInteractions();

	UFUNCTION(Server, Reliable)
	void ServerStartInteract(AActor* TargetActor);

	UFUNCTION(Server, Reliable)
	void ServerCancelInteract();

	UFUNCTION(Client, Reliable)
	void ClientNotifyInteractEnded(AActor* TargetActor, bool bSucceeded);

	UFUNCTION(Client, Reliable)
	void ClientHandleMatchEnded();

	bool IsMatchEnded() const;
	void StopActionsForMatchEnd();
	void HandleServerInteractComplete();

	TWeakObjectPtr<AActor> FocusedInteractable;
	TWeakObjectPtr<AActor> LocalInteractingTarget;
	bool bIsLocallyInteracting = false;
	float LocalInteractStartTime = 0.f;
	float LocalInteractDuration = 0.f;

	TWeakObjectPtr<AActor> ServerInteractingTarget;

	FTimerHandle InteractDetectTimerHandle;
	FTimerHandle ServerInteractTimerHandle;
};

