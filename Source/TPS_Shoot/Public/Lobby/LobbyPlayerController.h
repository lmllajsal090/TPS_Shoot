/**
 * 职责：准备室本地玩家的视角控制、大厅 UI 生命周期管理与操作意图上报通道。
 *
 * 主要功能：
 * - BeginPlay 仅在本地控制器绑定场景中的 ALobbyStage 固定相机、创建并显示 WBP_Lobby，并切换为显示光标的 GameAndUI 输入模式。
 * - 同时监听 World->GameStateSetEvent 与覆写 OnRep_PlayerState()，避免远端客户端因 GameState / PlayerState 复制到达乱序导致界面漏刷或按钮灰死。
 * - 收到 ALobbyGameState::OnLobbyChanged 时将 PlayerArray 映射到 4 席座位，同步切换 ALobbyStage 四个本地展示模型的显隐并刷新 ULobbyWidget。
 * - 提供 ServerSetReady / ServerStartGame 两个 Server Reliable RPC，只上报操作意图，身份与权限统一由服务端根据本控制器判定。
 * - 在 PreClientTravel 与 EndPlay 时调用 CloseLobby() 自动移除大厅 UI、解绑委托、隐藏光标并恢复 GameOnly，防止残留进战斗地图。
 *
 * 职责边界：不直接修改座位、准备态或房间阶段（全部交由 ALobbyGameMode 权威修改）；LeaveLobby() 目前暂退回本地扩展地图，待主菜单接入后替换。
 */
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
