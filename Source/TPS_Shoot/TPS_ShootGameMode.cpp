// Copyright Epic Games, Inc. All Rights Reserved.

#include "TPS_ShootGameMode.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Extraction/AetherCoreActor.h"
#include "Extraction/ExtractionZone.h"
#include "Extraction/LootContainerActor.h"
#include "Extraction/LootInventoryComponent.h"
#include "Extraction/TPS_ShootGameState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "TPS_ShootCharacter.h"
#include "TimerManager.h"

ATPS_ShootGameMode::ATPS_ShootGameMode()
{
	GameStateClass = ATPS_ShootGameState::StaticClass();
}

void ATPS_ShootGameMode::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	RegisteredZones.Reset();
	for (TActorIterator<AExtractionZone> It(World); It; ++It)
	{
		RegisteredZones.Add(*It);
	}

	for (TActorIterator<AAetherCoreActor> It(World); It; ++It)
	{
		ActiveAetherCore = *It;
		break;
	}
}

void ATPS_ShootGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearAllExtractionTimers();
	Super::EndPlay(EndPlayReason);
}

void ATPS_ShootGameMode::Logout(AController* Exiting)
{
	// 必须在 Super::Logout 之前读取 Pawn 并完成掉包，防止离场销毁导致大金和物资永久丢失。
	if (IsValid(Exiting) && !IsMatchEnded())
	{
		if (ATPS_ShootCharacter* ExitingChar = Cast<ATPS_ShootCharacter>(Exiting->GetPawn()))
		{
			HandleCharacterLootDrop(ExitingChar);
		}
	}

	Super::Logout(Exiting);

	if (!IsMatchEnded())
	{
		if (AreAllPlayersDead(Exiting))
		{
			FailMatch(EExtractionFailReason::AllPlayersDead);
		}
		else
		{
			EvaluateExtractionState();
		}
	}
}

void ATPS_ShootGameMode::HandleAetherCorePickedUp(AAetherCoreActor* CoreActor, ATPS_ShootCharacter* Picker)
{
	if (!HasAuthority() || IsMatchEnded() || !IsValid(CoreActor) || !IsValid(Picker))
	{
		return;
	}

	ATPS_ShootGameState* ExtractionGS = GetExtractionGameState();
	if (!ExtractionGS)
	{
		return;
	}

	ActiveAetherCore = CoreActor;
	ExtractionGS->SetObjectiveCarrier(Picker);

	StartOrResumeCountdown();

	if (ExtractionGS->GetMatchPhase() == EExtractionMatchPhase::Exploring)
	{
		ExtractionGS->SetMatchPhase(EExtractionMatchPhase::CountdownActive);
	}

	EvaluateExtractionState();
}

void ATPS_ShootGameMode::HandleExtractionZoneOccupancyChanged(AExtractionZone* Zone)
{
	if (!HasAuthority() || IsMatchEnded())
	{
		return;
	}

	if (IsValid(Zone))
	{
		RegisteredZones.AddUnique(Zone);
	}

	EvaluateExtractionState();
}

void ATPS_ShootGameMode::HandlePlayerDied(ATPS_ShootCharacter* DeadCharacter)
{
	if (!HasAuthority() || IsMatchEnded() || !IsValid(DeadCharacter))
	{
		return;
	}

	HandleCharacterLootDrop(DeadCharacter);

	if (AreAllPlayersDead())
	{
		FailMatch(EExtractionFailReason::AllPlayersDead);
		return;
	}

	EvaluateExtractionState();
}

void ATPS_ShootGameMode::RestartExtractionMatch()
{
	if (!HasAuthority())
	{
		return;
	}

	ClearAllExtractionTimers();

	if (UWorld* World = GetWorld())
	{
		const FString CurrentLevelName = UGameplayStatics::GetCurrentLevelName(this, true);
		if (!CurrentLevelName.IsEmpty())
		{
			World->ServerTravel(CurrentLevelName + TEXT("?listen"));
		}
	}
}

ATPS_ShootGameState* ATPS_ShootGameMode::GetExtractionGameState() const
{
	return GetGameState<ATPS_ShootGameState>();
}

bool ATPS_ShootGameMode::IsMatchEnded() const
{
	if (const ATPS_ShootGameState* ExtractionGS = GetExtractionGameState())
	{
		const EExtractionMatchPhase Phase = ExtractionGS->GetMatchPhase();
		return Phase == EExtractionMatchPhase::Extracted || Phase == EExtractionMatchPhase::Failed;
	}
	return false;
}

