#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InteractionPromptWidget.generated.h"

class ATPS_ShootCharacter;
class UInteractionComponent;

/** 本地交互提示的数据与搜刮反馈绑定。布局和样式由子蓝图负责。 */
UCLASS(Abstract)
class TPS_SHOOT_API UInteractionPromptWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetObservedCharacter(ATPS_ShootCharacter* Character);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "HUD|Interaction")
	void ReadInteractionData(FText& Prompt, FText& InputKey, bool& bHold, bool& bInteracting,
		float& Progress, float& RemainingSeconds, float& SecondsSinceLootSuccess) const;

	/** 子蓝图在刷新时读取一次数据，再更新可见性、文字和进度条。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "HUD|Presentation")
	void RefreshPresentation();

private:
	TWeakObjectPtr<ATPS_ShootCharacter> ObservedCharacter;
	FTimerHandle RefreshTimer;
	UFUNCTION()
	void HandleInteractResult(AActor* TargetActor, bool bSucceeded);

	TWeakObjectPtr<UInteractionComponent> ObservedInteractionComponent;
	double LastLootSuccessTime = -1.0;
};
