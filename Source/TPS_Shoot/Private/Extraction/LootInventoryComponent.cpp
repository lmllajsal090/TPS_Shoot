// Fill out your copyright notice in the Description page of Project Settings.

/**
 * 实现约定：
 * - GridCells 为非复制本地缓存，服务端每次修改布局时维护、客户端在 OnRep_LootItems() 本地 O(N) 重建，避免同步整张网格表浪费带宽。
 * - 自动装填采用 First-Fit 扫描 + 长方形 90° 自动旋转；一键整理采用 First-Fit Decreasing（按大金/面积/品质/价值降序）并在失败时整体回滚。
 * - 丢弃物品通过 GameMode 事务生成掉落容器后才移除背包条目，杜绝丢弃时吞物品。
 */

#include "Extraction/LootInventoryComponent.h"

#include "Algo/Sort.h"
#include "Engine/World.h"
#include "Extraction/LootItemDataAsset.h"
#include "Extraction/TPS_ShootGameState.h"
#include "Net/UnrealNetwork.h"
#include "TPS_ShootCharacter.h"
#include "TPS_ShootGameMode.h"

ULootInventoryComponent::ULootInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void ULootInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
	RebuildGridOccupancy();
}

void ULootInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(ULootInventoryComponent, LootItems, COND_OwnerOnly);
	DOREPLIFETIME(ULootInventoryComponent, bCarryingAetherCore);
	DOREPLIFETIME(ULootInventoryComponent, TotalLootValue);
}

// ==================== 2D 网格基础工具 ====================

void ULootInventoryComponent::GetEntryEffectiveSize(const FLootItemEntry& Entry, int32& OutWidth, int32& OutHeight)
{
	GetItemEffectiveSize(Entry.ItemData, Entry.bRotated, OutWidth, OutHeight);
}

void ULootInventoryComponent::GetItemEffectiveSize(const ULootItemDataAsset* ItemData, bool bRotated, int32& OutWidth, int32& OutHeight)
{
	if (!IsValid(ItemData))
	{
		OutWidth = 1;
		OutHeight = 1;
		return;
	}

	const int32 BaseW = FMath::Max(1, ItemData->GridWidth);
	const int32 BaseH = FMath::Max(1, ItemData->GridHeight);
	OutWidth = bRotated ? BaseH : BaseW;
	OutHeight = bRotated ? BaseW : BaseH;
}

void ULootInventoryComponent::EnsureGridInitialized()
{
	const int32 ExpectedSize = GridColumns * GridRows;
	if (GridCells.Num() != ExpectedSize)
	{
		RebuildGridOccupancy();
	}
}

void ULootInventoryComponent::RebuildGridOccupancy()
{
	const int32 TotalCells = FMath::Max(1, GridColumns * GridRows);
	GridCells.Init(INDEX_NONE, TotalCells);

	for (const FLootItemEntry& Entry : LootItems)
	{
		if (!IsValid(Entry.ItemData) || Entry.Quantity <= 0 || Entry.InstanceId <= 0)
		{
			continue;
		}

		int32 W = 1;
		int32 H = 1;
		GetItemEffectiveSize(Entry.ItemData, Entry.bRotated, W, H);

		if (Entry.GridX >= 0 && Entry.GridY >= 0 &&
			Entry.GridX + W <= GridColumns &&
			Entry.GridY + H <= GridRows)
		{
			MarkCells(GridCells, Entry.GridX, Entry.GridY, W, H, Entry.InstanceId);
		}
	}
}

bool ULootInventoryComponent::CanPlaceAt(
	const TArray<int32>& Cells,
	int32 StartX,
	int32 StartY,
	int32 Width,
	int32 Height) const
{
	if (Width <= 0 || Height <= 0 ||
		StartX < 0 || StartY < 0 ||
		StartX + Width > GridColumns ||
		StartY + Height > GridRows)
	{
		return false;
	}

	for (int32 Y = StartY; Y < StartY + Height; ++Y)
	{
		for (int32 X = StartX; X < StartX + Width; ++X)
		{
			if (Cells[ToCellIndex(X, Y)] != INDEX_NONE)
			{
				return false;
			}
		}
	}

	return true;
}

