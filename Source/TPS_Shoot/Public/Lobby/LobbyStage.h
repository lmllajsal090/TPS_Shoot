/**
 * 职责：准备室关卡（Lvl_Lobby）中的纯表现舞台锚点（继承 ACameraActor，作为固定机位视角目标）。
 *
 * 主要功能：
 * - 在关卡实例上配置 4 个本地待机展示模型（Displays[0..3]），分别对应 0–3 号座位，由本地控制器按座位占用情况控制显隐。
 * - 在关卡实例上指定 LobbyWidgetClass（WBP_Lobby），供 ALobbyPlayerController::BeginPlay 创建大厅界面并确保资产随关卡被 Cook。
 *
 * 职责边界：纯静态场景配置载体，不承载网络复制逻辑，也不生成任何可操控的战斗 Pawn。
 */
#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraActor.h"
#include "LobbyStage.generated.h"

class ASkeletalMeshActor;
class ULobbyWidget;

UCLASS()
class TPS_SHOOT_API ALobbyStage : public ACameraActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditInstanceOnly, Category = "Lobby")
	TArray<TObjectPtr<ASkeletalMeshActor>> Displays;

	UPROPERTY(EditInstanceOnly, Category = "Lobby")
	TSubclassOf<ULobbyWidget> LobbyWidgetClass;
};
