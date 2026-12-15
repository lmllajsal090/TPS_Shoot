// 四人合作大厅的准入、座位与开局裁决。只有房主能发起切图。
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
