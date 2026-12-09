// Fill out your copyright notice in the Description page of Project Settings.

/**
 * 职责：单个玩家的 2D 空间网格战利品背包组件（挂载于 ATPS_ShootCharacter）。
 *
 * 主要功能：
 * - 基于一维占用表 GridCells（W*H）实现 2D First-Fit 自动装填、长方形 90° 自动旋转、部分拾取、一键 FFD 降序整理与点击丢弃。
 * - LootItems（含每件物品的 GridX/GridY/bRotated/InstanceId）使用 COND_OwnerOnly 复制给所有者，GridCells 不走网络而是在客户端 OnRep_LootItems 本地重建以节省带宽。
 * - TotalLootValue 与 bCarryingAetherCore 向全员复制，供队友展示、价值门槛重评与撤离结算汇总。
 * - 玩家阵亡或断线时通过 HasDroppableItems / ExtractAllItemsForDrop / RemoveAetherCoreItem 与 GameMode 配合完成事务安全掉包。
 *
 * 职责边界：只管本角色的 2D 网格空间算法、物品存储与总价值；掉落容器生成与大金归属交由 GameMode 调度，UI 排版由蓝图监听委托实现。
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Extraction/ExtractionTypes.h"
#include "LootInventoryComponent.generated.h"

class ATPS_ShootCharacter;
class ULootItemDataAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLootInventoryUpdated, int32, NewTotalValue);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLootGridFull, ULootItemDataAsset*, RejectedItem);

UCLASS(ClassGroup = (Extraction), meta = (BlueprintSpawnableComponent))
class TPS_SHOOT_API ULootInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULootInventoryComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 本地 HUD 订阅该委托，在背包布局、内容或总价值变化时刷新 UI（零 Tick 轮询） */
	UPROPERTY(BlueprintAssignable, Category = "Loot")
	FOnLootInventoryUpdated OnInventoryUpdated;

	/** 当拾取物品因 2D 网格空间不足被拒绝时在归属客户端广播，供 HUD 弹出“背包已满”提示 */
	UPROPERTY(BlueprintAssignable, Category = "Loot|Grid")
	FOnLootGridFull OnInventoryFull;

	// ==================== 客户端 & 蓝图只读查询 ====================

	UFUNCTION(BlueprintPure, Category = "Loot")
	const TArray<FLootItemEntry>& GetLootItems() const { return LootItems; }

	UFUNCTION(BlueprintPure, Category = "Loot")
	int32 GetTotalLootValue() const { return TotalLootValue; }

	UFUNCTION(BlueprintPure, Category = "Loot")
	bool IsCarryingAetherCore() const { return bCarryingAetherCore; }

	UFUNCTION(BlueprintPure, Category = "Loot")
	bool IsEmpty() const { return LootItems.Num() == 0; }

	UFUNCTION(BlueprintPure, Category = "Loot|Grid")
	int32 GetGridColumns() const { return GridColumns; }

	UFUNCTION(BlueprintPure, Category = "Loot|Grid")
	int32 GetGridRows() const { return GridRows; }

	UFUNCTION(BlueprintPure, Category = "Loot|Grid")
	int32 GetTotalCellCount() const { return GridColumns * GridRows; }

	UFUNCTION(BlueprintPure, Category = "Loot|Grid")
	int32 GetUsedCellCount() const;

	UFUNCTION(BlueprintPure, Category = "Loot|Grid")
	int32 GetFreeCellCount() const { return FMath::Max(0, GetTotalCellCount() - GetUsedCellCount()); }

	/** 查询某条目考虑 bRotated 后的实际占用宽高（供 UMG 网格渲染计算尺寸） */
	UFUNCTION(BlueprintPure, Category = "Loot|Grid")
	static void GetEntryEffectiveSize(const FLootItemEntry& Entry, int32& OutWidth, int32& OutHeight);

	/** 只读预检：当前 2D 网格是否能放下至少 Quantity 件该物品（不修改背包） */
	UFUNCTION(BlueprintPure, Category = "Loot|Grid")
	bool CanFitItem(const ULootItemDataAsset* ItemData, int32 Quantity = 1) const;

	/** 只读检查当前是否存在可掉落的战利品（不修改背包，供 GameMode 先验证并生成掉落容器后再提交转移） */
	bool HasDroppableItems(bool bExcludeAetherCore = true) const;

	// ==================== 玩家 UI 发起的客户端->服务端操作 ====================

	/** 玩家在背包 UI 点击某物品的“丢弃”按钮时调用（自动走 Server RPC 校验并贴地生成掉落物） */
	UFUNCTION(BlueprintCallable, Category = "Loot|Grid")
	void RequestDropItemByInstanceId(int32 InstanceId);

	/** 玩家在背包 UI 点击“一键整理”时调用（服务端执行 FFD 降序装箱重排以消除碎片空洞） */
	UFUNCTION(BlueprintCallable, Category = "Loot|Grid")
	void RequestSortAndRepack();

	// ==================== 服务端权威写入接口 ====================

	/**
	 * 服务端尝试向 2D 网格添加指定数量战利品（优先填充同类未满堆叠，其余执行 First-Fit + 自动 90° 旋转）。
	 * @return 实际成功装入背包的数量（可能小于 Quantity；为 0 表示空间完全不足）。
	 */
	int32 TryAddLootItem(ULootItemDataAsset* ItemData, int32 Quantity = 1);

	/** 服务端添加单个战利品的便捷入口；返回 true 表示至少装入 1 件 */
	bool AddLootItem(ULootItemDataAsset* ItemData, int32 Quantity = 1);

	/**
	 * 服务端批量添加战利品（支持部分拾取）：装得下的入包，装不下的原样写入 OutRemainingEntries 留在箱内。
	 * @return 本次实际装入的物品总件数。
	 */
	int32 AddLootItemsWithRemainder(const TArray<FLootItemEntry>& Entries, TArray<FLootItemEntry>& OutRemainingEntries);

	/** 服务端批量添加战利品的兼容入口（忽略剩余未装入部分） */
	void AddLootItems(const TArray<FLootItemEntry>& Entries);

	/**
	 * 服务端导出所有可掉落战利品并清空背包（用于玩家阵亡/断线生成掉落包）。
	 * @param bExcludeAetherCore 默认排除以太之心，因为以太之心由 AAetherCoreActor 独立贴地掉落。
	 */
	TArray<FLootItemEntry> ExtractAllItemsForDrop(bool bExcludeAetherCore = true);

	/** 服务端移除背包中的以太之心条目并释放其占用的网格（与 AAetherCoreActor::DropAtLocation 配套调用） */
	bool RemoveAetherCoreItem();

