#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/CanvasPanelSlot.h"
#include "Extraction/ExtractionTypes.h"
#include "BackpackWidget.generated.h"

class APlayerController;
class ATPS_ShootCharacter;
class ATPS_ShootGameState;
class UButton;
class UHealthComponent;
class ULootInventoryComponent;

/** 连接本地背包数据、选择及输入生命周期。格子、物品和按钮的表现由 Widget Blueprint 绘制。 */
UCLASS(Abstract)
class TPS_SHOOT_API UBackpackWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	explicit UBackpackWidget(const FObjectInitializer& ObjectInitializer);

	void SetObservedCharacter(ATPS_ShootCharacter* Character);
	void ToggleBackpack();
	void SelectItem(int32 InstanceId);

	UFUNCTION(BlueprintCallable, Category = "Backpack")
	void CloseBackpack();

	UFUNCTION(BlueprintCallable, Category = "Backpack")
	void SortItems();

	UFUNCTION(BlueprintCallable, Category = "Backpack")
	void DropSelectedItem();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Backpack")
	void UpdateOpenState(bool bOpen);

	UFUNCTION(BlueprintImplementableEvent, Category = "Backpack")
	void ResetGridCells();

	UFUNCTION(BlueprintImplementableEvent, Category = "Backpack")
	void AddGridCell(FAnchors CellBounds);

	UFUNCTION(BlueprintImplementableEvent, Category = "Backpack")
	void UpdateGridSummary(int32 UsedCells, int32 TotalCells, int32 TotalValue, bool bHasItems);

	UFUNCTION(BlueprintImplementableEvent, Category = "Backpack")
	void AddGridItem(const FLootItemEntry& Entry, FAnchors ItemBounds, bool bSelected);

	UFUNCTION(BlueprintImplementableEvent, Category = "Backpack")
	void UpdateSelectedItem(bool bSelected, const FText& ItemName, int32 Quantity, int64 StackValue);

	UFUNCTION(BlueprintImplementableEvent, Category = "Backpack")
	void UpdateFullNotice(bool bShow);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> CloseButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> SortButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> DropButton;

private:
	bool CanUseBackpack(const APlayerController* Player, const ATPS_ShootCharacter* Character) const;
	bool IsBackpackCloseKey(const FKey& Key) const;
	void EnsureMatchStateBound();
	void BuildGrid();
	void RefreshItems();

	UFUNCTION()
	void HandleInventoryUpdated(int32 TotalValue);

	UFUNCTION()
	void HandleInventoryFull(ULootItemDataAsset* RejectedItem);

	UFUNCTION()
	void HandleMatchPhaseChanged(EExtractionMatchPhase Phase, EExtractionFailReason FailReason);

	TWeakObjectPtr<ATPS_ShootCharacter> ObservedCharacter;
	TWeakObjectPtr<ULootInventoryComponent> Inventory;
	TWeakObjectPtr<UHealthComponent> Health;
	TWeakObjectPtr<ATPS_ShootGameState> MatchState;
	int32 SelectedInstanceId = INDEX_NONE;
	bool bIsOpen = false;
	bool bInventoryFull = false;
	bool bPreviousMouseVisibility = false;
};
