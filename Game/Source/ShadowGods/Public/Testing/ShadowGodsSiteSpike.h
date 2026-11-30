#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShadowGodsSiteSpike.generated.h"

class ACharacter;
class AStaticMeshActor;

/**
 * The spike for coordinates far from the origin, in a live game (development builds, server or
 * standalone): -SGSiteSpike builds the Proving (300 km out) and, there and at Valcrest's start as
 * the control, waits for the runtime navmesh, paths across it, walks a character along that path
 * with an AI controller (the way enemies move), and drops a crate to see it come to rest. It logs
 * "Site spike: ..." lines with the numbers, and quits when done if -SGSiteSpikeExit is given.
 * Headless runs do (-nullrhi -benchmark -fps=30); the rendered half of the spike is
 * -SGArtReview=proving.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsSiteSpike : public AActor
{
	GENERATED_BODY()

public:
	AShadowGodsSiteSpike();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Spawns the spike if the command line asks for it (the site host calls this at BeginPlay). */
	static void SpawnIfRequested(UWorld& World);

private:
	/** One place the spike runs at: a walk from Start to Goal on the navmesh, and a crate dropped beside it. */
	struct FTrial
	{
		FString Name;
		FVector Start = FVector::ZeroVector;
		FVector Goal = FVector::ZeroVector;
		FVector CrateSpot = FVector::ZeroVector;
		TWeakObjectPtr<ACharacter> Walker;
		TWeakObjectPtr<AStaticMeshActor> Crate;
		double CrateFloorZ = 0.0;
		double StartedAt = -1.0;
		double MinZ = TNumericLimits<double>::Max();
		double MaxZ = -TNumericLimits<double>::Max();
		double MinSpeed = TNumericLimits<double>::Max();
		double MaxSpeed = 0.0;
		double Walked = 0.0;
		FVector Last = FVector::ZeroVector;
		/** When the navmesh first gave a whole path (game seconds; negative: not yet). */
		double PathFoundAt = -1.0;
		bool bArrived = false;
		bool bReported = false;
	};

	void StartTrials();
	void StartTrial(FTrial& Trial);
	void TickTrial(FTrial& Trial, double Now);

	TArray<FTrial> Trials;
	double StartSeconds = 0.0;
	double NextPathTry = 0.0;
	bool bStarted = false;
	bool bDone = false;
};
