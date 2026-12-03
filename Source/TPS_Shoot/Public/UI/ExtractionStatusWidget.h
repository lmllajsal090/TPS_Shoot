#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ExtractionStatusWidget.generated.h"

class ATPS_ShootCharacter;

/** 为撤离面板读取对局阶段、计时与结算数据。布局和样式由子蓝图负责。 */
UCLASS(Abstract)
class TPS_SHOOT_API UExtractionStatusWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetObservedCharacter(ATPS_ShootCharacter* Character);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "HUD|Extraction")
	void ReadExtractionData(bool& bAvailable, int32& PhaseIndex, float& GlobalRemainingSeconds,
		float& ExtractionRemainingSeconds, float& ExtractionProgress, int32& ExtractedValue,
		int32& FailReasonIndex, bool& bHasCarrier, bool& bIsCarrier) const;

	/** 子蓝图在刷新时读取一次数据，再更新可见性、文字和进度条。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "HUD|Presentation")
	void RefreshPresentation();

private:
	TWeakObjectPtr<ATPS_ShootCharacter> ObservedCharacter;
	FTimerHandle RefreshTimer;
};