void ATPS_ShootGameMode::EvaluateExtractionState()
{
	ATPS_ShootGameState* ExtractionGS = GetExtractionGameState();
	if (!ExtractionGS || IsMatchEnded())
	{
		return;
	}

	bool bCanExtractNow = false;

	// 一旦触发以太之心警报（或配置强制携带大金），必须由持有人亲自进圈才允许撤离。
	if (bRequireAetherCoreToExtract || bCountdownTriggered)
	{
		const ATPS_ShootCharacter* Carrier = ExtractionGS->GetObjectiveCarrier();
		bCanExtractNow = IsValid(Carrier) && !Carrier->IsDead() && IsCharacterInsideAnyZone(Carrier);
	}
	else
	{
		bCanExtractNow = HasAnyAlivePlayerInAnyZone()
			&& CalculateAliveSquadLootValue() >= MinRequiredExtractionValue;
	}

	const EExtractionMatchPhase CurrentPhase = ExtractionGS->GetMatchPhase();

	if (bCanExtractNow)
	{
		if (CurrentPhase == EExtractionMatchPhase::Extracting)
		{
			return;
		}

		if (ExtractionHoldDuration <= KINDA_SMALL_NUMBER)
		{
			CompleteExtraction();
			return;
		}

		const float EndServerTime = static_cast<float>(ExtractionGS->GetServerWorldTimeSeconds()) + ExtractionHoldDuration;
		ExtractionGS->SetExtractionWindow(EndServerTime, ExtractionHoldDuration);
		ExtractionGS->SetMatchPhase(EExtractionMatchPhase::Extracting);

		GetWorldTimerManager().SetTimer(
			ExtractionTimerHandle,
			this,
			&ATPS_ShootGameMode::CompleteExtraction,
			ExtractionHoldDuration,
			false);
	}
	else if (CurrentPhase == EExtractionMatchPhase::Extracting)
	{
		GetWorldTimerManager().ClearTimer(ExtractionTimerHandle);
		ExtractionGS->ClearExtractionWindow();

		const EExtractionMatchPhase FallbackPhase = bCountdownTriggered
			? EExtractionMatchPhase::CountdownActive
			: EExtractionMatchPhase::Exploring;
		ExtractionGS->SetMatchPhase(FallbackPhase);
	}
}

void ATPS_ShootGameMode::HandleCharacterLootDrop(ATPS_ShootCharacter* Character)
{
	if (!IsValid(Character))
	{
		return;
	}

	ATPS_ShootGameState* ExtractionGS = GetExtractionGameState();

	// 1. 若该角色携带以太之心，先独立贴地掉落大金，并按配置决定是否暂停全局倒计时。
	if (ActiveAetherCore.IsValid() && ActiveAetherCore->GetCarrier() == Character)
	{
		ActiveAetherCore->DropAtLocation(Character->GetActorLocation());

		if (ExtractionGS)
		{
			ExtractionGS->SetObjectiveCarrier(nullptr);

			if (bPauseCountdownWhenDropped && GetWorldTimerManager().IsTimerActive(CountdownTimerHandle))
			{
				PausedCountdownRemaining = ExtractionGS->GetRemainingCountdownSeconds();
				GetWorldTimerManager().ClearTimer(CountdownTimerHandle);
				ExtractionGS->SetCountdownEndServerTime(0.f);
			}
		}
	}

	// 2. 导出常规战利品并生成可舔的阵亡掉落包。
	ULootInventoryComponent* Inventory = Character->FindComponentByClass<ULootInventoryComponent>();
	if (!IsValid(Inventory))
	{
		return;
	}

	const TArray<FLootItemEntry> DroppedItems = Inventory->ExtractAllItemsForDrop(/*bExcludeAetherCore=*/ true);
	if (DroppedItems.IsEmpty() || !DeathCrateClass)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FVector SpawnLocation = Character->GetActorLocation();
	const FVector TraceStart = SpawnLocation + FVector(0.f, 0.f, 50.f);
	const FVector TraceEnd = SpawnLocation - FVector(0.f, 0.f, 500.f);

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(Character);

	FHitResult HitResult;
	if (World->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, ECC_Visibility, QueryParams))
	{
		SpawnLocation = HitResult.ImpactPoint + FVector(0.f, 0.f, DeathCrateGroundOffset);
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	if (ALootContainerActor* DeathCrate = World->SpawnActor<ALootContainerActor>(
		DeathCrateClass, SpawnLocation, FRotator::ZeroRotator, SpawnParams))
	{
		FText CrateName = NSLOCTEXT("Extraction", "DefaultDeathCrateName", "阵亡战利品包");
		if (const APlayerState* PS = Character->GetPlayerState())
		{
			const FString PlayerName = PS->GetPlayerName();
			if (!PlayerName.IsEmpty())
			{
				CrateName = FText::Format(
					NSLOCTEXT("Extraction", "PlayerDeathCrateName", "{0} 的战利品包"),
					FText::FromString(PlayerName));
			}
		}

		DeathCrate->InitializeAsDeathCrate(DroppedItems, CrateName);
	}
}

