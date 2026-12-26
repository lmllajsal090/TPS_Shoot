/**
 * 职责：四人合作准备室（Lvl_Lobby）的服务端权威裁判（仅运行于 Listen Server）。
 *
 * 主要功能：
 * - 通过 PreLogin + InitNewPlayer 双重校验准入：满员返回 LobbyFull，倒计时或切图锁定期间返回 LobbyLocked。
 * - 通过 GenericPlayerInitialization 统一处理首次连入与无缝回厅分座（房主固定 0 号位并自动准备，队员占 1–3 号位或沿用回厅旧座位）。
 * - 受理队员准备切换与房主开局请求，全员就绪后启动 3 秒服务端倒计时；期间有人 Logout 立即取消倒计时并保持其余座位不变。
 * - 倒计时结束二次复核通过后，调用 ServerTravel("/Game/ThirdPerson/Maps/Lvl_SciFiExtraction_Expanded?FromLobby", true) 整队无缝进局。
 *
 * 职责边界：大厅不生成战斗 Pawn（DefaultPawnClass = nullptr），不操作相机或 UMG 界面，也不负责主菜单建房/加房流程。
 */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LobbyGameMode.generated.h"

UCLASS()
class TPS_SHOOT_API ALobbyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALobbyGameMode();

	virtual void PreLogin(const FString& Options, const FString& Address,
		const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual FString InitNewPlayer(APlayerController* NewPlayer, const FUniqueNetIdRepl& UniqueId,
		const FString& Options, const FString& Portal) override;
	virtual void GenericPlayerInitialization(AController* Controller) override;
	virtual void Logout(AController* Exiting) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	void HandlePlayerReadyChanged(APlayerController& Player, bool bReady);
	void TryStartGame(APlayerController& Requester);

private:
	int32 FindAvailableSlot(const APlayerState* Ignore) const;
	FString CheckAdmission() const;
	bool CanStartGame() const;
	void FinishCountdown();
	void CancelCountdown();
	FTimerHandle CountdownTimer;
};
