#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "World/ShadowGodsBlockoutBuilder.h"
#include "World/ShadowGodsWorldVariantComponent.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Engine/PlayerStartPIE.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "World/ShadowGodsNavigationSystem.h"
#include "World/ShadowGodsSkyDirector.h"
#include "Testing/ShadowGodsSiteSpike.h"
#include "Misc/App.h"
#include "NavigationSystem.h"
#include "AI/NavigationSystemConfig.h"
#include "GameFramework/WorldSettings.h"
#include "ShadowGods.h"

const FName UShadowGodsSliceWorldSubsystem::POI_PlayerStart(TEXT("POI_PlayerStart"));
const FName UShadowGodsSliceWorldSubsystem::POI_Millhaven(TEXT("POI_Millhaven"));
const FName UShadowGodsSliceWorldSubsystem::POI_MillhavenShrine(TEXT("POI_MillhavenShrine"));
const FName UShadowGodsSliceWorldSubsystem::POI_Herald(TEXT("POI_Herald"));
const FName UShadowGodsSliceWorldSubsystem::POI_Trader(TEXT("POI_Trader"));
const FName UShadowGodsSliceWorldSubsystem::POI_SunkenField(TEXT("POI_SunkenField"));
const FName UShadowGodsSliceWorldSubsystem::POI_Thornhollow(TEXT("POI_Thornhollow"));
const FName UShadowGodsSliceWorldSubsystem::POI_ThornhollowClearing(TEXT("POI_ThornhollowClearing"));
const FName UShadowGodsSliceWorldSubsystem::POI_Duskwatch(TEXT("POI_Duskwatch"));
const FName UShadowGodsSliceWorldSubsystem::POI_DuskwatchTop(TEXT("POI_DuskwatchTop"));
const FName UShadowGodsSliceWorldSubsystem::POI_AshgraveEntrance(TEXT("POI_AshgraveEntrance"));
const FName UShadowGodsSliceWorldSubsystem::POI_AshgraveHall(TEXT("POI_AshgraveHall"));
const FName UShadowGodsSliceWorldSubsystem::POI_FerryVale(TEXT("POI_FerryVale"));
const FName UShadowGodsSliceWorldSubsystem::POI_GaleportFerry(TEXT("POI_GaleportFerry"));
const FName UShadowGodsSliceWorldSubsystem::POI_DuskwatchMast(TEXT("POI_DuskwatchMast"));
const FName UShadowGodsSliceWorldSubsystem::POI_AshgraveMast(TEXT("POI_AshgraveMast"));

UShadowGodsSliceWorldSubsystem* UShadowGodsSliceWorldSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UShadowGodsSliceWorldSubsystem>() : nullptr;
}

bool UShadowGodsSliceWorldSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UShadowGodsSliceWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Every registered site, and every site's points of interest (quest waypoints work before a
	// site is built). A point of interest belongs to exactly one site.
	for (const FShadowGodsSiteRegistrar::FEntry& Entry : FShadowGodsSiteRegistrar::GetSites())
	{
		FSiteState& State = Sites.AddDefaulted_GetRef();
		State.Site = TSharedPtr<IShadowGodsContinentSite>(Entry.Factory().Release());
		TMap<FName, FVector> Points;
		State.Site->GetPointsOfInterest(Points);
		for (const TPair<FName, FVector>& Point : Points)
		{
			if (const FName* Owner = PointSites.Find(Point.Key))
			{
				UE_LOG(LogShadowGods, Error, TEXT("Sites: point of interest %s of %s is already %s's; keeping the first."), *Point.Key.ToString(), *Entry.ContinentID.ToString(), *Owner->ToString());
				continue;
			}
			PointsOfInterest.Add(Point.Key, Point.Value);
			PointSites.Add(Point.Key, Entry.ContinentID);
		}
	}

	ActorsInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(this, &UShadowGodsSliceWorldSubsystem::HandleActorsInitialized);

	// World subsystems initialize before UWorld::InitWorld creates the navigation system, so this
	// is the moment to make the world use UShadowGodsNavigationSystem (it behaves exactly like the
	// stock system, plus runtime bounds). Maps saved before the project setting existed still
	// reference the stock class in their WorldSettings.
	if (UWorld* World = GetWorld())
	{
		if (AWorldSettings* WorldSettings = World->GetWorldSettings(false, false))
		{
			// A fresh module config picks up the project's navigation system class and copies that
			// class's settings (bAllowClientSideNavigation -> create on clients); the one saved in
			// the map still carries the stock class's values.
			UNavigationSystemModuleConfig* NavigationConfig = NewObject<UNavigationSystemModuleConfig>(WorldSettings);
			if (NavigationConfig->NavigationSystemClass.ResolveClass() != UShadowGodsNavigationSystem::StaticClass())
			{
				NavigationConfig->NavigationSystemClass = FSoftClassPath(UShadowGodsNavigationSystem::StaticClass());
			}
			WorldSettings->SetNavigationSystemConfigOverride(NavigationConfig);
		}
	}
}

void UShadowGodsSliceWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	InWorld.GetTimerManager().SetTimer(SiteTimer, FTimerDelegate::CreateUObject(this, &UShadowGodsSliceWorldSubsystem::HandleSiteTimer), 1.f, true);
	if (bSliceActive)
	{
		// -SGSiteSpike: navigation, movement and physics on the Proving, 300 km out (development builds).
		AShadowGodsSiteSpike::SpawnIfRequested(InWorld);
	}
}

void UShadowGodsSliceWorldSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SiteTimer);
	}
	FWorldDelegates::OnWorldInitializedActors.Remove(ActorsInitializedHandle);
	Sites.Reset();
	Super::Deinitialize();
}

void UShadowGodsSliceWorldSubsystem::HandleActorsInitialized(const FActorsInitializedParams& Params)
{
	if (Params.World == GetWorld())
	{
		EnsureBuilt();
	}
}

bool UShadowGodsSliceWorldSubsystem::ShouldBuildForWorld(const UWorld& World) const
{
	if (FParse::Param(FCommandLine::Get(), TEXT("NoShadowGodsSlice")))
	{
		return false;
	}

	// Automation tests build their own minimal worlds (see Private/Tests).
	if (World.GetName().StartsWith(TEXT("ShadowGodsUnitTest")))
	{
		return false;
	}

	// An authored level (anything with a PlayerStart) owns its own layout. The editor's temporary
	// start for Play-In-Editor "spawn at current camera location" (APlayerStartPIE) doesn't count.
	for (TActorIterator<APlayerStart> It(const_cast<UWorld*>(&World)); It; ++It)
	{
		if (!It->IsA<APlayerStartPIE>())
		{
			UE_LOG(LogShadowGods, Log, TEXT("Slice builder: map '%s' has its own PlayerStart (%s); not building the runtime slice."), *World.GetMapName(), *It->GetName());
			return false;
		}
	}
	return true;
}

int32 UShadowGodsSliceWorldSubsystem::GetBlockoutActorCount() const
{
	const FSiteState* Home = FindSiteState(ShadowGodsSites::Valcrest);
	return Home && Home->Blockout ? Home->Blockout->GetActors().Num() : 0;
}

bool UShadowGodsSliceWorldSubsystem::GetPointOfInterest(FName PointID, FVector& OutLocation) const
{
	if (const FVector* Found = PointsOfInterest.Find(PointID))
	{
		OutLocation = *Found;
		return true;
	}
	return false;
}

void UShadowGodsSliceWorldSubsystem::GetRoute(const FVector& From, FName Goal, TArray<FVector>& OutRoute) const
{
	OutRoute.Reset();
	FVector GoalLocation;
	if (GetPointOfInterest(Goal, GoalLocation))
	{
		GetRouteToLocation(From, GoalLocation, OutRoute);
	}
}