void ULootInventoryComponent::MarkCells(
	TArray<int32>& Cells,
	int32 StartX,
	int32 StartY,
	int32 Width,
	int32 Height,
	int32 OccupantId) const
{
	for (int32 Y = StartY; Y < StartY + Height; ++Y)
	{
		for (int32 X = StartX; X < StartX + Width; ++X)
		{
			Cells[ToCellIndex(X, Y)] = OccupantId;
		}
	}
}

bool ULootInventoryComponent::FindFirstFitPosition(
	const TArray<int32>& Cells,
	const ULootItemDataAsset* ItemData,
	int32& OutX,
	int32& OutY,
	bool& bOutRotated) const
{
	if (!IsValid(ItemData))
	{
		return false;
	}

	// 正方形物品旋转无意义，只扫描 1 轮；长方形物品横放失败后再尝试旋转 90°。
	const int32 OrientationPasses = (ItemData->GridWidth != ItemData->GridHeight) ? 2 : 1;

	for (int32 Pass = 0; Pass < OrientationPasses; ++Pass)
	{
		const bool bTryRotate = (Pass == 1);
		int32 W = 1;
		int32 H = 1;
		GetItemEffectiveSize(ItemData, bTryRotate, W, H);

		if (W > GridColumns || H > GridRows)
		{
			continue;
		}

		for (int32 Y = 0; Y <= GridRows - H; ++Y)
		{
			for (int32 X = 0; X <= GridColumns - W; ++X)
			{
				if (CanPlaceAt(Cells, X, Y, W, H))
				{
					OutX = X;
					OutY = Y;
					bOutRotated = bTryRotate;
					return true;
				}
			}
		}
	}

	return false;
}

int32 ULootInventoryComponent::GetUsedCellCount() const
{
	int32 UsedCells = 0;
	for (const FLootItemEntry& Entry : LootItems)
	{
		if (!IsValid(Entry.ItemData) || Entry.Quantity <= 0)
		{
			continue;
		}
		int32 W = 1;
		int32 H = 1;
		GetItemEffectiveSize(Entry.ItemData, Entry.bRotated, W, H);
		UsedCells += W * H;
	}
	return UsedCells;
}

bool ULootInventoryComponent::CanFitItem(const ULootItemDataAsset* ItemData, int32 Quantity) const
{
	if (!IsValid(ItemData) || Quantity <= 0)
	{
		return false;
	}

	const int32 MaxStack = FMath::Max(1, ItemData->MaxStackSize);
	int32 Remaining = Quantity;

	// 1. 先计算现有同类未满堆叠还能吸收多少数量。
	if (MaxStack > 1)
	{
		for (const FLootItemEntry& Entry : LootItems)
		{
			if (Entry.ItemData == ItemData && Entry.Quantity < MaxStack)
			{
				const int32 FreeStackSpace = MaxStack - Entry.Quantity;
				Remaining -= FMath::Min(Remaining, FreeStackSpace);
				if (Remaining <= 0)
				{
					return true;
				}
			}
		}
	}

	// 2. 在临时网格副本上模拟放置剩余需要的新网格块，绝不污染真实 GridCells。
	TArray<int32> TempCells = GridCells;
	if (TempCells.Num() != GridColumns * GridRows)
	{
		TempCells.Init(INDEX_NONE, FMath::Max(1, GridColumns * GridRows));
		for (const FLootItemEntry& Entry : LootItems)
		{
			if (!IsValid(Entry.ItemData) || Entry.Quantity <= 0)
			{
				continue;
			}
			int32 W = 1, H = 1;
			GetItemEffectiveSize(Entry.ItemData, Entry.bRotated, W, H);
			if (Entry.GridX >= 0 && Entry.GridY >= 0 && Entry.GridX + W <= GridColumns && Entry.GridY + H <= GridRows)
			{
				MarkCells(TempCells, Entry.GridX, Entry.GridY, W, H, Entry.InstanceId > 0 ? Entry.InstanceId : 1);
			}
		}
	}

	int32 VirtualId = 999000;
	while (Remaining > 0)
	{
		int32 FoundX = 0;
		int32 FoundY = 0;
		bool bRotated = false;
		if (!FindFirstFitPosition(TempCells, ItemData, FoundX, FoundY, bRotated))
		{
			return false;
		}

		int32 W = 1;
		int32 H = 1;
		GetItemEffectiveSize(ItemData, bRotated, W, H);
		MarkCells(TempCells, FoundX, FoundY, W, H, VirtualId++);
		Remaining -= FMath::Min(Remaining, MaxStack);
	}

	return true;
}