bool ATPS_ShootGameMode::AreAllPlayersDead(const AController* ExcludedController) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	int32 ActivePlayerCount = 0;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (!IsValid(PC) || PC == ExcludedController)
		{
			continue;
		}

		++ActivePlayerCount;
		const ATPS_ShootCharacter* PlayerChar = Cast<ATPS_ShootCharacter>(PC->GetPawn());
		if (IsValid(PlayerChar) && !PlayerChar->IsDead())
		{
			return false;
		}
	}

	return ActivePlayerCount > 0;
}

int32 ATPS_ShootGameMode::CalculateAliveSquadLootValue() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}

	int32 TotalValue = 0;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (!IsValid(PC))
		{
			continue;
		}

		const ATPS_ShootCharacter* PlayerChar = Cast<ATPS_ShootCharacter>(PC->GetPawn());
		if (!IsValid(PlayerChar) || PlayerChar->IsDead())
		{
			continue;
		}

		if (const ULootInventoryComponent* Inventory = PlayerChar->FindComponentByClass<ULootInventoryComponent>())
		{
			TotalValue += Inventory->GetTotalLootValue();
		}
	}

	return TotalValue;
}

bool ATPS_ShootGameMode::IsCharacterInsideAnyZone(const ATPS_ShootCharacter* Character) const
{
	if (!IsValid(Character) || Character->IsDead())
	{
		return false;
	}

	for (const TWeakObjectPtr<AExtractionZone>& WeakZone : RegisteredZones)
	{
		if (const AExtractionZone* Zone = WeakZone.Get())
		{
			if (Zone->IsCharacterInside(Character))
			{
				return true;
			}
		}
	}

	return false;
}

bool ATPS_ShootGameMode::HasAnyAlivePlayerInAnyZone() const
{
	for (const TWeakObjectPtr<AExtractionZone>& WeakZone : RegisteredZones)
	{
		if (const AExtractionZone* Zone = WeakZone.Get())
		{
			if (Zone->HasAnyAlivePlayerInside())
			{
				return true;
			}
		}
	}

	return false;
}

void ATPS_ShootGameMode::StartOrResumeCountdown()
{
	ATPS_ShootGameState* ExtractionGS = GetExtractionGameState();
	if (!ExtractionGS)
	{
		return;
	}

	float DurationToRun = 0.f;
	if (!bCountdownTriggered)
	{
		bCountdownTriggered = true;
		DurationToRun = ObjectiveCountdownDuration;
	}
	else if (bPauseCountdownWhenDropped && PausedCountdownRemaining > 0.f)
	{
		DurationToRun = PausedCountdownRemaining;
		PausedCountdownRemaining = 0.f;
	}
	else
	{
		// 倒计时已在推进中，无需重置。
		return;
	}

	if (DurationToRun <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const float EndServerTime = static_cast<float>(ExtractionGS->GetServerWorldTimeSeconds()) + DurationToRun;
	ExtractionGS->SetCountdownEndServerTime(EndServerTime);

	GetWorldTimerManager().SetTimer(
		CountdownTimerHandle,
		this,
		&ATPS_ShootGameMode::HandleCountdownExpired,
		DurationToRun,
		false);
}

void ATPS_ShootGameMode::HandleCountdownExpired()
{
	if (IsMatchEnded())
	{
		return;
	}

	FailMatch(EExtractionFailReason::CountdownExpired);
}

void ATPS_ShootGameMode::CompleteExtraction()
{
	if (IsMatchEnded())
	{
		return;
	}

	ClearAllExtractionTimers();

	if (ATPS_ShootGameState* ExtractionGS = GetExtractionGameState())
	{
		// 先写入带出总价值再切换阶段，确保客户端在 OnRep_MatchPhase 收到时总价值已同包同步完成。
		ExtractionGS->SetSquadExtractedTotalValue(CalculateAliveSquadLootValue());
		ExtractionGS->SetMatchPhase(EExtractionMatchPhase::Extracted);
	}
}

void ATPS_ShootGameMode::FailMatch(EExtractionFailReason Reason)
{
	if (IsMatchEnded())
	{
		return;
	}

	ClearAllExtractionTimers();

	if (ATPS_ShootGameState* ExtractionGS = GetExtractionGameState())
	{
		ExtractionGS->ClearExtractionWindow();
		ExtractionGS->SetSquadExtractedTotalValue(0);
		ExtractionGS->SetMatchPhase(EExtractionMatchPhase::Failed, Reason);
	}
}

void ATPS_ShootGameMode::ClearAllExtractionTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CountdownTimerHandle);
		World->GetTimerManager().ClearTimer(ExtractionTimerHandle);
	}
}
