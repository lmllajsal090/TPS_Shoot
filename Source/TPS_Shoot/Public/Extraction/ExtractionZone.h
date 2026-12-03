/**
 * 职责：撤离点区域检测 Actor，仅在服务端追踪圈内玩家进出并主动上报 ATPS_ShootGameMode。
 *
 * 主要功能：
 * - 碰撞通道仅响应 ECC_Pawn（忽略子弹等无关物体），用 TWeakObjectPtr 集合防玩家断线产生野指针。
 * - 对外提供 IsCharacterInside / HasAnyAlivePlayerInside / GetAlivePlayersInside 等只读查询。
 *
 * 职责边界：只管“圈内当前有谁活着”并在人数变化时发通知；不管撤离条件、读条时长或具体游戏阶段，视觉光柱由蓝图装配。
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ExtractionZone.generated.h"

class UBoxComponent;
class ATPS_ShootCharacter;

/**
 * 撤离点触发区域（仅服务端追踪圈内存活玩家，进出时通知 GameMode 重新裁决撤离状态）。
 * 视觉光柱、烟雾特效与提示标识在子蓝图 BP_ExtractionZone 中挂载。
 */
UCLASS()
class TPS_SHOOT_API AExtractionZone : public AActor
{
	GENERATED_BODY()

public:
	AExtractionZone();

	/** 指定角色是否正处于本撤离区内且存活 */
	UFUNCTION(BlueprintPure, Category = "Extraction")
	bool IsCharacterInside(const ATPS_ShootCharacter* Character) const;

	/** 当前是否有任意存活玩家站在本撤离区内 */
	UFUNCTION(BlueprintPure, Category = "Extraction")
	bool HasAnyAlivePlayerInside() const;

	/** 返回当前圈内所有存活玩家（供 GameMode 校验撤离条件与持有人） */
	TArray<ATPS_ShootCharacter*> GetAlivePlayersInside() const;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> ZoneVolume;

	UFUNCTION()
	void HandleZoneBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void HandleZoneEndOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

private:
	/** 使用 TWeakObjectPtr 防玩家断线销毁后出现悬空野指针 */
	TSet<TWeakObjectPtr<ATPS_ShootCharacter>> OverlappingPlayers;

	void NotifyOccupancyChanged();
};