void UShadowGodsSliceWorldSubsystem::GetRouteToLocation(const FVector& From, const FVector& GoalLocation, TArray<FVector>& OutRoute) const
{
	OutRoute.Reset();
	const IShadowGodsContinentSite* Here = GetSiteAt(From);
	const IShadowGodsContinentSite* There = GetSiteAt(GoalLocation);
	if (!Here || !There)
	{
		OutRoute.Add(GoalLocation);
		return;
	}
	if (Here == There)
	{
		Here->GetRoute(From, GoalLocation, OutRoute);
		return;
	}

	// Across sites: to the landing of a transfer that leads there (a ferry, a lane), then on from
	// where it arrives - the agent takes the transfer in between.
	for (const FSiteState& State : Sites)
	{
		TArray<FShadowGodsTransfer> Transfers;
		State.Site->GetTransfers(Transfers);
		for (const FShadowGodsTransfer& Transfer : Transfers)
		{
			FVector Board, Arrive;
			if (GetPointOfInterest(Transfer.FromLandingID, Board) && GetPointOfInterest(Transfer.ToLandingID, Arrive)
				&& GetSiteAt(Board) == Here && GetSiteAt(Arrive) == There)
			{
				Here->GetRoute(From, Board, OutRoute);
				OutRoute.Add(Arrive);
				TArray<FVector> Rest;
				There->GetRoute(Arrive, GoalLocation, Rest);
				OutRoute.Append(Rest);
				return;
			}
		}
	}
	// No way across known here (P0-E's lanes chain transfers): head straight for it.
	OutRoute.Add(GoalLocation);
}

FName UShadowGodsSliceWorldSubsystem::GetAmbienceAt(const FVector& Location) const
{
	const IShadowGodsContinentSite* Site = GetSiteAt(Location);
	return Site ? Site->GetAmbienceAt(Location) : FName(TEXT("Amb_Wind"));
}

bool UShadowGodsSliceWorldSubsystem::IsStoneUnderfoot(const FVector& Location) const
{
	const IShadowGodsContinentSite* Site = GetSiteAt(Location);
	return Site && Site->IsStoneUnderfoot(Location);
}

// --- Sites ----------------------------------------------------------------------------------------

UShadowGodsSliceWorldSubsystem::FSiteState* UShadowGodsSliceWorldSubsystem::FindSiteState(FName ContinentID)
{
	return Sites.FindByPredicate([ContinentID](const FSiteState& State) { return State.Site->GetContinentID() == ContinentID; });
}

const UShadowGodsSliceWorldSubsystem::FSiteState* UShadowGodsSliceWorldSubsystem::FindSiteState(FName ContinentID) const
{
	return Sites.FindByPredicate([ContinentID](const FSiteState& State) { return State.Site->GetContinentID() == ContinentID; });
}

IShadowGodsContinentSite* UShadowGodsSliceWorldSubsystem::GetSite(FName ContinentID) const
{
	const FSiteState* State = FindSiteState(ContinentID);
	return State ? State->Site.Get() : nullptr;
}

IShadowGodsContinentSite* UShadowGodsSliceWorldSubsystem::GetSiteAt(const FVector& Location) const
{
	IShadowGodsContinentSite* Nearest = nullptr;
	double NearestDistance = TNumericLimits<double>::Max();
	for (const FSiteState& State : Sites)
	{
		const double Distance = State.Site->GetBounds().ComputeSquaredDistanceToPoint(Location);
		if (Distance < NearestDistance)
		{
			NearestDistance = Distance;
			Nearest = State.Site.Get();
		}
	}
	return Nearest;
}

IShadowGodsContinentSite* UShadowGodsSliceWorldSubsystem::GetSiteOfPoint(FName PointID) const
{
	const FName* ContinentID = PointSites.Find(PointID);
	return ContinentID ? GetSite(*ContinentID) : nullptr;
}

