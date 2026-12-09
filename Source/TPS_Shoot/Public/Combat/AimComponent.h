// Fill out your copyright notice in the Description page of Project Settings.

/**
 * 职责：玩家瞄准（ADS）与准星落点组件（挂载于 ATPS_ShootCharacter），管理开镜状态同步、镜头/FOV 平滑插值、开镜移速/灵敏度与准星射线。
 *
 * 主要功能：
 * - 本地立即应用 ADS 预测并经 ServerSetAiming 同步到服务端；通过 OnRep_IsAiming 在各端保持移速与状态一致。
 * - 默认关闭组件 Tick（bStartWithTickEnabled = false），仅在开/关镜过渡期间按需开启 Tick 插值 CameraBoom 与 FollowCamera FOV，到位立即关闭。
 * - 提供 GetAimPoint() 摄像机准星落点射线、GetLookSensitivityMultiplier() 灵敏度倍率与 ForceStopAiming() 死亡/局终收口。
 *
 * 职责边界：不绑定按键输入（由 ATPS_ShootCharacter 转发 AimAction），不控制武器开火或换弹，不直接绘制准星 UI。
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AimComponent.generated.h"

class ATPS_ShootCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnAimStateChanged, bool, bNewIsAiming);

UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class TPS_SHOOT_API UAimComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAimComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 开镜状态变化时广播（供未来准星缩放、动画蓝图或音效监听） */
	UPROPERTY(BlueprintAssignable, Category = "Camera|Aim")
	FOnAimStateChanged OnAimStateChanged;

	/** 本地输入接口（由 ATPS_ShootCharacter 的 AimAction 转发） */
	void StartAiming();
	void StopAiming();

	/** 死亡或对局结束时由宿主强制关闭开镜并恢复状态 */
	void ForceStopAiming();

	UFUNCTION(BlueprintPure, Category = "Camera|Aim")
	bool IsAiming() const { return bIsAiming; }

	/** 当前视角转动灵敏度倍率（开镜时返回 AimLookMultiplier，否则返回 1.0） */
	UFUNCTION(BlueprintPure, Category = "Camera|Aim")
	float GetLookSensitivityMultiplier() const { return bIsAiming ? AimLookMultiplier : 1.f; }

	/** 从玩家 FollowCamera 发射准星射线计算瞄准世界坐标（供 CombatComponent 开火使用） */
	UFUNCTION(BlueprintPure, Category = "Camera|Aim")
	FVector GetAimPoint() const;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(ReplicatedUsing = OnRep_IsAiming, VisibleInstanceOnly, BlueprintReadOnly, Category = "Camera|Aim")
	bool bIsAiming = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Aim", meta = (ClampMin = "0.0"))
	float AimArmLength = 280.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Aim", meta = (ClampMin = "0.1"))
	float AimSpeed = 12.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Aim", meta = (ClampMin = "10.0", ClampMax = "120.0"))
	float AimFOV = 65.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Aim", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float AimLookMultiplier = 0.65f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Aim", meta = (ClampMin = "0.0"))
	float AimWalkSpeed = 270.f;

private:
	ATPS_ShootCharacter* GetOwnerCharacter() const;
	bool CanAimNow(const ATPS_ShootCharacter& OwnerChar) const;

	void SetAiming(bool bNewAiming);
	void ApplyAimingState(ATPS_ShootCharacter& OwnerChar);

	UFUNCTION(Server, Reliable)
	void ServerSetAiming(bool bNewAiming);

	UFUNCTION()
	void OnRep_IsAiming();

	float NormalArmLength = 0.f;
	float NormalFOV = 0.f;
	float NormalWalkSpeed = 0.f;
	bool bAimSettingsInitialized = false;
};