protected:
	virtual void BeginPlay() override;

	/** 背包列数（宽），默认 6 列 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot|Grid", meta = (ClampMin = "2", ClampMax = "12"))
	int32 GridColumns = 6;

	/** 背包行数（高），默认 4 行（6x4 = 24 格） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot|Grid", meta = (ClampMin = "2", ClampMax = "12"))
	int32 GridRows = 4;

private:
	/** 仅同步给 Owner（包含每件物品的 GridX/GridY/bRotated/InstanceId），其他玩家无需感知个人明细 */
	UPROPERTY(ReplicatedUsing = OnRep_LootItems)
	TArray<FLootItemEntry> LootItems;

	/** 向全员同步，用于队友信息与全队撤离价值结算 */
	UPROPERTY(ReplicatedUsing = OnRep_TotalLootValue)
	int32 TotalLootValue = 0;

	/** 向全员同步，标记该玩家是否正携带顶级大金「以太之心」 */
	UPROPERTY(Replicated)
	bool bCarryingAetherCore = false;

	/** 非复制本地缓存：一维数组映射二维占用表（INDEX_NONE 表示空格，>0 表示占用者的 InstanceId） */
	TArray<int32> GridCells;

	/** 仅服务端单调递增的物品实例编号，避免删除后下标漂移导致误删 */
	int32 NextInstanceId = 1;

	UFUNCTION()
	void OnRep_LootItems();

	UFUNCTION()
	void OnRep_TotalLootValue();

	UFUNCTION(Server, Reliable)
	void ServerDropItemByInstanceId(int32 InstanceId);

	UFUNCTION(Server, Reliable)
	void ServerSortAndRepack();

	UFUNCTION(Client, Unreliable)
	void ClientNotifyInventoryFull(ULootItemDataAsset* RejectedItem);

	// ==================== 2D 网格核心算法辅助 ====================

	int32 ToCellIndex(int32 X, int32 Y) const { return Y * GridColumns + X; }
	static void GetItemEffectiveSize(const ULootItemDataAsset* ItemData, bool bRotated, int32& OutWidth, int32& OutHeight);

	void EnsureGridInitialized();
	void RebuildGridOccupancy();
	bool CanPlaceAt(const TArray<int32>& Cells, int32 StartX, int32 StartY, int32 Width, int32 Height) const;
	void MarkCells(TArray<int32>& Cells, int32 StartX, int32 StartY, int32 Width, int32 Height, int32 OccupantId) const;
	bool FindFirstFitPosition(
		const TArray<int32>& Cells,
		const ULootItemDataAsset* ItemData,
		int32& OutX,
		int32& OutY,
		bool& bOutRotated) const;

	bool CanOwnerModifyInventory(const ATPS_ShootCharacter* OwnerChar) const;

	/** 内部辅助：尝试向当前网格装入指定数量，不触发 RecalculateSummary（供批量调用复用） */
	int32 TryAddLootItemInternal(ULootItemDataAsset* ItemData, int32 Quantity);

	/** 服务端根据当前 LootItems 重新汇总 TotalLootValue 与 bCarryingAetherCore，并主动广播 OnInventoryUpdated */
	void RecalculateSummary();
};
