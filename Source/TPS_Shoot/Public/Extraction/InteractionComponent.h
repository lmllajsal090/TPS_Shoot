// Fill out your copyright notice in the Description page of Project Settings.

/**
 * 职责：玩家交互组件（挂载于 ATPS_ShootCharacter），统一负责附近可交互物探测、按住 E 读条、取消及服务端权威执行 RPC。
 *
 * 主要功能：
 * - 本地客户端每 0.1s 球形扫描身边最近且可用的 IInteractableInterface 目标，暴露提示文案与 0~1 读条进度给 HUD。
 * - 通过 ServerStartInteract / ServerCancelInteract / ClientNotifyInteractEnded 三个 RPC 完成双端读条同步、二次权威校验与明确结果回执。
 * - 通过 OnInteractResult 动态多播委托通知 UI 本次交互成功、拒绝或取消；死亡、对局结束与 EndPlay 时统一清理定时器。
 *
 * 职责边界：不绑定具体按键（由 ATPS_ShootCharacter 转发 InteractAction），不写具体开箱/抢大金逻辑（多态分发给各 IInteractableInterface 实现类），
 * 也不直接操作背包或 GameMode。
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "InteractionComponent.generated.h"

class ATPS_ShootCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnInteractResult, AActor*, TargetActor, bool, bSucceeded);

UCLASS(ClassGroup = (Extraction), meta = (BlueprintSpawnableComponent))
class TPS_SHOOT_API UInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInteractionComponent();

	/** 服务端权威返回本次交互结果（成功/失败/取消），供 HUD 立即关闭读条或弹提示 */
	UPROPERTY(BlueprintAssignable, Category = "Extraction|Interact")
	FOnInteractResult OnInteractResult;

	/** 由宿主 BeginPlay 与 PawnClientRestart 调用，确保本地客户端可靠启动 0.1s 探测定时器 */
	void StartDetectTimer();

	/** 本地按下交互键（E）时由宿主调用 */
	void StartInteract();

	/** 本地松开/取消交互键时由宿主调用 */
	void StopInteract();

	/** 死亡、对局结束或组件销毁时统一中止所有本地与服务端交互 */
	void CancelAllInteractions();

	// ==================== HUD & 蓝图只读查询 ====================

	UFUNCTION(BlueprintPure, Category = "Extraction|Interact")
	FText GetFocusedInteractPrompt() const;

	UFUNCTION(BlueprintPure, Category = "Extraction|Interact")
	bool HasFocusedInteractable() const { return FocusedInteractable.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "Extraction|Interact")
	bool IsInteracting() const { return bIsLocallyInteracting; }

	/** 当前本地交互读条进度（0.0 ~ 1.0），供 HUD 读条控件直接读取 */
	UFUNCTION(BlueprintPure, Category = "Extraction|Interact")
	float GetInteractProgress() const;

	// HUD 读取交互中的锁定目标，避免搜箱时提示跳到另一个更近的箱子。
	FText GetHUDInteractPrompt(bool& bOutHold) const;
	float GetHUDInteractSecondsRemaining() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction|Interact", meta = (ClampMin = "50.0"))
	float InteractDetectRadius = 260.f;

	/** 本地客户端探测附近可交互物的刷新间隔（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Extraction|Interact", meta = (ClampMin = "0.02"))
	float InteractDetectInterval = 0.1f;

private:
	ATPS_ShootCharacter* GetOwnerCharacter() const;
	bool IsOwnerLocallyControlled() const;
	bool CanOwnerInteractNow(const ATPS_ShootCharacter* OwnerChar) const;

	void RefreshFocusedInteractable();
	void ScanFocusedInteractable(ATPS_ShootCharacter* OwnerChar);
	void CancelLocalInteraction();

	UFUNCTION(Server, Reliable)
	void ServerStartInteract(AActor* TargetActor);

	UFUNCTION(Server, Reliable)
	void ServerCancelInteract();

	UFUNCTION(Client, Reliable)
	void ClientNotifyInteractEnded(AActor* TargetActor, bool bSucceeded);

	void HandleServerInteractComplete();

	TWeakObjectPtr<AActor> FocusedInteractable;
	TWeakObjectPtr<AActor> LocalInteractingTarget;
	bool bIsLocallyInteracting = false;
	float LocalInteractStartTime = 0.f;
	float LocalInteractDuration = 0.f;

	TWeakObjectPtr<AActor> ServerInteractingTarget;

	FTimerHandle InteractDetectTimerHandle;
	FTimerHandle ServerInteractTimerHandle;
};
