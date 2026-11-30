#include "Testing/ShadowGodsSiteSpike.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "AIController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "ShadowGods.h"

namespace ShadowGodsSiteSpikePrivate
{
	/** How long the navmesh may take to build, and a walk to arrive, before the spike reports it as a failure. */
	constexpr double NavigationTimeout = 90.0;
	constexpr double WalkTimeout = 40.0;
	/** The crate is judged after this long. */
	constexpr double CrateSettleSeconds = 5.0;
}

AShadowGodsSiteSpike::AShadowGodsSiteSpike()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AShadowGodsSiteSpike::SpawnIfRequested(UWorld& World)
{
#if !UE_BUILD_SHIPPING
	if (World.GetNetMode() != NM_Client && FParse::Param(FCommandLine::Get(), TEXT("SGSiteSpike")))
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		World.SpawnActor<AShadowGodsSiteSpike>(AShadowGodsSiteSpike::StaticClass(), FTransform::Identity, Params);
	}
#endif
}

void AShadowGodsSiteSpike::BeginPlay()
{
	Super::BeginPlay();
	StartSeconds = GetWorld()->GetTimeSeconds();
	UShadowGodsSliceWorldSubsystem* Sites = UShadowGodsSliceWorldSubsystem::Get(this);
	const IShadowGodsContinentSite* Proving = Sites ? Sites->GetSite(ShadowGodsSites::Proving) : nullptr;
	if (!Proving || !Sites->EnsureSiteBuilt(ShadowGodsSites::Proving, EShadowGodsSiteLayer::Gameplay))
	{
		UE_LOG(LogShadowGods, Error, TEXT("Site spike: the Proving did not build."));
		bDone = true;
		return;
	}

	// Goals with no NPC on them (an NPC's capsule cuts a hole in the navmesh): into the Proving's
	// court through its gate, and Millhaven's square.
	FVector Landing, Court, PlayerStart, Millhaven;
	Sites->GetPointOfInterest(TEXT("POI_ProvingLanding"), Landing);
	Sites->GetPointOfInterest(TEXT("POI_ProvingCourt"), Court);
	Sites->GetPointOfInterest(UShadowGodsSliceWorldSubsystem::POI_PlayerStart, PlayerStart);
	Sites->GetPointOfInterest(UShadowGodsSliceWorldSubsystem::POI_Millhaven, Millhaven);
	FTrial& Far = Trials.AddDefaulted_GetRef();
	Far.Name = TEXT("Proving (300 km out)");
	Far.Start = Landing;
	Far.Goal = Court;
	Far.CrateSpot = Proving->GetFrame().TransformPosition(FVector(2000.f, 3000.f, 100.f));
	FTrial& Near = Trials.AddDefaulted_GetRef();
	Near.Name = TEXT("Valcrest (the origin)");
	Near.Start = PlayerStart + FVector(300.f, 0.f, 0.f);
	Near.Goal = Millhaven;
	Near.CrateSpot = PlayerStart + FVector(600.f, 600.f, 0.f);
	UE_LOG(LogShadowGods, Display, TEXT("Site spike: the Proving is built; waiting for the navmesh."));
}

