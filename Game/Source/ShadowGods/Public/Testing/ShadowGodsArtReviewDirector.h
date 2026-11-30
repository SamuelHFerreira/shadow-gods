#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShadowGodsArtReviewDirector.generated.h"

class ACameraActor;

/**
 * Art review (development builds): -SGArtReview lines up every class/race and enemy look on the
 * road south of Millhaven, then flies a camera through the slice's locations, saving a screenshot
 * at each (Saved/Screenshots/<platform>/artreview_*.png) and quitting. Run it in a rendered session,
 * e.g. UnrealEditor.exe <project> -game -windowed -ResX=1280 -ResY=720 -skipmenu -SGArtReview.
 * -SGArtReview=<name> restricts the tour to shots whose name contains <name>. The guard_* shots
 * show the heroes with their guard raised; guard_sparks also fires each block outcome's sparks.
 * death_fall and death_down kill the enemy lineup and catch it falling, then lying still;
 * death_revived brings it back to its feet. The npc_lineup_* shots show every speaking NPC's look.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsArtReviewDirector : public AActor
{
	GENERATED_BODY()

public:
	AShadowGodsArtReviewDirector();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FShot
	{
		FString Name;
		FVector Camera;
		FVector Target;
		float FieldOfView = 70.f;
	};

	void SpawnLineup();
	void FrameShot(const FShot& Shot);

	TArray<FShot> Shots;
	int32 ShotIndex = -1;
	double NextActionTime = 0.0;
	bool bWaitingForCapture = false;
	bool bSparksFired = false;
	double FrameSeconds = 0.0;
	int32 Frames = 0;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	/** The four heroes of the lineup (guard shots raise their guard). */
	TArray<TWeakObjectPtr<class AShadowGodsCharacterBase>> LineupHeroes;

	/** The four enemies of the lineup (the death shots kill them). */
	TArray<TWeakObjectPtr<class AShadowGodsCharacterBase>> LineupEnemies;
	double DeathTime = -1.0;
	double ReviveTime = -1.0;
};