bool ULootInventoryComponent::HasDroppableItems(bool bExcludeAetherCore) const
{
	for (const FLootItemEntry& Entry : LootItems)
	{
		if (!IsValid(Entry.ItemData) || Entry.Quantity <= 0)
		{
			continue;
		}
		if (bExcludeAetherCore && Entry.ItemData->bIsAetherCore)
		{
			continue;
		}
		return true;
	}
	return false;
}

bool ULootInventoryComponent::CanOwnerModifyInventory() const
{
	const ATPS_ShootCharacter* OwnerChar = Cast<ATPS_ShootCharacter>(GetOwner());
	if (!IsValid(OwnerChar) || OwnerChar->IsDead())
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

// ==================== 服务端权威入包 / 部分拾取 ====================

int32 ULootInventoryComponent::TryAddLootItemInternal(ULootItemDataAsset* ItemData, int32 Quantity)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !IsValid(ItemData) || Quantity <= 0)
	{
		return 0;
	}

	EnsureGridInitialized();

	const int32 MaxStack = FMath::Max(1, ItemData->MaxStackSize);
	int32 Remaining = Quantity;
	int32 TotalAdded = 0;

	// 1. 优先填充已有的同类未满堆叠（不占用新网格）。
	if (MaxStack > 1)
	{
		for (FLootItemEntry& Entry : LootItems)
		{
			if (Entry.ItemData == ItemData && Entry.Quantity < MaxStack)
			{
				const int32 AddCount = FMath::Min(Remaining, MaxStack - Entry.Quantity);
				Entry.Quantity += AddCount;
				Remaining -= AddCount;
				TotalAdded += AddCount;
				if (Remaining <= 0)
				{
					return TotalAdded;
				}
			}
		}
	}

	// 2. 剩余部分逐个通过 First-Fit + 自动 90° 旋转寻找空网格落位。
	while (Remaining > 0)
	{
		int32 FoundX = 0;
		int32 FoundY = 0;
		bool bRotated = false;
		if (!FindFirstFitPosition(GridCells, ItemData, FoundX, FoundY, bRotated))
		{
			break;
		}

		const int32 AddCount = FMath::Min(Remaining, MaxStack);

		FLootItemEntry NewEntry;
		NewEntry.ItemData = ItemData;
		NewEntry.Quantity = AddCount;
		NewEntry.InstanceId = NextInstanceId++;
		NewEntry.GridX = FoundX;
		NewEntry.GridY = FoundY;
		NewEntry.bRotated = bRotated;

		int32 W = 1;
		int32 H = 1;
		GetItemEffectiveSize(ItemData, bRotated, W, H);
		MarkCells(GridCells, FoundX, FoundY, W, H, NewEntry.InstanceId);

		LootItems.Add(NewEntry);
		Remaining -= AddCount;
		TotalAdded += AddCount;
	}

	return TotalAdded;
}

