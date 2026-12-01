/**
 * 职责：全图唯一顶级高价值目标「以太之心」实体（实现 IInteractableInterface）。
 *
 * 主要功能：
 * - 共用按 E 交互入口，服务端通过 TryPickUp 原子锁防止双人同帧抢拾，并将大金条目写入拾取者背包。
 * - 拾取后主动通知 ATPS_ShootGameMode::HandleAetherCorePickedUp 触发全局警报倒计时（差异化特殊通信封装在本类内）。
 * - 开启 SetReplicateMovement(true)，持有人阵亡或断线时通过 DropAtLocation 向下射线贴地掉落并重新显现模型与光柱。
 *
 * 职责边界：不管全局倒计时秒数、撤离区读条规则或胜负结算，仅负责大金实体归属、掉落与事件上报。
 */

#pragma once

#include "CoreMinimal.h"
#include "TPS_ShootCharacter.h"
#include "GameFramework/Actor.h"
#include "Extraction/InteractableInterface.h"
#include "AetherCoreActor.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class ULootItemDataAsset;

UCLASS()
class TPS_SHOOT_API AAetherCoreActor : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	AAetherCoreActor();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ==================== IInteractableInterface ====================
	virtual bool CanInteract(const ATPS_ShootCharacter* Interactor) const override;
	virtual FText GetInteractPrompt(const ATPS_ShootCharacter* Interactor) const override;
	virtual float GetInteractDuration() const override { return PickupDuration; }
	virtual bool ServerExecuteInteract(ATPS_ShootCharacter* Interactor) override;

	/** 服务端权威拾取（防双人同帧抢拾） */
	bool TryPickUp(ATPS_ShootCharacter* Picker);

	/** 服务端权威贴地掉落（持有人阵亡或断线时由 GameMode 调用） */
	void DropAtLocation(const FVector& OriginLocation);

	UFUNCTION(BlueprintPure, Category = "Extraction")
	ATPS_ShootCharacter* GetCarrier() const { return Carrier; }

	UFUNCTION(BlueprintPure, Category = "Extraction")
	bool IsCarried() const { return IsValid(Carrier); }

protected:
	UFUNCTION(BlueprintImplementableEvent, Category = "Extraction")
	void OnCarrierStateChanged(bool bIsNowCarried);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> InteractionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> CoreMesh;

	/** 在 BP_AetherCore 中配置 DA_Loot_AetherCore，拾取时写入玩家背包计入价值 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction")
	TObjectPtr<ULootItemDataAsset> AetherCoreItemData = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Extraction", meta = (ClampMin = "50.0"))
	float MaxInteractDistance = 260.f;

	/** 夺取以太之心所需读条秒数（0 = 秒拿，可配如 1.0s 增强仪式感） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Extraction", meta = (ClampMin = "0.0"))
	float PickupDuration = 0.f;

	/** 掉落贴地时的 Z 轴抬高偏移，避免模型半截埋进地板 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction")
	float DropGroundOffset = 35.f;

	UPROPERTY(ReplicatedUsing = OnRep_Carrier, BlueprintReadOnly, Category = "Extraction")
	TObjectPtr<ATPS_ShootCharacter> Carrier = nullptr;

	UFUNCTION()
	void OnRep_Carrier();

	void ApplyCarrierVisualState();
};