#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Extraction/ExtractionTypes.h"
#include "Extraction/InteractableInterface.h"
#include "LootContainerActor.generated.h"

class USphereComponent;
class UStaticMeshComponent;

UCLASS()
class TPS_SHOOT_API ALootContainerActor : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	ALootContainerActor();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 服务端：将该容器初始化为玩家阵亡掉落包（舔包） */
	void InitializeAsDeathCrate(const TArray<FLootItemEntry>& DroppedItems, const FText& CrateDisplayName);

	// ==================== IInteractableInterface ====================
	virtual bool CanInteract(const ATPS_ShootCharacter* Interactor) const override;
	virtual FText GetInteractPrompt(const ATPS_ShootCharacter* Interactor) const override;
	virtual float GetInteractDuration() const override { return SearchDuration; }
	virtual bool ServerExecuteInteract(ATPS_ShootCharacter* Interactor) override;

	UFUNCTION(BlueprintPure, Category = "Loot")
	bool IsLooted() const { return bIsLooted; }

protected:
	virtual void BeginPlay() override;

	/** 供蓝图切换箱子打开/关闭外观、特效或提示光圈 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Loot")
	void OnLootedStateChanged(bool bNewIsLooted);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ContainerMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> InteractionSphere;

	/** 交互提示显示的名称（如“科技补给箱”/“阵亡战利品包”） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "Loot")
	FText ContainerDisplayName = NSLOCTEXT("Extraction", "DefaultCrateName", "物资箱");

	/** 搜箱读条时长（秒），阵亡舔包可配更短 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "Loot", meta = (ClampMin = "0.0"))
	float SearchDuration = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "50.0"))
	float MaxInteractDistance = 260.f;

	/** 仅服务端持有：箱内战利品列表（不复制给客户端，防透视外挂 + 省带宽） */
	UPROPERTY(EditAnywhere, Category = "Loot")
	TArray<FLootItemEntry> LootContents;

	UPROPERTY(ReplicatedUsing = OnRep_IsLooted, BlueprintReadOnly, Category = "Loot")
	bool bIsLooted = false;

	UFUNCTION()
	void OnRep_IsLooted();
};
