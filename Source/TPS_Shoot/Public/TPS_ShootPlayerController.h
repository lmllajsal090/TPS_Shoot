// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 职责：为本地玩家配置 Enhanced Input 映射及可选的触屏操作界面。
 * 职责边界：不持有角色战斗或生命状态；具体输入响应由玩家角色及其组件处理。
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TPS_ShootPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class UUserWidget;

/**
 *  Basic PlayerController class for a third person game
 *  Manages input mappings
 */
UCLASS(abstract)
class ATPS_ShootPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	const UInputAction* GetToggleBackpackAction() const { return ToggleBackpackAction.Get(); }
	const UInputAction* GetCloseBackpackAction() const { return CloseBackpackAction.Get(); }
	
protected:

	/** Input Mapping Contexts */
	UPROPERTY(EditAnywhere, Category ="Input|Input Mappings")
	TArray<UInputMappingContext*> DefaultMappingContexts;

	/** Input Mapping Contexts */
	UPROPERTY(EditAnywhere, Category="Input|Input Mappings")
	TArray<UInputMappingContext*> MobileExcludedMappingContexts;

	/** 开关背包的 Enhanced Input 动作（在 IMC 中配置，如 Tab） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> ToggleBackpackAction;

	/** 关闭背包的 Enhanced Input 动作（在 IMC 中配置，如 Escape） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> CloseBackpackAction;

	/** Mobile controls widget to spawn */
	UPROPERTY(EditAnywhere, Category="Input|Touch Controls")
	TSubclassOf<UUserWidget> MobileControlsWidgetClass;

	/** Pointer to the mobile controls widget */
	UPROPERTY()
	TObjectPtr<UUserWidget> MobileControlsWidget;

	/** If true, the player will use UMG touch controls even if not playing on mobile platforms */
	UPROPERTY(EditAnywhere, Config, Category = "Input|Touch Controls")
	bool bForceTouchControls = false;

	/** Gameplay initialization */
	virtual void BeginPlay() override;

	/** 玩家断线/离场销毁 Pawn 前的钩子：提前通知 GameMode 安全掉包，早于 GameMode::Logout */
	virtual void PawnLeavingGame() override;

	/** Input mapping context setup */
	virtual void SetupInputComponent() override;

	/** Returns true if the player should use UMG touch controls */
	bool ShouldUseTouchControls() const;

private:
	void ToggleBackpack();
	void CloseBackpack();

};
