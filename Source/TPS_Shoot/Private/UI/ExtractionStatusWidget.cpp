#include "UI/ExtractionStatusWidget.h"

#include "Engine/World.h"
#include "Extraction/TPS_ShootGameState.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "TPS_ShootCharacter.h"

// 汇总当前对局状态供蓝图 HUD 使用：
// bAvailable=GameState 是否有效；PhaseIndex=对局阶段；
// GlobalRemainingSeconds=全局倒计时；ExtractionRemainingSeconds=撤离窗口剩余时间；
// ExtractionProgress=撤离进度(0~1)；ExtractedValue=小队已撤离总价值；
// FailReasonIndex=失败原因枚举；bHasCarrier=场上是否有目标携带者；
// bIsCarrier=本地玩家是否为携带者

void UExtractionStatusWidget::SetObservedCharacter(ATPS_ShootCharacter* Character)
{
	ObservedCharacter = Character;
}

void UExtractionStatusWidget::NativeConstruct()
{
	Super::NativeConstruct();

	UWorld* World = GetWorld();
	const APlayerController* Player = GetOwningPlayer();
	if (World && Player && Player->IsLocalController())
	{
		FTimerManagerTimerParameters Parameters;
		Parameters.bLoop = true;
		Parameters.bMaxOncePerFrame = true;
		World->GetTimerManager().SetTimer(RefreshTimer, this, &UExtractionStatusWidget::RefreshPresentation, 0.05f, Parameters);
		RefreshPresentation();
	}
}

void UExtractionStatusWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
	SetObservedCharacter(nullptr);
	Super::NativeDestruct();
}

void UExtractionStatusWidget::ReadExtractionData(bool& bAvailable, int32& PhaseIndex, float& GlobalRemainingSeconds,
	float& ExtractionRemainingSeconds, float& ExtractionProgress, int32& ExtractedValue,
	int32& FailReasonIndex, bool& bHasCarrier, bool& bIsCarrier) const
{
	const UWorld* World = GetWorld();
	const ATPS_ShootGameState* State = World ? World->GetGameState<ATPS_ShootGameState>() : nullptr;
	bAvailable = IsValid(State);
	PhaseIndex = bAvailable ? static_cast<int32>(State->GetMatchPhase()) : 0;
	GlobalRemainingSeconds = bAvailable ? State->GetRemainingCountdownSeconds() : 0.f;
	ExtractionRemainingSeconds = bAvailable ? State->GetRemainingExtractionSeconds() : 0.f;
	ExtractionProgress = bAvailable ? State->GetExtractionProgress() : 0.f;
	ExtractedValue = bAvailable ? State->GetSquadExtractedTotalValue() : 0;
	FailReasonIndex = bAvailable ? static_cast<int32>(State->GetFailReason()) : 0;
	bHasCarrier = bAvailable && State->HasObjectiveCarrier();
	bIsCarrier = bHasCarrier && State->GetObjectiveCarrier() == ObservedCharacter.Get();
}