TArray<IShadowGodsContinentSite*> UShadowGodsSliceWorldSubsystem::GetSites() const
{
	TArray<IShadowGodsContinentSite*> Result;
	for (const FSiteState& State : Sites)
	{
		Result.Add(State.Site.Get());
	}
	return Result;
}

bool UShadowGodsSliceWorldSubsystem::IsSiteBuilt(FName ContinentID, EShadowGodsSiteLayer Layer) const
{
	const FSiteState* State = FindSiteState(ContinentID);
	if (!State)
	{
		return false;
	}
	switch (Layer)
	{
	case EShadowGodsSiteLayer::Collision: return State->bCollision;
	case EShadowGodsSiteLayer::Gameplay: return State->bGameplay;
	case EShadowGodsSiteLayer::Art: return State->bArt;
	}
	return false;
}

void UShadowGodsSliceWorldSubsystem::EnsureBuilt()
{
	UWorld* World = GetWorld();
	if (bBuilt || !World)
	{
		return;
	}
	bBuilt = true;

	if (!ShouldBuildForWorld(*World))
	{
		return;
	}
	bSliceActive = true;

	// Purely cosmetic blocks (roofs, canopies, the keep) are only worth spawning when nothing
	// dresses the blockout: not on a dedicated server, nor when the art layer replaces the look.
	const UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(this);
	bArtAvailable = World->GetNetMode() != NM_DedicatedServer && Art && Art->IsAvailable();

	// The home site, whole: collision everywhere, lights and art where something draws, people
	// and enemies on the server.
	EnsureSiteBuilt(ShadowGodsSites::Valcrest, EShadowGodsSiteLayer::Collision);
	if (World->GetNetMode() != NM_DedicatedServer)
	{
		EnsureSiteBuilt(ShadowGodsSites::Valcrest, EShadowGodsSiteLayer::Art);
	}
	if (World->GetNetMode() != NM_Client)
	{
		EnsureSiteBuilt(ShadowGodsSites::Valcrest, EShadowGodsSiteLayer::Gameplay);
	}
}

bool UShadowGodsSliceWorldSubsystem::EnsureSiteBuilt(FName ContinentID, EShadowGodsSiteLayer Layer)
{
	UWorld* World = GetWorld();
	FSiteState* State = FindSiteState(ContinentID);
	if (!World || !State || !bSliceActive)
	{
		return false;
	}
	// How long a site takes to build on this machine (the client's share is what the voyage's fade hides).
	const double StartSeconds = FPlatformTime::Seconds();
	const bool bHadCollision = State->bCollision;
	const bool bHadGameplay = State->bGameplay;
	const bool bHadArt = State->bArt;
	ON_SCOPE_EXIT
	{
		if (ContinentID != ShadowGodsSites::Valcrest && (State->bCollision != bHadCollision || State->bGameplay != bHadGameplay || State->bArt != bHadArt))
		{
			UE_LOG(LogShadowGods, Display, TEXT("Site %s: built%s%s%s on this machine in %.3f s."), *ContinentID.ToString(),
				State->bCollision != bHadCollision ? TEXT(" collision") : TEXT(""), State->bGameplay != bHadGameplay ? TEXT(" gameplay") : TEXT(""),
				State->bArt != bHadArt ? TEXT(" lights and art") : TEXT(""), FPlatformTime::Seconds() - StartSeconds);
		}
	};
	if (!State->bCollision)
	{
		BuildSiteCollision(*State);
		if (!State->bCollision)
		{
			return false;
		}
	}
	if (Layer == EShadowGodsSiteLayer::Gameplay && !State->bGameplay && World->GetNetMode() != NM_Client)
	{
		BuildSiteGameplay(*State);
	}
	if (Layer == EShadowGodsSiteLayer::Art && !State->bArt && World->GetNetMode() != NM_DedicatedServer)
	{
		BuildSiteArt(*State);
	}
	return true;
}

