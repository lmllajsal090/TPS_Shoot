// Fill out your copyright notice in the Description page of Project Settings.

/**
 * 实现约定：替换观察对象时先解除旧角色及生命组件的委托，再绑定新对象并立即读取当前状态，避免初始复制早于 UI 绑定导致显示缺失。
 */

#include "UI/TPSMainHUD.h"

#include "TPS_ShootCharacter.h"
#include "UI/StateBarWidget.h"
#include "Health/HealthComponent.h"
#include "UI/AmmoWidget.h"
#include "UI/BackpackWidget.h"
#include "UI/CrosshairWidget.h"
#include "UI/ExtractionStatusWidget.h"
#include "UI/InteractionPromptWidget.h"

void UTPSMainHUD::SetObservedCharacter(ATPS_ShootCharacter* Character)
{
	if (ObservedHealthComponent.IsValid())
	{
		ObservedHealthComponent->OnHealthChanged.RemoveDynamic(this, &UTPSMainHUD::HandleHealthChanged);
	}
	ObservedHealthComponent.Reset();
	
	if (ObservedCharacter.IsValid() && EquippedWeaponChangedHandle.IsValid())
	{
		ObservedCharacter->OnEquippedWeaponChanged.Remove(EquippedWeaponChangedHandle);
	}
	EquippedWeaponChangedHandle.Reset();
	ObservedCharacter = Character;

	if (IsValid(Character))
	{
		EquippedWeaponChangedHandle = Character->OnEquippedWeaponChanged.AddUObject(
			this, &UTPSMainHUD::HandleEquippedWeaponChanged);
		
		ObservedHealthComponent=Character->FindComponentByClass<UHealthComponent>();
	}

	// Initialize immediately, even if the weapon replicated before we subscribed.
	HandleEquippedWeaponChanged(IsValid(Character) ? Character->EquippedWeapon.Get() : nullptr);

	if (IsValid(Crosshair))
	{
		Crosshair->SetObservedCharacter(Character);
	}

	if (IsValid(ExtractionStatusWidget))
	{
		ExtractionStatusWidget->SetObservedCharacter(Character);
	}
	if (IsValid(InteractionPromptWidget))
	{
		InteractionPromptWidget->SetObservedCharacter(Character);
	}
	if (IsValid(BackpackWidget))
	{
		BackpackWidget->SetObservedCharacter(Character);
	}
	
	if (ObservedHealthComponent.IsValid())
	{
		ObservedHealthComponent->OnHealthChanged.AddUniqueDynamic(this,&UTPSMainHUD::HandleHealthChanged);
		float CurrentHealth=ObservedHealthComponent->GetCurrentHealth();
		float MaxHealth=ObservedHealthComponent->GetMaxHealth();
		HandleHealthChanged(CurrentHealth,MaxHealth);
	}else
	{
		HandleHealthChanged(0,0);
	}
}

void UTPSMainHUD::HandleHealthChanged(float Current, float Max)
{
	if (StateBarWidget)
	{
		StateBarWidget->UpdateValue(Current,Max);
	}
}

void UTPSMainHUD::HandleEquippedWeaponChanged(AWeaponBase* Weapon)
{
	if (IsValid(AmmoWidget))
	{
		AmmoWidget->SetWeapon(Weapon);
	}
}

void UTPSMainHUD::NativeDestruct()
{
	SetObservedCharacter(nullptr);
	Super::NativeDestruct();
}
