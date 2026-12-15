// Copyright Epic Games, Inc. All Rights Reserved.

#include "TPS_ShootGameMode.h"

#include "AI/EnemyAIController.h"
#include "Combat/EnemyCombatComponent.h"
#include "EnemyBase.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Extraction/AetherCoreActor.h"
#include "Extraction/ExtractionZone.h"
#include "Extraction/LootContainerActor.h"
#include "Extraction/LootInventoryComponent.h"
#include "Extraction/LootItemDataAsset.h"
#include "Extraction/TPS_ShootGameState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "TPS_Shoot.h"
#include "TPS_ShootCharacter.h"
#include "TimerManager.h"
#include "TPS_ShootPlayerState.h"

ATPS_ShootGameMode::ATPS_ShootGameMode()
{
	GameStateClass = ATPS_ShootGameState::StaticClass();
	PlayerStateClass = ATPS_ShootPlayerState::StaticClass();
}

void ATPS_ShootGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	bFromLobby = UGameplayStatics::HasOption(Options, TEXT("FromLobby"));
	if (bFromLobby)
	{
		bUseSeamlessTravel = true;
	}
}

void ATPS_ShootGameMode::PreLogin(const FString& Options, const FString& Address,
	const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	// 已在大厅的成员随服务器无缝切图，新的连接才会走这里。
	if (bFromLobby && ErrorMessage.IsEmpty())
	{
		ErrorMessage = TEXT("MatchInProgress");
	}
}

void ATPS_ShootGameMode::BeginPlay()
{
	Super::BeginPlay();

	LootDroppedCharacters.Reset();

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
	GetWorldTimerManager().ClearTimer(ReturnToLobbyTimer);
	Super::EndPlay(EndPlayReason);
}

void ATPS_ShootGameMode::HandlePlayerLeaving(AController* LeavingController, ATPS_ShootCharacter* LeavingCharacter)
{
	if (!HasAuthority() || IsMatchEnded())
	{
		return;
	}

	if (IsValid(LeavingCharacter))
	{
		HandleCharacterLootDrop(LeavingCharacter);

		// 通知锁定该离场玩家的敌人立刻重选视野内的其他存活队友。
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AEnemyAIController> It(World); It; ++It)
			{
				It->ReevaluateTarget(LeavingCharacter);
			}
		}
	}

	if (AreAllPlayersDead(LeavingController))
	{
		FailMatch(EExtractionFailReason::AllPlayersDead);
		return;
	}

	EvaluateExtractionState();
}

void ATPS_ShootGameMode::Logout(AController* Exiting)
{
	// 兜底处理：正常断线已由 PawnLeavingGame 提前掉包（内部幂等）；若存在未走 PawnLeavingGame 的退场路径仍在此补底。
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

	const bool bCountdownRunning = StartOrResumeCountdown();

	if (bCountdownRunning && ExtractionGS->GetMatchPhase() == EExtractionMatchPhase::Exploring)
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

void ATPS_ShootGameMode::HandleSquadLootValueChanged()
{
	if (!HasAuthority() || IsMatchEnded())
	{
		return;
	}

	// 仅在启用了非零价值门槛且尚未进入大金倒计时模式时，价值变动才可能解锁撤离条件。
	if (MinRequiredExtractionValue > 0 && !bRequireAetherCoreToExtract && !bCountdownTriggered)
	{
		EvaluateExtractionState();
	}
}

void ATPS_ShootGameMode::HandlePlayerDied(ATPS_ShootCharacter* DeadCharacter)
{
	if (!HasAuthority() || IsMatchEnded() || !IsValid(DeadCharacter))
	{
		return;
	}

	HandleCharacterLootDrop(DeadCharacter);

	// 玩家阵亡后立即触发敌人重索敌，避免敌人盯着尸体不转火视野内其他存活队友。
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AEnemyAIController> It(World); It; ++It)
		{
			It->ReevaluateTarget(DeadCharacter);
		}
	}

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

	if (bFromLobby)
	{
		ReturnToLobby();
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
		return ExtractionGS->IsMatchEnded();
	}
	return false;
}

