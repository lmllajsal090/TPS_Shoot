// 只将大厅数据映射到独立的成员卡和操作控件，样式与状态文案由 UMG 资产提供。
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LobbyWidget.generated.h"

class ALobbyGameState;
class ATPS_ShootPlayerState;
class UButton;
class UTextBlock;
class UWidgetSwitcher;

UCLASS(Abstract)
class TPS_SHOOT_API ULobbySeatWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Refresh(const ATPS_ShootPlayerState* Player);

private:
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> MemberName;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UWidgetSwitcher> MemberStatus;
};

UCLASS(Abstract)
class TPS_SHOOT_API ULobbyWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Refresh(ALobbyGameState& Lobby, const TArray<ATPS_ShootPlayerState*>& Seats);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;

private:
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<ULobbySeatWidget> Seat0;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<ULobbySeatWidget> Seat1;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<ULobbySeatWidget> Seat2;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<ULobbySeatWidget> Seat3;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> ActionButton;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> LeaveButton;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UWidgetSwitcher> ActionLabel;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> Countdown;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> PartySize;

	UFUNCTION()
	void HandleAction();

	UFUNCTION()
	void HandleLeave();

	void RefreshCountdown();
	FTimerHandle CountdownTimer;
};
