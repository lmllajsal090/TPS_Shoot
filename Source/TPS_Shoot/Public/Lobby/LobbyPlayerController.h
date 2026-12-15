// 大厅本地视角与输入。请求仅带操作意图，服务端从控制器确定玩家身份。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "LobbyPlayerController.generated.h"

class ALobbyStage;
class ALobbyGameState;
class ULobbyWidget;

UCLASS()
class TPS_SHOOT_API ALobbyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ALobbyPlayerController();

	UFUNCTION(Server, Reliable)
	void ServerSetReady(bool bReady);

	UFUNCTION(Server, Reliable)
	void ServerStartGame();

	void LeaveLobby();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void OnRep_PlayerState() override;
	virtual void PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bSeamlessTravel) override;

private:
	void BindLobby(AGameStateBase* State);
	void RefreshLobby();
	void CloseLobby();

	UPROPERTY(Transient)
	TObjectPtr<ULobbyWidget> Panel;

	TWeakObjectPtr<ALobbyStage> Stage;
	TWeakObjectPtr<ALobbyGameState> BoundLobby;
};