void AShadowGodsSiteSpike::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	using namespace ShadowGodsSiteSpikePrivate;
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	if (bDone)
	{
		return;
	}
	if (!bStarted)
	{
		// The navmesh is built at runtime, tile by tile: ask for each trial's path every second
		// until every one is found (or the time is up), then walk.
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		if (Now - StartSeconds < 2.0 || Now < NextPathTry)
		{
			return;
		}
		NextPathTry = Now + 1.0;
		const ARecastNavMesh* NavMesh = Navigation ? Cast<ARecastNavMesh>(Navigation->GetDefaultNavDataInstance(FNavigationSystem::DontCreate)) : nullptr;
		bool bAllFound = true;
		for (FTrial& Trial : Trials)
		{
			if (Trial.PathFoundAt >= 0.0)
			{
				continue;
			}
			const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, Trial.Start, Trial.Goal);
			if (Path && Path->IsValid() && !Path->IsPartial())
			{
				Trial.PathFoundAt = Now;
				double Length = 0.0;
				for (int32 Index = 1; Index < Path->PathPoints.Num(); ++Index)
				{
					Length += FVector::Dist(Path->PathPoints[Index - 1], Path->PathPoints[Index]);
				}
				UE_LOG(LogShadowGods, Display, TEXT("Site spike: %s: navmesh path found after %.1f s of game time: %d points, %.0f cm (straight %.0f cm)."),
					*Trial.Name, Now - StartSeconds, Path->PathPoints.Num(), Length, FVector::Dist(Trial.Start, Trial.Goal));
			}
			else
			{
				bAllFound = false;
			}
		}
		const bool bTimedOut = Now - StartSeconds > NavigationTimeout;
		if (!bAllFound && !bTimedOut)
		{
			return;
		}
		// What the navmesh holds where each trial starts.
		UE_LOG(LogShadowGods, Display, TEXT("Site spike: navmesh %s after %.1f s of game time (%s: %d tiles in the pool, %d with data, tile size %.0f cm; build in progress: %d)."),
			bAllFound ? TEXT("ready") : TEXT("INCOMPLETE"), Now - StartSeconds, *GetNameSafe(NavMesh), NavMesh ? NavMesh->GetNavMeshTilesCount() : 0,
			NavMesh ? NavMesh->GetNumActiveTiles() : 0, NavMesh ? NavMesh->GetTileSizeUU() : 0.f, Navigation && Navigation->IsNavigationBuildInProgress() ? 1 : 0);
		for (const FTrial& Trial : Trials)
		{
			int32 TileX = 0, TileY = 0;
			TArray<FNavTileRef> Tiles;
			if (NavMesh && NavMesh->GetNavMeshTileXY(Trial.Start, TileX, TileY))
			{
				NavMesh->GetNavMeshTilesAt(TileX, TileY, Tiles);
			}
			FNavLocation Projected;
			const bool bOnNavmesh = Navigation && Navigation->ProjectPointToNavigation(Trial.Start, Projected, FVector(200.f, 200.f, 400.f));
			UE_LOG(LogShadowGods, Display, TEXT("Site spike: %s: start in tile (%d, %d), %d tile layers there, start %s the navmesh%s."), *Trial.Name, TileX, TileY, Tiles.Num(),
				bOnNavmesh ? TEXT("projects onto") : TEXT("does NOT project onto"), Trial.PathFoundAt >= 0.0 ? TEXT("") : TEXT("; NO PATH"));
		}
		StartTrials();
		return;
	}
	bool bAllReported = true;
	for (FTrial& Trial : Trials)
	{
		TickTrial(Trial, Now);
		bAllReported &= Trial.bReported;
	}
	if (bAllReported)
	{
		bDone = true;
		UE_LOG(LogShadowGods, Display, TEXT("Site spike: done."));
		if (FParse::Param(FCommandLine::Get(), TEXT("SGSiteSpikeExit")))
		{
			FPlatformMisc::RequestExit(false);
		}
	}
}

void AShadowGodsSiteSpike::StartTrials()
{
	bStarted = true;
	for (FTrial& Trial : Trials)
	{
		StartTrial(Trial);
	}
}

