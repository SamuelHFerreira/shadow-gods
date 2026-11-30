#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/SharedPointer.h"
#include "World/ShadowGodsContinentSite.h"
#include "World/ShadowGodsSliceLayout.h"
#include "ShadowGodsSliceWorldSubsystem.generated.h"

class APawn;
class FShadowGodsBlockoutBuilder;
class UActorComponent;
struct FActorsInitializedParams;

/**
 * Hosts the world's sites (IShadowGodsContinentSite; Game/Docs/kingdoms-implementation-plan.md):
 * the continents, far apart in one world, each built lazily per machine and per layer. It keeps
 * every site's points of interest in one map, builds the home site - Valcrest, the Emberfall Vale
 * vertical slice (Game/Docs/vertical-slice-level-blockout.md) - at startup, and builds the others
 * when asked (EnsureSiteBuilt). It runs on any game world whose map has no PlayerStart - i.e. the
 * empty Continent_01_P map - so the game is playable and testable with no hand-built level. An
 * authored map (anything with a PlayerStart) takes over automatically once one exists.
 *
 * Static geometry and lights are built on every machine (they don't replicate); characters,
 * NPCs and the player start only on the server. Pass -NoShadowGodsSlice to disable.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsSliceWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UShadowGodsSliceWorldSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** Builds the home site if this world should have it. Safe to call repeatedly. */
	void EnsureBuilt();

	/** True when the runtime blockout is (or will be) used in this world. */
	bool IsSliceActive() const { return bSliceActive; }

	/** How many blocks and hill chunks Valcrest's blockout placed (the golden checks, ShadowGods.World.ValcrestBuildUnchanged). */
	int32 GetBlockoutActorCount() const;

	// --- Sites ------------------------------------------------------------------------------------

	/** Builds a site's layer on this machine (and the collision under it): Gameplay only on a server, Art only where something draws. False if the site is unknown or the world builds no sites. */
	bool EnsureSiteBuilt(FName ContinentID, EShadowGodsSiteLayer Layer);
	bool IsSiteBuilt(FName ContinentID, EShadowGodsSiteLayer Layer) const;
	/** Removes a site's lights and art from this machine (a client leaving it); its collision stays. */
	void ReleaseSiteArt(FName ContinentID);

	IShadowGodsContinentSite* GetSite(FName ContinentID) const;
	/** The site Location lies on: the one whose bounds hold it, or else the nearest. */
	IShadowGodsContinentSite* GetSiteAt(const FVector& Location) const;
	/** The site that owns a point of interest. */
	IShadowGodsContinentSite* GetSiteOfPoint(FName PointID) const;
	/** Every site, the home site first. */
	TArray<IShadowGodsContinentSite*> GetSites() const;

	/**
	 * Makes a character sleep (no ticks, its AI paused) while its world variant hides it
	 * (UShadowGodsWorldVariantComponent) or, on the server, while its site sleeps; wakes it otherwise.
	 */
	void RefreshActorSleep(AActor& Actor);

	/**
	 * Server: AI dormancy. A site's characters sleep once no player has been on the site for
	 * SleepAfterSeconds, and wake as soon as one arrives (players at PlayerLocations, at time Now).
	 * Called every second with the players' pawns; public for the tests.
	 */
	void UpdateSites(double Now, const TArray<FVector>& PlayerLocations);
	bool IsSiteAsleep(FName ContinentID) const;
	static constexpr double SleepAfterSeconds = 10.0;

	/** Named points of interest (quest waypoints, respawn points, NPC spots), of every site. */
	bool GetPointOfInterest(FName PointID, FVector& OutLocation) const;
	const TMap<FName, FVector>& GetPointsOfInterest() const { return PointsOfInterest; }

	/**
	 * Waypoints from From to the point of interest Goal that avoid the blockout's walls - through the
	 * town wall's gates, along the main streets and round the citadel's crag - for agents that steer
	 * without a navmesh. Always ends at the goal itself.
	 */
	void GetRoute(const FVector& From, FName Goal, TArray<FVector>& OutRoute) const;
	/** Within a site, the site's route; across sites, to a transfer's landing and on from where it arrives. */
	void GetRouteToLocation(const FVector& From, const FVector& GoalLocation, TArray<FVector>& OutRoute) const;

	/** The ambience bed to play at Location (its site's). */
	FName GetAmbienceAt(const FVector& Location) const;
	/** Footsteps on stone rather than earth at Location (its site's). */
	bool IsStoneUnderfoot(const FVector& Location) const;

	// Point-of-interest IDs used by the quest table, respawning and the autoplay bot.
	static const FName POI_PlayerStart;
	static const FName POI_Millhaven;
	static const FName POI_MillhavenShrine;
	static const FName POI_Herald;
	static const FName POI_Trader;
	static const FName POI_SunkenField;
	static const FName POI_Thornhollow;
	static const FName POI_ThornhollowClearing;
	static const FName POI_Duskwatch;
	static const FName POI_DuskwatchTop;
	static const FName POI_AshgraveEntrance;
	static const FName POI_AshgraveHall;
	/** The ferry's landings: at the mooring mast in the Vale, and on Galeport's Grand Pier. */
	static const FName POI_FerryVale;
	static const FName POI_GaleportFerry;
	/** The landings at the Vale's two masts for ships of one's own (see UShadowGodsVoyageSubsystem). */
	static const FName POI_DuskwatchMast;
	static const FName POI_AshgraveMast;

