// 固定镜头及四个本地展示位。预览模型只播放待机动画，不生成战斗 Pawn。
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
