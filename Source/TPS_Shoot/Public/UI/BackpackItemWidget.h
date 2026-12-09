#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Extraction/ExtractionTypes.h"
#include "BackpackItemWidget.generated.h"

class UBackpackWidget;
class UButton;
class UTexture2D;

/** 将单个背包条目的数据交给蓝图，并把点击转发给背包面板。 */
UCLASS(Abstract)
class TPS_SHOOT_API UBackpackItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Backpack")
	void SetEntry(UBackpackWidget* Backpack, const FLootItemEntry& Entry, bool bSelected);

protected:
	virtual void NativeOnInitialized() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Backpack")
	void UpdateEntry(const FText& ItemName, UTexture2D* Icon, int32 RarityIndex,
		int32 Quantity, bool bRotated, bool bSelected);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> SelectButton;

private:
	UFUNCTION()
	void HandleClicked();

	TWeakObjectPtr<UBackpackWidget> ParentBackpack;
	int32 InstanceId = INDEX_NONE;
};