void AShadowGodsSiteSpike::StartTrial(FTrial& Trial)
{
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	if (ACharacter* Walker = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), Trial.Start, FRotator::ZeroRotator, Params))
	{
		Walker->GetCharacterMovement()->MaxWalkSpeed = 450.f;
		if (AAIController* Controller = World->SpawnActor<AAIController>(AAIController::StaticClass(), Trial.Start, FRotator::ZeroRotator, Params))
		{
			Controller->Possess(Walker);
			Controller->MoveToLocation(Trial.Goal, 80.f);
		}
		Trial.Walker = Walker;
		Trial.Last = Walker->GetActorLocation();
	}

	// A metre-cube crate, dropped two metres onto the floor.
	FHitResult Floor;
	const FVector Drop = Trial.CrateSpot + FVector(0.f, 0.f, 200.f);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ShadowGodsSiteSpike), false);
	World->LineTraceSingleByObjectType(Floor, Drop, Drop - FVector(0.f, 0.f, 2000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Query);
	Trial.CrateFloorZ = Floor.bBlockingHit ? Floor.ImpactPoint.Z : Trial.CrateSpot.Z - 100.0;
	if (AStaticMeshActor* Crate = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(Drop), Params))
	{
		UStaticMeshComponent* Mesh = Crate->GetStaticMeshComponent();
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mesh->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
		Mesh->SetSimulatePhysics(true);
		Trial.Crate = Crate;
	}
	Trial.StartedAt = World->GetTimeSeconds();
	UE_LOG(LogShadowGods, Display, TEXT("Site spike: %s: walker and crate spawned (floor under the crate %s at Z=%.1f)."), *Trial.Name, Floor.bBlockingHit ? TEXT("found") : TEXT("NOT FOUND"), Trial.CrateFloorZ);
}

void AShadowGodsSiteSpike::TickTrial(FTrial& Trial, double Now)
{
	using namespace ShadowGodsSiteSpikePrivate;
	if (Trial.bReported)
	{
		return;
	}
	const ACharacter* Walker = Trial.Walker.Get();
	const double Elapsed = Now - Trial.StartedAt;
	if (Walker && !Trial.bArrived)
	{
		const FVector Location = Walker->GetActorLocation();
		Trial.Walked += FVector::Dist2D(Location, Trial.Last);
		Trial.Last = Location;
		const double Speed = Walker->GetVelocity().Size2D();
		// Once up to speed on level ground and short of the goal: the height and the speed should hold still.
		if (Elapsed > 1.5 && Walker->GetCharacterMovement()->IsMovingOnGround() && FVector::Dist2D(Location, Trial.Goal) > 600.0 && Speed > 100.0)
		{
			Trial.MinZ = FMath::Min(Trial.MinZ, Location.Z);
			Trial.MaxZ = FMath::Max(Trial.MaxZ, Location.Z);
			Trial.MinSpeed = FMath::Min(Trial.MinSpeed, Speed);
			Trial.MaxSpeed = FMath::Max(Trial.MaxSpeed, Speed);
		}
		Trial.bArrived = FVector::Dist2D(Location, Trial.Goal) < 150.0;
	}
	if ((!Trial.bArrived && Elapsed < WalkTimeout) || Elapsed < CrateSettleSeconds)
	{
		return;
	}
	Trial.bReported = true;
	const AStaticMeshActor* Crate = Trial.Crate.Get();
	const UStaticMeshComponent* CrateMesh = Crate ? Crate->GetStaticMeshComponent() : nullptr;
	UE_LOG(LogShadowGods, Display, TEXT("Site spike: %s: walk %s, %.0f cm in %.1f s, height spread %.2f cm, speed %.0f to %.0f cm/s; crate %.2f cm above the floor (rests at 50), drifted %.2f cm, speed %.3f cm/s."),
		*Trial.Name, Trial.bArrived ? TEXT("arrived") : TEXT("DID NOT ARRIVE"), Trial.Walked, Elapsed,
		Trial.MaxZ >= Trial.MinZ ? Trial.MaxZ - Trial.MinZ : -1.0, Trial.MaxSpeed >= Trial.MinSpeed ? Trial.MinSpeed : 0.0, Trial.MaxSpeed,
		Crate ? Crate->GetActorLocation().Z - Trial.CrateFloorZ : -1.0, Crate ? FVector::Dist2D(Crate->GetActorLocation(), Trial.CrateSpot) : -1.0,
		CrateMesh ? CrateMesh->GetPhysicsLinearVelocity().Size() : -1.0);
}