int32 ULootInventoryComponent::TryAddLootItem(ULootItemDataAsset* ItemData, int32 Quantity)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !IsValid(ItemData) || Quantity <= 0)
	{
		return 0;
	}

	const int32 Added = TryAddLootItemInternal(ItemData, Quantity);
	if (Added > 0)
	{
		RecalculateSummary();
	}

	if (Added < Quantity)
	{
		ClientNotifyInventoryFull(ItemData);
	}

	return Added;
}

bool ULootInventoryComponent::AddLootItem(ULootItemDataAsset* ItemData, int32 Quantity)
{
	return TryAddLootItem(ItemData, Quantity) > 0;
}

int32 ULootInventoryComponent::AddLootItemsWithRemainder(
	const TArray<FLootItemEntry>& Entries,
	TArray<FLootItemEntry>& OutRemainingEntries)
{
	OutRemainingEntries.Reset();

	if (!GetOwner() || !GetOwner()->HasAuthority() || Entries.IsEmpty())
	{
		OutRemainingEntries = Entries;
		return 0;
	}

	int32 TotalAdded = 0;
	ULootItemDataAsset* FirstRejectedItem = nullptr;

	for (const FLootItemEntry& Entry : Entries)
	{
		if (!IsValid(Entry.ItemData) || Entry.Quantity <= 0)
		{
			continue;
		}

		const int32 Added = TryAddLootItemInternal(Entry.ItemData, Entry.Quantity);
		TotalAdded += Added;

		const int32 Leftover = Entry.Quantity - Added;
		if (Leftover > 0)
		{
			FLootItemEntry Remainder;
			Remainder.ItemData = Entry.ItemData;
			Remainder.Quantity = Leftover;
			OutRemainingEntries.Add(Remainder);

			if (!FirstRejectedItem)
			{
				FirstRejectedItem = Entry.ItemData;
			}
		}
	}

	if (TotalAdded > 0)
	{
		RecalculateSummary();
	}

	if (FirstRejectedItem)
	{
		ClientNotifyInventoryFull(FirstRejectedItem);
	}

	return TotalAdded;
}

void ULootInventoryComponent::AddLootItems(const TArray<FLootItemEntry>& Entries)
{
	TArray<FLootItemEntry> UnusedRemainder;
	AddLootItemsWithRemainder(Entries, UnusedRemainder);
}

// ==================== 玩家主动丢弃 & 一键 FFD 整理 ====================

void ULootInventoryComponent::RequestDropItemByInstanceId(int32 InstanceId)
{
	if (InstanceId <= 0 || !CanOwnerModifyInventory())
	{
		return;
	}

	const ATPS_ShootCharacter* OwnerChar = Cast<ATPS_ShootCharacter>(GetOwner());
	if (!IsValid(OwnerChar) || !OwnerChar->IsLocallyControlled())
	{
		return;
	}

	ServerDropItemByInstanceId(InstanceId);
}

