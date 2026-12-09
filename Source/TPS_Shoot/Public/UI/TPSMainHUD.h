// Fill out your copyright notice in the Description page of Project Settings.

/**
 * 职责：主 HUD 容器，装配独立 UI 子 Widget，并在角色切换时连接它们的数据源。
 * 职责边界：负责初始化、观察和解除绑定，不修改武器或生命值状态，也不承担网络复制。
 */

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TPSMainHUD.generated.h"

class UHealthComponent;
class UStateBarWidget;
class ATPS_ShootCharacter;
class AWeaponBase;
class UCrosshairWidget;
class UAmmoWidget;
class UExtractionStatusWidget;
class UInteractionPromptWidget;
class UBackpackWidget;

UCLASS()
class TPS_SHOOT_API UTPSMainHUD : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UAmmoWidget> AmmoWidget;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCrosshairWidget> Crosshair;
	
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UStateBarWidget> StateBarWidget;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UExtractionStatusWidget> ExtractionStatusWidget;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UInteractionPromptWidget> InteractionPromptWidget;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBackpackWidget> BackpackWidget;

	UFUNCTION()
	void SetObservedCharacter(ATPS_ShootCharacter* Character);
	
	UFUNCTION()
	void HandleHealthChanged(float Current, float Max);

protected:
	virtual void NativeDestruct() override;

private:
	void HandleEquippedWeaponChanged(AWeaponBase* Weapon);

	UPROPERTY(Transient)
	TWeakObjectPtr<ATPS_ShootCharacter> ObservedCharacter;
	
	UPROPERTY(Transient)
	TWeakObjectPtr<UHealthComponent> ObservedHealthComponent;
	
	FDelegateHandle EquippedWeaponChangedHandle;
};