void UShadowGodsSliceWorldSubsystem::BuildSiteCollision(FSiteState& State)
{
	UWorld* World = GetWorld();
	const FName ContinentID = State.Site->GetContinentID();
	const bool bHome = ContinentID == ShadowGodsSites::Valcrest;
	const bool bBlockoutLook = World->GetNetMode() != NM_DedicatedServer && !bArtAvailable;
	State.Blockout = MakeShared<FShadowGodsBlockoutBuilder>(*World, State.Site->GetFrame(), bBlockoutLook);
	if (!State.Blockout->LoadShapes())
	{
		return;
	}
	State.bCollision = true;

	if (bHome)
	{
		UE_LOG(LogShadowGods, Log, TEXT("Building the Emberfall Vale vertical slice at runtime (map '%s' has no PlayerStart)."), *World->GetMapName());
	}
	const double StartSeconds = FPlatformTime::Seconds();
	FShadowGodsSiteContext Context{ *World, *State.Blockout, State.Blockout->GetFrame() };
	State.Site->BuildCollision(Context);
	if (bHome)
	{
		UE_LOG(LogShadowGods, Log, TEXT("Slice builder: blockout built (%d blocks) in %.2f s."), State.Blockout->GetActors().Num(), FPlatformTime::Seconds() - StartSeconds);
	}
	else
	{
		UE_LOG(LogShadowGods, Log, TEXT("Site %s: blockout built (%d blocks) in %.2f s."), *ContinentID.ToString(), State.Blockout->GetActors().Num(), FPlatformTime::Seconds() - StartSeconds);
	}

	// The navmesh covers the site's playable area, one box per site (see UShadowGodsNavigationSystem).
	if (UShadowGodsNavigationSystem* Navigation = Cast<UShadowGodsNavigationSystem>(FNavigationSystem::GetCurrent<UNavigationSystemV1>(World)))
	{
		Navigation->RegisterRuntimeBounds(ContinentID, State.Site->GetBounds());
	}
	else if (World->GetNetMode() != NM_Client)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("Slice builder: the navigation system is not UShadowGodsNavigationSystem - AI will steer without a navmesh."));
	}
	else
	{
		UE_LOG(LogShadowGods, Log, TEXT("Slice builder: no client navigation system (class allows client navigation: %d, current: %s)."),
			GetDefault<UShadowGodsNavigationSystem>()->ShouldAllowClientSideNavigation() ? 1 : 0,
			*GetNameSafe(FNavigationSystem::GetCurrent<UNavigationSystemBase>(World)));
	}
}

void UShadowGodsSliceWorldSubsystem::BuildSiteGameplay(FSiteState& State)
{
	UWorld* World = GetWorld();
	State.bGameplay = true;
	// Awake at first: whoever the site was built for is on the way.
	State.LastOccupiedSeconds = World->GetTimeSeconds();
	// The characters spawned now are the site's: they sleep while nobody is there.
	const FOnActorSpawned::FDelegate Record = FOnActorSpawned::FDelegate::CreateLambda([&State](AActor* Actor)
	{
		if (APawn* Pawn = Cast<APawn>(Actor))
		{
			State.Characters.Add(Pawn);
		}
	});
	const FDelegateHandle RecordHandle = World->AddOnActorSpawnedHandler(Record);
	FShadowGodsSiteContext Context{ *World, *State.Blockout, State.Blockout->GetFrame() };
	State.Site->SpawnGameplay(Context);
	World->RemoveOnActorSpawnedHandler(RecordHandle);
}

