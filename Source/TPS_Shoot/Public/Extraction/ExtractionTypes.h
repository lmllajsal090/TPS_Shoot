/**
 * 职责：搜-打-撤系统的共享数据结构定义（对局阶段/失败原因/品质枚举与 FLootItemEntry 战利品条目）。
 * 职责边界：纯数据与反射类型声明，不包含任何业务逻辑或类间调用。
 */

#pragma once

#include "CoreMinimal.h"
#include "ExtractionTypes.generated.h"

class ULootItemDataAsset;

UENUM(BlueprintType)
enum class EExtractionMatchPhase : uint8
{
	Exploring       UMETA(DisplayName = "Exploring"),
	CountdownActive UMETA(DisplayName = "Countdown Active"),
	Extracting      UMETA(DisplayName = "Extracting"),
	Extracted       UMETA(DisplayName = "Extracted"),
	Failed          UMETA(DisplayName = "Failed")
};

UENUM(BlueprintType)
enum class EExtractionFailReason : uint8
{
	None             UMETA(DisplayName = "None"),
	AllPlayersDead   UMETA(DisplayName = "All Players Dead"),
	CountdownExpired UMETA(DisplayName = "Countdown Expired")
};

UENUM(BlueprintType)
enum class ELootRarity : uint8
{
	Common    UMETA(DisplayName = "Common"),
	Rare      UMETA(DisplayName = "Rare"),
	Epic      UMETA(DisplayName = "Epic"),
	Legendary UMETA(DisplayName = "Legendary")
};

USTRUCT(BlueprintType)
struct FLootItemEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot")
	TObjectPtr<ULootItemDataAsset> ItemData = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "1"))
	int32 Quantity = 1;

	/** 背包内唯一实例编号（仅入包后由服务端分配；地图箱配置时保持 0 即可） */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Loot|Grid")
	int32 InstanceId = 0;

	/** 在 2D 网格背包中的左上角列坐标（0 ~ GridColumns-1） */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Loot|Grid")
	int32 GridX = 0;

	/** 在 2D 网格背包中的左上角行坐标（0 ~ GridRows-1） */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Loot|Grid")
	int32 GridY = 0;

	/** 是否自动旋转了 90°（true 时实际占用宽高互换） */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Loot|Grid")
	bool bRotated = false;
};

/**
 * 原子同步的对局阶段与结算摘要，确保客户端在 OnRep 触发时同时拿到一致的阶段、失败原因与全队带出总价值。
 */
USTRUCT(BlueprintType)
struct FExtractionMatchSummary
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Extraction")
	EExtractionMatchPhase MatchPhase = EExtractionMatchPhase::Exploring;

	UPROPERTY(BlueprintReadOnly, Category = "Extraction")
	EExtractionFailReason FailReason = EExtractionFailReason::None;

	UPROPERTY(BlueprintReadOnly, Category = "Extraction")
	int32 SquadExtractedTotalValue = 0;

	bool operator==(const FExtractionMatchSummary& Other) const
	{
		return MatchPhase == Other.MatchPhase
			&& FailReason == Other.FailReason
			&& SquadExtractedTotalValue == Other.SquadExtractedTotalValue;
	}

	bool operator!=(const FExtractionMatchSummary& Other) const
	{
		return !(*this == Other);
	}
};