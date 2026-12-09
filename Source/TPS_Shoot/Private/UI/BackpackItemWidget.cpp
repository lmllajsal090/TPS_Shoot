#include "UI/BackpackItemWidget.h"

#include "Components/Button.h"
#include "Extraction/LootItemDataAsset.h"
#include "UI/BackpackWidget.h"

void UBackpackItemWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (SelectButton)
	{
		SelectButton->OnClicked.AddUniqueDynamic(this, &UBackpackItemWidget::HandleClicked);
	}
}

void UBackpackItemWidget::SetEntry(UBackpackWidget* Backpack, const FLootItemEntry& Entry, bool bSelected)
{
	ParentBackpack = Backpack;
	InstanceId = Entry.InstanceId;
	if (const ULootItemDataAsset* Data = Entry.ItemData.Get(); IsValid(Data))
	{
		UpdateEntry(Data->DisplayName, Data->Icon.Get(), static_cast<int32>(Data->Rarity),
			Entry.Quantity, Entry.bRotated, bSelected);
	}
}

void UBackpackItemWidget::HandleClicked()
{
	if (UBackpackWidget* Backpack = ParentBackpack.Get())
	{
		Backpack->SelectItem(InstanceId);
	}
}