void ULootInventoryComponent::ServerDropItemByInstanceId_Implementation(int32 InstanceId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !CanOwnerModifyInventory() || InstanceId <= 0)
	{
		return;
	}

	ATPS_ShootCharacter* OwnerChar = Cast<ATPS_ShootCharacter>(GetOwner());
	UWorld* World = GetWorld();
	ATPS_ShootGameMode* GM = World ? World->GetAuthGameMode<ATPS_ShootGameMode>() : nullptr;
	if (!IsValid(OwnerChar) || !IsValid(GM))
	{
		return;
	}

	const int32 FoundIndex = LootItems.IndexOfByPredicate([InstanceId](const FLootItemEntry& Entry)
	{
		return Entry.InstanceId == InstanceId;
	});

	if (FoundIndex == INDEX_NONE)
	{
		return;
	}

	const FLootItemEntry TargetEntry = LootItems[FoundIndex];
	if (!IsValid(TargetEntry.ItemData))
	{
		return;
	}

	// 若丢弃的是以太之心，直接交由 GameMode 将大金实体贴地掉落（内部会自动调用 RemoveAetherCoreItem 释放网格）。
	if (TargetEntry.ItemData->bIsAetherCore)
	{
		GM->HandlePlayerDroppedAetherCore(OwnerChar);
		return;
	}

	// 事务安全：先由 GameMode 成功生成掉落容器，再从背包删除该条目并释放所占网格。
	if (GM->HandlePlayerDroppedSingleItem(OwnerChar, TargetEntry))
	{
		int32 W = 1;
		int32 H = 1;
		GetItemEffectiveSize(TargetEntry.ItemData, TargetEntry.bRotated, W, H);
		EnsureGridInitialized();
		if (TargetEntry.GridX >= 0 && TargetEntry.GridY >= 0 &&
			TargetEntry.GridX + W <= GridColumns &&
			TargetEntry.GridY + H <= GridRows)
		{
			MarkCells(GridCells, TargetEntry.GridX, TargetEntry.GridY, W, H, INDEX_NONE);
		}

		LootItems.RemoveAt(FoundIndex);
		RecalculateSummary();
	}
}

void ULootInventoryComponent::RequestSortAndRepack()
{
	if (!CanOwnerModifyInventory())
	{
		return;
	}

	const ATPS_ShootCharacter* OwnerChar = Cast<ATPS_ShootCharacter>(GetOwner());
	if (!IsValid(OwnerChar) || !OwnerChar->IsLocallyControlled())
	{
		return;
	}

	ServerSortAndRepack();
}

void ULootInventoryComponent::ServerSortAndRepack_Implementation()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !CanOwnerModifyInventory() || LootItems.Num() <= 1)
	{
		return;
	}

	// First-Fit Decreasing (FFD) 降序启发式装箱：大金优先 -> 面积从大到小 -> 品质从高到低 -> 估值从高到低。
	TArray<FLootItemEntry> SortedItems = LootItems;
	Algo::Sort(SortedItems, [](const FLootItemEntry& A, const FLootItemEntry& B)
	{
		const bool bACore = IsValid(A.ItemData) && A.ItemData->bIsAetherCore;
		const bool bBCore = IsValid(B.ItemData) && B.ItemData->bIsAetherCore;
		if (bACore != bBCore)
		{
			return bACore;
		}

		const int32 AreaA = IsValid(A.ItemData) ? (A.ItemData->GridWidth * A.ItemData->GridHeight) : 0;
		const int32 AreaB = IsValid(B.ItemData) ? (B.ItemData->GridWidth * B.ItemData->GridHeight) : 0;
		if (AreaA != AreaB)
		{
			return AreaA > AreaB;
		}

		const uint8 RarityA = IsValid(A.ItemData) ? static_cast<uint8>(A.ItemData->Rarity) : 0;
		const uint8 RarityB = IsValid(B.ItemData) ? static_cast<uint8>(B.ItemData->Rarity) : 0;
		if (RarityA != RarityB)
		{
			return RarityA > RarityB;
		}

		const int32 ValA = IsValid(A.ItemData) ? (A.ItemData->BaseValue * A.Quantity) : 0;
		const int32 ValB = IsValid(B.ItemData) ? (B.ItemData->BaseValue * B.Quantity) : 0;
		if (ValA != ValB)
		{
			return ValA > ValB;
		}

		return A.InstanceId < B.InstanceId;
	});

	TArray<int32> NewCells;
	NewCells.Init(INDEX_NONE, FMath::Max(1, GridColumns * GridRows));

	// 在临时网格上试排，全部成功才提交，万一出现装箱无解则保持原布局不变（事务安全）。
	for (FLootItemEntry& Entry : SortedItems)
	{
		if (!IsValid(Entry.ItemData) || Entry.Quantity <= 0)
		{
			return;
		}

		int32 FoundX = 0;
		int32 FoundY = 0;
		bool bRotated = false;
		if (!FindFirstFitPosition(NewCells, Entry.ItemData, FoundX, FoundY, bRotated))
		{
			return;
		}

		Entry.GridX = FoundX;
		Entry.GridY = FoundY;
		Entry.bRotated = bRotated;

		int32 W = 1;
		int32 H = 1;
		GetItemEffectiveSize(Entry.ItemData, bRotated, W, H);
		MarkCells(NewCells, FoundX, FoundY, W, H, Entry.InstanceId);
	}

	LootItems = MoveTemp(SortedItems);
	GridCells = MoveTemp(NewCells);
	RecalculateSummary();
}

