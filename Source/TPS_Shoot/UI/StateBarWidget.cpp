// Fill out your copyright notice in the Description page of Project Settings.

/**
 * 实现约定：对输入值和百分比做边界处理，首次有效数据或无效最大值立即刷新。后续变化由 BlueprintNativeEvent 决定是否使用插值，默认实现直接更新进度条。
 */


#include "UI/StateBarWidget.h"

#include "Components/ProgressBar.h"


void UStateBarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	
	RefreshDisplay(true);
}


void UStateBarWidget::UpdateValue(float CurrentValue, float MaxValue)
{
	MaxHealth =FMath::Max(MaxValue, 0.f);

	CurrentHealth = FMath::Clamp(CurrentValue, 0.f, MaxHealth);

	const bool bImmediate = !bHasValidValue || MaxHealth <= 0.f;
	bHasValidValue = MaxHealth > 0.f;
	RefreshDisplay(bImmediate);
}

float UStateBarWidget::GetPercent() const
{
	if (MaxHealth <= 0.f)
	{
		return 0.f;
	}

	return FMath::Clamp(CurrentHealth / MaxHealth,0.f,1.f);
}

void UStateBarWidget::RefreshDisplay(bool bImmediate)
{
	OnPercentChanged(GetPercent(), bImmediate);
}

void UStateBarWidget::OnPercentChanged_Implementation(float TargetPercent, bool bImmediate)
{
	if (IsValid(HealthProgressBar))
	{
		HealthProgressBar->SetPercent(TargetPercent);
	}
}