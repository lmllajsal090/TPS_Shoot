/**
 * 职责：统一的可交互物多态契约，让物资箱、阵亡舔包、以太之心及后续补给点共用同一套按 E 交互与读条流程。
 *
 * 调用者与实现者约定：
 * - 调用者（ATPS_ShootCharacter）：客户端调用 CanInteract/GetInteractPrompt/GetInteractDuration 驱动提示与本地读条，服务端到时二次校验后调用 ServerExecuteInteract。
 * - 实现者（ALootContainerActor / AAetherCoreActor 等）：必须在 ServerExecuteInteract 内做服务端原子校验，并将各自的特殊通信（如大金触发倒计时）封装在实现类内部。
 *
 * 职责边界：不关心具体物品存储、对局阶段或 UI 样式，仅定义交互双方通信接口。
 */

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "InteractableInterface.generated.h"

class ATPS_ShootCharacter;

UINTERFACE(MinimalAPI, BlueprintType)
class UInteractableInterface : public UInterface
{
	GENERATED_BODY()
};

class TPS_SHOOT_API IInteractableInterface
{
	GENERATED_BODY()

public:
	/** 是否允许该角色当前交互（客户端用于显示提示，服务端用于权威二次校验） */
	virtual bool CanInteract(const ATPS_ShootCharacter* Interactor) const = 0;

	/** HUD 显示的提示文案，如 "搜索加密箱" / "夺取以太之心" */
	virtual FText GetInteractPrompt(const ATPS_ShootCharacter* Interactor) const = 0;

	/** 交互所需读条时长（0 = 瞬间完成，>0 = 读条搜索） */
	virtual float GetInteractDuration() const { return 0.f; }

	/** 仅服务端在校验通过/读条完成后调用 */
	virtual bool ServerExecuteInteract(ATPS_ShootCharacter* Interactor) = 0;
};