void ATPS_ShootGameMode::EvaluateExtractionState()
{
	ATPS_ShootGameState* ExtractionGS = GetExtractionGameState();
	if (!ExtractionGS || ExtractionGS->IsMatchEnded())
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
	if (!IsValid(Character) || LootDroppedCharacters.Contains(Character))
	{
		return;
	}

	// 标记幂等，防止 PawnLeavingGame、Logout、HandleDeath 重复触发掉包。
	LootDroppedCharacters.Add(Character);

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

	// 2. 事务安全掉包：先确认有可掉落物资且成功生成掉落容器，最后再清空玩家背包提交转移。
	ULootInventoryComponent* Inventory = Character->FindComponentByClass<ULootInventoryComponent>();
	if (!IsValid(Inventory) || !Inventory->HasDroppableItems(/*bExcludeAetherCore=*/ true))
	{
		return;
	}

	if (!DeathCrateClass)
	{
		UE_LOG(LogTPS_Shoot, Warning, TEXT("ATPS_ShootGameMode::HandleCharacterLootDrop 跳过生成掉落包：未配置 DeathCrateClass，保留原背包物资。"));
		return;
	}

	ALootContainerActor* DeathCrate = SpawnLootCrateAtLocation(Character, Character->GetActorLocation());
	if (!IsValid(DeathCrate))
	{
		UE_LOG(LogTPS_Shoot, Error, TEXT("ATPS_ShootGameMode::HandleCharacterLootDrop 生成掉落包失败，保留原背包物资。"));
		return;
	}

	// 容器生成成功后再提交清空与转移。
	const TArray<FLootItemEntry> DroppedItems = Inventory->ExtractAllItemsForDrop(/*bExcludeAetherCore=*/ true);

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

ALootContainerActor* ATPS_ShootGameMode::SpawnLootCrateAtLocation(
	const ATPS_ShootCharacter* Character,
	const FVector& OriginLocation) const
{
	UWorld* World = GetWorld();
	if (!World || !DeathCrateClass)
	{
		return nullptr;
	}

	FVector SpawnLocation = OriginLocation;
	const FVector TraceStart = OriginLocation + FVector(0.f, 0.f, 50.f);
	const FVector TraceEnd = OriginLocation - FVector(0.f, 0.f, 500.f);

	FCollisionQueryParams QueryParams;
	if (IsValid(Character))
	{
		QueryParams.AddIgnoredActor(Character);
	}

	FHitResult HitResult;
	if (World->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, ECC_Visibility, QueryParams))
	{
		SpawnLocation = HitResult.ImpactPoint + FVector(0.f, 0.f, DeathCrateGroundOffset);
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	return World->SpawnActor<ALootContainerActor>(
		DeathCrateClass, SpawnLocation, FRotator::ZeroRotator, SpawnParams);
}

bool ATPS_ShootGameMode::HandlePlayerDroppedSingleItem(ATPS_ShootCharacter* Character, const FLootItemEntry& DroppedEntry)
{
	if (!HasAuthority() || IsMatchEnded() || !IsValid(Character) || Character->IsDead() ||
		!IsValid(DroppedEntry.ItemData) || DroppedEntry.Quantity <= 0)
	{
		return false;
	}

	if (!DeathCrateClass)
	{
		UE_LOG(LogTPS_Shoot, Warning, TEXT("ATPS_ShootGameMode::HandlePlayerDroppedSingleItem 失败：未配置 DeathCrateClass。"));
		return false;
	}

	// 主动丢弃时略微落在角色前方 90cm 处，避免与角色胶囊体重叠。
	const FVector DropOrigin = Character->GetActorLocation() + Character->GetActorForwardVector() * 90.f;
	ALootContainerActor* DropCrate = SpawnLootCrateAtLocation(Character, DropOrigin);
	if (!IsValid(DropCrate))
	{
		return false;
	}

	FLootItemEntry CleanEntry;
	CleanEntry.ItemData = DroppedEntry.ItemData;
	CleanEntry.Quantity = DroppedEntry.Quantity;

	const FText ItemTitle = DroppedEntry.ItemData->DisplayName.IsEmpty()
		? NSLOCTEXT("Extraction", "DefaultDroppedItemName", "丢弃物资")
		: DroppedEntry.ItemData->DisplayName;

	DropCrate->InitializeAsDeathCrate({ CleanEntry }, ItemTitle);
	return true;
}

bool ATPS_ShootGameMode::HandlePlayerDroppedAetherCore(ATPS_ShootCharacter* Character)
{
	if (!HasAuthority() || IsMatchEnded() || !IsValid(Character) || Character->IsDead())
	{
		return false;
	}

	if (!ActiveAetherCore.IsValid() || ActiveAetherCore->GetCarrier() != Character)
	{
		return false;
	}

	const FVector DropOrigin = Character->GetActorLocation() + Character->GetActorForwardVector() * 90.f;
	ActiveAetherCore->DropAtLocation(DropOrigin);

	if (ATPS_ShootGameState* ExtractionGS = GetExtractionGameState())
	{
		ExtractionGS->SetObjectiveCarrier(nullptr);

		if (bPauseCountdownWhenDropped && GetWorldTimerManager().IsTimerActive(CountdownTimerHandle))
		{
			PausedCountdownRemaining = ExtractionGS->GetRemainingCountdownSeconds();
			GetWorldTimerManager().ClearTimer(CountdownTimerHandle);
			ExtractionGS->SetCountdownEndServerTime(0.f);
		}
	}

	EvaluateExtractionState();
	return true;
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

bool ATPS_ShootGameMode::StartOrResumeCountdown()
{
	ATPS_ShootGameState* ExtractionGS = GetExtractionGameState();
	if (!ExtractionGS)
	{
		return false;
	}

	// 配置为 0 时明确视为“无倒计时限制”，不进入倒计时阶段也不置 bCountdownTriggered。
	if (ObjectiveCountdownDuration <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	float DurationToRun = 0.f;
	if (!bCountdownTriggered)
	{
		bCountdownTriggered = true;
		DurationToRun = ObjectiveCountdownDuration;
	}
	else if (bPauseCountdownWhenDropped && PausedCountdownRemaining > KINDA_SMALL_NUMBER)
	{
		DurationToRun = PausedCountdownRemaining;
		PausedCountdownRemaining = 0.f;
	}
	else
	{
		// 倒计时已在推进中，无需重置。
		return true;
	}

	const float EndServerTime = static_cast<float>(ExtractionGS->GetServerWorldTimeSeconds()) + DurationToRun;
	ExtractionGS->SetCountdownEndServerTime(EndServerTime);

	GetWorldTimerManager().SetTimer(
		CountdownTimerHandle,
		this,
		&ATPS_ShootGameMode::HandleCountdownExpired,
		DurationToRun,
		false);

	return true;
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

	FinalizeMatch(
		EExtractionMatchPhase::Extracted,
		EExtractionFailReason::None,
		CalculateAliveSquadLootValue());
}

void ATPS_ShootGameMode::FailMatch(EExtractionFailReason Reason)
{
	if (IsMatchEnded())
	{
		return;
	}

	FinalizeMatch(EExtractionMatchPhase::Failed, Reason, 0);
}

void ATPS_ShootGameMode::FinalizeMatch(EExtractionMatchPhase EndPhase, EExtractionFailReason Reason, int32 ExtractedValue)
{
	ClearAllExtractionTimers();

	if (ATPS_ShootGameState* ExtractionGS = GetExtractionGameState())
	{
		if (EndPhase == EExtractionMatchPhase::Failed)
		{
			ExtractionGS->ClearExtractionWindow();
		}
		// 单结构体原子更新，客户端在 OnRep_MatchSummary 中同时获得完整一致的结算结果。
		ExtractionGS->SetMatchSummary(EndPhase, Reason, ExtractedValue);
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (bFromLobby)
	{
		// 留出结算阅读时间，再让整队一起返回大厅。
		GetWorldTimerManager().SetTimer(ReturnToLobbyTimer, this, &ThisClass::ReturnToLobby, 8.f);
	}

	// 权威终止所有玩家的战斗、换弹、切枪、交互与移动，不能仅依赖客户端 UI 屏蔽输入。
	for (TActorIterator<ATPS_ShootCharacter> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			It->HandleMatchEnded();
		}
	}

	// 权威终止所有敌人的当前攻击与 AI 行为树，防止结算界面背景里怪物继续挥砍或追击。
	for (TActorIterator<AEnemyBase> It(World); It; ++It)
	{
		if (AEnemyBase* Enemy = *It)
		{
			if (UEnemyCombatComponent* EnemyCombat = Enemy->GetCombatComponent())
			{
				EnemyCombat->CancelAttack();
			}
			if (AEnemyAIController* EnemyAIC = Cast<AEnemyAIController>(Enemy->GetController()))
			{
				EnemyAIC->StopAI(TEXT("MatchEnded"));
			}
		}
	}
}

void ATPS_ShootGameMode::ReturnToLobby()
{
	if (bFromLobby && IsMatchEnded())
	{
		GetWorldTimerManager().ClearTimer(ReturnToLobbyTimer);
		GetWorld()->ServerTravel(TEXT("/Game/ThirdPerson/Maps/Lvl_Lobby"), true);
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
