#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "Templates/UniquePtr.h"
#include "World/ShadowGodsVoyageSubsystem.h"
#include "World/ShadowGodsWorldClock.h"

class FShadowGodsBlockoutBuilder;
class UShadowGodsArtSubsystem;
class UWorld;

/**
 * The world's continents are sites far apart in one world (Game/Docs/kingdoms-implementation-plan.md,
 * section 1, architecture D). Each site builds itself in layers, lazily and per machine:
 *  - Collision: on the server for every site visited, on a client for its current site;
 *  - Gameplay (NPCs, encounters): on the server, once, the first time a player is sent there;
 *  - Art (lights and the art plugin's look): on a client whose local pawn is on the site.
 * UShadowGodsSliceWorldSubsystem hosts the sites: it builds them, keeps the world's points of
 * interest, and dispatches routes, ambience and footsteps to the site a location lies on.
 */
enum class EShadowGodsSiteLayer : uint8
{
	Collision,
	Gameplay,
	Art
};

/** What a site builds with. Every position a site hands the builder is in the site's own space. */
struct FShadowGodsSiteContext
{
	UWorld& World;
	FShadowGodsBlockoutBuilder& Blockout;
	/** Site space to world space (IShadowGodsContinentSite::GetFrame). */
	const FTransform& Frame;
};

/** A way between two landings that the router and the bot treat like the ferry. */
struct FShadowGodsTransfer
{
	enum class EKind : uint8
	{
		Ferry,
		Lane,
		Lift
	};

	/** The landings' points of interest: where the traveller boards, and steps off. */
	FName FromLandingID;
	FName ToLandingID;
	/** QuestNpcID of whoever takes the traveller across (the ferry master, the lift's keeper). */
	FName KeeperID;
	EKind Kind = EKind::Ferry;
	/** For a Lane: its DT_Lanes row. */
	FName LaneID;
};

/** One shot of the art review (AShadowGodsArtReviewDirector); the director builds the shot's site first. */
struct FShadowGodsReviewShot
{
	FString Name;
	/** World space. */
	FVector Camera = FVector::ZeroVector;
	FVector Target = FVector::ForwardVector;
	float FieldOfView = 70.f;
	/** Time of day for the shot (hours); negative keeps the tour's time. */
	float Hour = -1.f;
	EShadowGodsWeather Weather = EShadowGodsWeather::Clear;
};

/** How the sky looks over a site (the sky director reads it; see the plan's P1-S). */
struct FShadowGodsSiteSky
{
	/** A lighting mood from SGDE's blueprint (None: the default sky). */
	FName Mood;
	/** Added to the world clock's hour here (a site far east sees the sun earlier). */
	float HourOffset = 0.f;
};

/**
 * One continent (or the Proving test island): its layout, its layers and its queries. A site keeps
 * its build state (what its blockout placed, for its art and routes), so the subsystem makes one
 * instance per world; pure queries (points of interest, moorings, bounds) may also run on a shared
 * instance with no world (FShadowGodsSiteRegistrar::FindPrototype).
 */
class SHADOWGODS_API IShadowGodsContinentSite
{
public:
	virtual ~IShadowGodsContinentSite() = default;

	/** DT_Continents' row (e.g. Continent_Valcrest). */
	virtual FName GetContinentID() const = 0;
	/** Site space to world space: the site's origin (DT_Continents.SiteOrigin). */
	virtual FTransform GetFrame() const { return FTransform::Identity; }
	/** The playable box in world space: navigation bounds, GetSiteAt. */
	virtual FBox GetBounds() const = 0;

	// Pure and cheap; every machine calls them at Initialize (quest waypoints, tests). World space.
	virtual void GetPointsOfInterest(TMap<FName, FVector>& Out) const = 0;
	virtual void GetMoorings(TArray<FShadowGodsMooring>& Out) const {}
	/** Lifts, canoes, local ferries: the router takes them like the ferry. */
	virtual void GetTransfers(TArray<FShadowGodsTransfer>& Out) const {}
	/** A roster or encounter anchor (Roster.csv, Encounters.csv SpotID), in world space; false if not this site's. */
	virtual bool FindSpot(FName SpotID, FTransform& Out) const { return false; }

	// Layers.
	/** Ground, walls, buildings: everything with collision (and, with the blockout look, the cosmetic blocks). */
	virtual void BuildCollision(FShadowGodsSiteContext& Context) = 0;
	/** Server: NPCs and enemies. The default spawns this site's rows of DT_Roster and DT_Encounters. */
	virtual void SpawnGameplay(FShadowGodsSiteContext& Context);
	/** Clients: lights and sky props that belong to the site (with or without the art plugin). */
	virtual void BuildLighting(FShadowGodsSiteContext& Context) {}
	/** Clients with the art plugin: dresses the blockout; returns the triangles generated (0: the blockout look stays). */
	virtual int32 BuildArt(FShadowGodsSiteContext& Context, UShadowGodsArtSubsystem& Art) { return 0; }

	// Queries.
	/** Waypoints (world space) from From to Goal that avoid the site's walls, for agents steering without a navmesh; ends at Goal. */
	virtual void GetRoute(const FVector& From, const FVector& Goal, TArray<FVector>& Out) const = 0;
	virtual FShadowGodsSiteSky GetSky(const FVector& View) const { return FShadowGodsSiteSky(); }
	/** The ambience bed to play at Location (UShadowGodsAudioSubsystem sound name, e.g. Amb_Wind). */
	virtual FName GetAmbienceAt(const FVector& Location) const;
	/** Footsteps on stone rather than earth. */
	virtual bool IsStoneUnderfoot(const FVector& Location) const { return false; }
	virtual void GetReviewShots(TArray<FShadowGodsReviewShot>& Out) const {}
};

using FShadowGodsSiteFactory = TFunction<TUniquePtr<IShadowGodsContinentSite>()>;

/**
 * Registers a site from its own .cpp - there is no central list to edit:
 *   static const FShadowGodsSiteRegistrar GAshveilSite(TEXT("Continent_Ashveil"), [] { return MakeUnique<FShadowGodsSite_Ashveil>(); });
 */
struct SHADOWGODS_API FShadowGodsSiteRegistrar
{
	FShadowGodsSiteRegistrar(FName ContinentID, FShadowGodsSiteFactory Factory);

	struct FEntry
	{
		FName ContinentID;
		FShadowGodsSiteFactory Factory;
	};

	/** Every registered site: the home site (Valcrest) first, then by ID. */
	static TArray<FEntry> GetSites();
	/** A shared instance of each site, in GetSites' order, for pure queries where no world is at hand. */
	static const TArray<TUniquePtr<IShadowGodsContinentSite>>& GetPrototypes();
	static const IShadowGodsContinentSite* FindPrototype(FName ContinentID);
};

namespace ShadowGodsSites
{
	/** The home site: built at startup, where players begin. */
	inline const FName Valcrest(TEXT("Continent_Valcrest"));
	/** The test island far out (Private/World/Proving). */
	inline const FName Proving(TEXT("Continent_Proving"));
}
