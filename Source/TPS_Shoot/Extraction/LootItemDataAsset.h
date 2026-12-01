/**
 * 职责：单个战利品的静态配置数据资产（名称、品质、估值、图标及是否为顶级大金以太之心）。
 * 配置约束：每个资产作为稳定命名包资源供 FLootItemEntry 引用并在网络间以轻量 GUID 同步；仅以太之心资产勾选 bIsAetherCore。
 * 职责边界：只存静态配置，不保存运行时数量、持有人或场景实例状态。
 */

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Extraction/ExtractionTypes.h"
#include "LootItemDataAsset.generated.h"

class UTexture2D;

UCLASS(BlueprintType)
class TPS_SHOOT_API ULootItemDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	FName ItemId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	ELootRarity Rarity = ELootRarity::Common;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "0"))
	int32 BaseValue = 1000;
	/** 勾选表示这是全图核心大金「以太之心」 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	bool bIsAetherCore = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<UTexture2D> Icon = nullptr;
};