void UShadowGodsSliceWorldSubsystem::BuildSiteArt(FSiteState& State)
{
	UWorld* World = GetWorld();
	State.bArt = true;
	BuildSky();

	// Everything the site spawns now is its look: recorded, so ReleaseSiteArt can take it away.
	const FOnActorSpawned::FDelegate Record = FOnActorSpawned::FDelegate::CreateLambda([&State](AActor* Actor) { State.ArtActors.Add(Actor); });
	const FDelegateHandle RecordHandle = World->AddOnActorSpawnedHandler(Record);
	FShadowGodsSiteContext Context{ *World, *State.Blockout, State.Blockout->GetFrame() };
	State.Site->BuildLighting(Context);

	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(this);
	if (bArtAvailable && Art)
	{
		const double StartSeconds = FPlatformTime::Seconds();
		const int32 Triangles = State.Site->BuildArt(Context, *Art);
		if (Triangles > 0)
		{
			// The blockout stays for collision and navigation; only its look is replaced.
			State.Blockout->HideAll();
		}
		const FName ContinentID = State.Site->GetContinentID();
		if (ContinentID == ShadowGodsSites::Valcrest)
		{
			UE_LOG(LogShadowGods, Display, TEXT("Art: dressed the slice (%d triangles) in %.2f s."), Triangles, FPlatformTime::Seconds() - StartSeconds);
		}
		else
		{
			UE_LOG(LogShadowGods, Display, TEXT("Art: dressed %s (%d triangles) in %.2f s."), *ContinentID.ToString(), Triangles, FPlatformTime::Seconds() - StartSeconds);
		}
	}
	World->RemoveOnActorSpawnedHandler(RecordHandle);
}

void UShadowGodsSliceWorldSubsystem::ReleaseSiteArt(FName ContinentID)
{
	FSiteState* State = FindSiteState(ContinentID);
	if (!State || !State->bArt)
	{
		return;
	}
	for (const TWeakObjectPtr<AActor>& Actor : State->ArtActors)
	{
		if (AActor* Spawned = Actor.Get())
		{
			Spawned->Destroy();
		}
	}
	State->ArtActors.Reset();
	State->bArt = false;
	UE_LOG(LogShadowGods, Log, TEXT("Site %s: art released."), *ContinentID.ToString());
}

void UShadowGodsSliceWorldSubsystem::RefreshActorSleep(AActor& Actor)
{
	APawn* Pawn = Cast<APawn>(&Actor);
	if (!Pawn || Pawn->IsPlayerControlled())
	{
		return;
	}
	const UShadowGodsWorldVariantComponent* Variant = Actor.FindComponentByClass<UShadowGodsWorldVariantComponent>();
	bool bSiteAsleep = false;
	for (const FSiteState& State : Sites)
	{
		bSiteAsleep |= State.bAsleep && State.Characters.Contains(Pawn);
	}
	SetPawnAsleep(*Pawn, bSiteAsleep || (Variant && !Variant->IsActive()));
}

bool UShadowGodsSliceWorldSubsystem::IsSiteAsleep(FName ContinentID) const
{
	const FSiteState* State = FindSiteState(ContinentID);
	return State && State->bAsleep;
}

void UShadowGodsSliceWorldSubsystem::UpdateSites(double Now, const TArray<FVector>& PlayerLocations)
{
	for (FSiteState& State : Sites)
	{
		if (!State.bGameplay)
		{
			continue;
		}
		for (const FVector& Location : PlayerLocations)
		{
			if (GetSiteAt(Location) == State.Site.Get())
			{
				State.LastOccupiedSeconds = Now;
				break;
			}
		}
		const bool bAsleep = Now - State.LastOccupiedSeconds > SleepAfterSeconds;
		if (bAsleep == State.bAsleep)
		{
			continue;
		}
		State.bAsleep = bAsleep;
		int32 Count = 0;
		for (const TWeakObjectPtr<APawn>& Character : State.Characters)
		{
			if (APawn* Pawn = Character.Get())
			{
				RefreshActorSleep(*Pawn);
				++Count;
			}
		}
		UE_LOG(LogShadowGods, Log, TEXT("Site %s: %d characters %s."), *State.Site->GetContinentID().ToString(), Count, bAsleep ? TEXT("asleep (no player there)") : TEXT("awake (a player arrived)"));
	}
}

