/**
 * 职责：准备室纯客户端 UMG 视图基类（ULobbySeatWidget 单席卡片 + ULobbyWidget 整屏面板），样式与文案由 WBP_LobbySeat / WBP_Lobby 蓝图提供。
 *
 * 主要功能：
 * - ULobbySeatWidget：根据传入的 ATPS_ShootPlayerState 刷新玩家名称与状态切换器（空位 / 房主 / 待准备 / 已准备）。
 * - ULobbyWidget：无状态接收 ALobbyGameState 与 4 席指针数组，统一刷新 4 张席位卡、人数统计、主按钮启用态与文案切换。
 * - 进入 Starting 阶段时启动 0.1s 本地定时器读取 ALobbyGameState::GetSecondsRemaining() 刷新倒计时显示，并在 NativeDestruct 清理定时器。
 * - 点击主按钮 / 离开按钮仅转发意图至 ALobbyPlayerController（ServerStartGame / ServerSetReady / LeaveLobby）。
 *
 * 职责边界：不直接持有或修改网络状态，不自行决定开局条件，也不在本地做权限裁决。
 */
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