// ==================== 死亡 / 断线清空导出与同步回调 ====================

bool ULootInventoryComponent::RemoveAetherCoreItem()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}

	const int32 RemovedCount = LootItems.RemoveAll([](const FLootItemEntry& Entry)
	{
		return Entry.ItemData && Entry.ItemData->bIsAetherCore;
	});

	if (RemovedCount > 0)
	{
		RebuildGridOccupancy();
		RecalculateSummary();
		return true;
	}

	return false;
}

TArray<FLootItemEntry> ULootInventoryComponent::ExtractAllItemsForDrop(bool bExcludeAetherCore)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return {};
	}

	TArray<FLootItemEntry> DroppedItems;

	for (const FLootItemEntry& Entry : LootItems)
	{
		if (!IsValid(Entry.ItemData) || Entry.Quantity <= 0)
		{
			continue;
		}
		if (bExcludeAetherCore && Entry.ItemData->bIsAetherCore)
		{
			continue;
		}

		FLootItemEntry CleanEntry;
		CleanEntry.ItemData = Entry.ItemData;
		CleanEntry.Quantity = Entry.Quantity;
		DroppedItems.Add(CleanEntry);
	}

	LootItems.Reset();
	RebuildGridOccupancy();
	RecalculateSummary();
	return DroppedItems;
}

void ULootInventoryComponent::RecalculateSummary()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	const int32 PreviousTotalValue = TotalLootValue;
	TotalLootValue = 0;
	bCarryingAetherCore = false;

	for (const FLootItemEntry& Entry : LootItems)
	{
		if (!IsValid(Entry.ItemData) || Entry.Quantity <= 0)
		{
			continue;
		}

		TotalLootValue += Entry.Quantity * Entry.ItemData->BaseValue;

		if (Entry.ItemData->bIsAetherCore)
		{
			bCarryingAetherCore = true;
		}
	}

	OnInventoryUpdated.Broadcast(TotalLootValue);

	if (AActor* OwnerActor = GetOwner())
	{
		OwnerActor->ForceNetUpdate();
	}

	// 价值变化时通知 GameMode 重评撤离价值门槛（支持玩家已在圈内时队友搜满价值自动触发撤离）。
	if (TotalLootValue != PreviousTotalValue)
	{
		if (UWorld* World = GetWorld())
		{
			if (ATPS_ShootGameMode* GM = World->GetAuthGameMode<ATPS_ShootGameMode>())
			{
				GM->HandleSquadLootValueChanged();
			}
		}
	}
}

void ULootInventoryComponent::OnRep_LootItems()
{
	// 客户端收到最新的 COND_OwnerOnly 清单后本地重建二维占用表，零额外网络带宽。
	RebuildGridOccupancy();
	OnInventoryUpdated.Broadcast(TotalLootValue);
}

void ULootInventoryComponent::OnRep_TotalLootValue()
{
	OnInventoryUpdated.Broadcast(TotalLootValue);
}

void ULootInventoryComponent::ClientNotifyInventoryFull_Implementation(ULootItemDataAsset* RejectedItem)
{
	OnInventoryFull.Broadcast(RejectedItem);
}
