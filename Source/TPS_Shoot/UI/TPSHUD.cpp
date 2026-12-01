// Fill out your copyright notice in the Description page of Project Settings.

/**
 * 实现约定：HUD 仅为本地控制器创建，绑定 Pawn 变化通知后立即初始化当前 Pawn；结束时先清空 Widget 的观察对象、解除委托，再移除界面。
 */

#include "UI/TPSHUD.h"

#include "GameFramework/PlayerController.h"
#include "TPS_ShootCharacter.h"
#include "UI/TPSMainHUD.h"

void ATPSHUD::BeginPlay()
{
	Super::BeginPlay();

	APlayerController* PC = GetOwningPlayerController();
	if (!IsValid(PC) || !PC->IsLocalController() || !MainHUDClass)
	{
		return;
	}

	if (!IsValid(MainHUD))
	{
		MainHUD = CreateWidget<UTPSMainHUD>(PC, MainHUDClass);
		if (!IsValid(MainHUD))
		{
			return;
		}

		MainHUD->AddToViewport();
	}

	// Listen for future Pawn changes, then initialize from the current Pawn.
	PC->OnPossessedPawnChanged.AddUniqueDynamic(this, &ATPSHUD::OnPossessedPawnChanged);
	OnPossessedPawnChanged(nullptr, PC->GetPawn());
}

void ATPSHUD::OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	if (IsValid(MainHUD))
	{
		MainHUD->SetObservedCharacter(Cast<ATPS_ShootCharacter>(NewPawn));
	}
}

void ATPSHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (APlayerController* PC = GetOwningPlayerController(); IsValid(PC))
	{
		PC->OnPossessedPawnChanged.RemoveDynamic(this, &ATPSHUD::OnPossessedPawnChanged);
	}

	if (IsValid(MainHUD))
	{
		// Clear child Widget data bindings before removing the HUD.
		MainHUD->SetObservedCharacter(nullptr);
		MainHUD->RemoveFromParent();
		MainHUD = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}