void UShadowGodsSliceWorldSubsystem::HandleSiteTimer()
{
	UWorld* World = GetWorld();
	if (!World || !bSliceActive)
	{
		return;
	}
	TArray<FVector> Players;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		const IShadowGodsContinentSite* Site = Pawn ? GetSiteAt(Pawn->GetActorLocation()) : nullptr;
		if (!Site)
		{
			continue;
		}
		Players.Add(Pawn->GetActorLocation());
		// A pawn on a site this machine has not built at all (a debug teleport, a voyage without the
		// handshake): build what this machine needs of it now. A site whose art was released on
		// purpose (ReleaseSiteArt) is left to whoever released it.
		const FName ContinentID = Site->GetContinentID();
		const bool bArrivedUnprepared = !IsSiteBuilt(ContinentID, EShadowGodsSiteLayer::Collision);
		if (World->GetNetMode() != NM_Client)
		{
			EnsureSiteBuilt(ContinentID, EShadowGodsSiteLayer::Gameplay);
		}
		if (Controller->IsLocalController() && bArrivedUnprepared)
		{
			EnsureSiteBuilt(ContinentID, EShadowGodsSiteLayer::Art);
		}
	}
	if (World->GetNetMode() != NM_Client)
	{
		UpdateSites(World->GetTimeSeconds(), Players);
	}
}

void UShadowGodsSliceWorldSubsystem::SetPawnAsleep(APawn& Pawn, bool bAsleep)
{
	const TWeakObjectPtr<APawn> Key(&Pawn);
	if (bAsleep == Sleepers.Contains(Key))
	{
		return;
	}
	TArray<AActor*> Actors = { &Pawn };
	if (AController* Controller = Pawn.GetController())
	{
		Actors.Add(Controller);
	}
	if (bAsleep)
	{
		// Only what ticks now is put to sleep, so waking restores each tick as it was.
		FSleeper& Sleeper = Sleepers.Add(Key);
		for (AActor* Actor : Actors)
		{
			if (Actor->IsActorTickEnabled())
			{
				Actor->SetActorTickEnabled(false);
				Sleeper.Actors.Add(Actor);
			}
			for (UActorComponent* Component : Actor->GetComponents())
			{
				if (Component && Component->IsComponentTickEnabled())
				{
					Component->SetComponentTickEnabled(false);
					Sleeper.Components.Add(Component);
				}
			}
			if (const AAIController* AI = Cast<AAIController>(Actor); AI && AI->GetBrainComponent())
			{
				AI->GetBrainComponent()->PauseLogic(TEXT("Asleep"));
			}
		}
		return;
	}
	FSleeper Sleeper;
	Sleepers.RemoveAndCopyValue(Key, Sleeper);
	for (const TWeakObjectPtr<AActor>& Actor : Sleeper.Actors)
	{
		if (AActor* Woken = Actor.Get())
		{
			Woken->SetActorTickEnabled(true);
		}
	}
	for (const TWeakObjectPtr<UActorComponent>& Component : Sleeper.Components)
	{
		if (UActorComponent* Woken = Component.Get())
		{
			Woken->SetComponentTickEnabled(true);
		}
	}
	for (AActor* Actor : Actors)
	{
		if (const AAIController* AI = Cast<AAIController>(Actor); AI && AI->GetBrainComponent())
		{
			AI->GetBrainComponent()->ResumeLogic(TEXT("Asleep"));
		}
	}
}

void UShadowGodsSliceWorldSubsystem::BuildSky()
{
	if (bSkyBuilt)
	{
		return;
	}
	bSkyBuilt = true;

	// The sun, moon, sky, clouds, fog, sky light, exposure and grade follow the replicated time of day
	// and weather (AShadowGodsSkyDirector). Lumen's ray-traced global illumination fills the shade,
	// so there are no fill lights. Headless runs (-nullrhi) draw nothing and skip it.
	if (FApp::CanEverRender())
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		GetWorld()->SpawnActor<AShadowGodsSkyDirector>(AShadowGodsSkyDirector::StaticClass(), FTransform::Identity, Params);
	}
}