private:
	/** One site and what this machine has built of it. */
	struct FSiteState
	{
		TSharedPtr<IShadowGodsContinentSite> Site;
		TSharedPtr<FShadowGodsBlockoutBuilder> Blockout;
		bool bCollision = false;
		bool bGameplay = false;
		bool bArt = false;
		/** Lights and art actors (ReleaseSiteArt removes them). */
		TArray<TWeakObjectPtr<AActor>> ArtActors;
		/** The characters its gameplay layer spawned (they sleep with the site). */
		TArray<TWeakObjectPtr<APawn>> Characters;
		bool bAsleep = false;
		/** When a player was last on the site (world seconds). */
		double LastOccupiedSeconds = 0.0;
	};

	/** What a sleeping character (and its controller) had ticking, to wake it as it was. */
	struct FSleeper
	{
		TArray<TWeakObjectPtr<AActor>> Actors;
		TArray<TWeakObjectPtr<UActorComponent>> Components;
	};

	void SetPawnAsleep(APawn& Pawn, bool bAsleep);
	/** Every second: builds the sites players' pawns stand on (a safety net under the voyage's handshake), then UpdateSites. */
	void HandleSiteTimer();
	void HandleActorsInitialized(const FActorsInitializedParams& Params);
	bool ShouldBuildForWorld(const UWorld& World) const;
	FSiteState* FindSiteState(FName ContinentID);
	const FSiteState* FindSiteState(FName ContinentID) const;
	void BuildSiteCollision(FSiteState& State);
	void BuildSiteGameplay(FSiteState& State);
	void BuildSiteArt(FSiteState& State);
	/** The sun, moon, sky, clouds, fog and grade (AShadowGodsSkyDirector): one for the world. */
	void BuildSky();

	FDelegateHandle ActorsInitializedHandle;
	bool bBuilt = false;
	bool bSliceActive = false;
	bool bSkyBuilt = false;
	/** Whether this machine has the art plugin's look (not on a dedicated server, not headless). */
	bool bArtAvailable = false;

	TArray<FSiteState> Sites;
	TMap<FName, FVector> PointsOfInterest;
	/** Which site each point of interest belongs to. */
	TMap<FName, FName> PointSites;
	TMap<TWeakObjectPtr<APawn>, FSleeper> Sleepers;
	FTimerHandle SiteTimer;
};
