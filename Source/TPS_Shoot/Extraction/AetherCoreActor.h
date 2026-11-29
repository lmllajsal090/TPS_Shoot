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