#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/ShadowGodsTestWorld.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "AI/Enemies/ShadowGodsEnemy_Undead.h"
#include "Core/ShadowGodsGameState.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Engine/DataTable.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/PlayerStart.h"
#include "Net/ShadowGodsNPCActor.h"
#include "ProceduralMeshComponent.h"
#include "World/ShadowGodsContinentSite.h"
#include "World/ShadowGodsNavigationSystem.h"
#include "World/ShadowGodsRosterTypes.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"

// The world's sites (Game/Docs/kingdoms-implementation-plan.md, section 2): Valcrest builds exactly
// as it did before the site refactor; sites register without collisions; roster and encounter rows
// spawn on their sites' spots and follow the world's events; empty sites sleep; and the Proving,
// 300 km out, builds, routes, paths and simulates there (the spike for far coordinates).

namespace ShadowGodsSiteTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** A site with one spot at the origin (facing +Y), for spawning rows without building anything. */
	class FTestSite : public IShadowGodsContinentSite
	{
	public:
		virtual FName GetContinentID() const override { return TEXT("Continent_Test"); }
		virtual FBox GetBounds() const override { return FBox(FVector(-1000.f), FVector(1000.f)); }
		virtual void GetPointsOfInterest(TMap<FName, FVector>& Out) const override {}
		virtual bool FindSpot(FName SpotID, FTransform& Out) const override
		{
			if (SpotID != TEXT("Spot_Test"))
			{
				return false;
			}
			Out = FTransform(FRotator(0.f, 90.f, 0.f), FVector(0.f, 0.f, 100.f));
			return true;
		}
		virtual void BuildCollision(FShadowGodsSiteContext& Context) override {}
		virtual void GetRoute(const FVector& From, const FVector& Goal, TArray<FVector>& Out) const override { Out = { Goal }; }
	};

	/**
	 * What the headless build of Valcrest (the blockout look: no art, not a dedicated server) placed,
	 * recorded on main before the refactor (2026-11-30). The checksums add up every block's
	 * transform, so a block that moves, turns or changes size shows even when the counts hold.
	 */
	namespace ValcrestBaseline
	{
		constexpr int32 Blocks = 2037;
		constexpr int32 StaticMeshActors = 1961;
		constexpr int32 HillChunks = 76;
		constexpr int32 Npcs = 20;
		constexpr int32 Enemies = 31;
		constexpr int32 PlayerStarts = 1;
		constexpr int32 PointsOfInterest = 39;
		constexpr double LocationSum = 64911685.982;
		constexpr double ScaleSum = 52005.5649;
		constexpr double RotationSum = 56094.179;
		constexpr double PointSum = 1212104.106;
	}
	/** Calls Visit(row name, spot) for every row of DT_Roster and DT_Encounters. */
	void ForEachRowSpot(TFunctionRef<void(const FString&, FName)> Visit)
	{
		const UDataTable* Roster = UShadowGodsDataSubsystem::LoadTable(GetTransientPackage(), TEXT("DT_Roster"), FST_NpcSpawn::StaticStruct());
		const UDataTable* Encounters = UShadowGodsDataSubsystem::LoadTable(GetTransientPackage(), TEXT("DT_Encounters"), FST_EncounterSpawn::StaticStruct());
		if (Roster)
		{
			Roster->ForeachRow<FST_NpcSpawn>(TEXT("Test"), [&Visit](const FName& Name, const FST_NpcSpawn& Row) { Visit(Name.ToString(), Row.SpotID); });
		}
		if (Encounters)
		{
			Encounters->ForeachRow<FST_EncounterSpawn>(TEXT("Test"), [&Visit](const FName& Name, const FST_EncounterSpawn& Row) { Visit(Name.ToString(), Row.SpotID); });
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsValcrestUnchangedTest, "ShadowGods.World.ValcrestBuildUnchanged", ShadowGodsSiteTests::Flags)
bool FShadowGodsValcrestUnchangedTest::RunTest(const FString& Parameters)
{
	namespace Baseline = ShadowGodsSiteTests::ValcrestBaseline;
	FShadowGodsTestWorld TestWorld(true);
	const UShadowGodsSliceWorldSubsystem* Slice = TestWorld.World->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
	if (!TestNotNull(TEXT("Slice subsystem"), Slice) || !TestTrue(TEXT("Slice is active"), Slice->IsSliceActive()))
	{
		return false;
	}

	int32 StaticMeshActors = 0;
	double LocationSum = 0.0;
	double ScaleSum = 0.0;
	double RotationSum = 0.0;
	for (TActorIterator<AStaticMeshActor> It(TestWorld.World); It; ++It)
	{
		++StaticMeshActors;
		const FTransform& Transform = It->GetActorTransform();
		const FVector Location = Transform.GetLocation();
		const FVector Scale = Transform.GetScale3D();
		const FRotator Rotation = Transform.Rotator();
		LocationSum += FMath::Abs(Location.X) + FMath::Abs(Location.Y) + FMath::Abs(Location.Z);
		ScaleSum += Scale.X + Scale.Y + Scale.Z;
		RotationSum += FMath::Abs(Rotation.Pitch) + FMath::Abs(Rotation.Yaw) + FMath::Abs(Rotation.Roll);
	}
	int32 HillChunks = 0;
	for (TActorIterator<AActor> It(TestWorld.World); It; ++It)
	{
		if (const UProceduralMeshComponent* Mesh = Cast<UProceduralMeshComponent>(It->GetRootComponent()); Mesh && Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
		{
			++HillChunks;
		}
	}
	int32 Npcs = 0;
	for (TActorIterator<AShadowGodsNPCActor> It(TestWorld.World); It; ++It)
	{
		++Npcs;
	}
	int32 Enemies = 0;
	for (TActorIterator<AShadowGodsEnemyCharacterBase> It(TestWorld.World); It; ++It)
	{
		++Enemies;
	}
	int32 PlayerStarts = 0;
	for (TActorIterator<APlayerStart> It(TestWorld.World); It; ++It)
	{
		++PlayerStarts;
	}
	double PointSum = 0.0;
	int32 Points = 0;
	for (const TPair<FName, FVector>& Point : Slice->GetPointsOfInterest())
	{
		if (Slice->GetSiteOfPoint(Point.Key) == Slice->GetSite(ShadowGodsSites::Valcrest))
		{
			PointSum += FMath::Abs(Point.Value.X) + FMath::Abs(Point.Value.Y) + FMath::Abs(Point.Value.Z);
			++Points;
		}
	}

	AddInfo(FString::Printf(TEXT("Valcrest: %d blocks, %d static mesh actors, %d hill chunks, %d NPCs, %d enemies, %d player starts, %d points of interest; sums: location %.3f, scale %.4f, rotation %.3f, points %.3f"),
		Slice->GetBlockoutActorCount(), StaticMeshActors, HillChunks, Npcs, Enemies, PlayerStarts, Points, LocationSum, ScaleSum, RotationSum, PointSum));

	TestEqual(TEXT("Blockout blocks"), Slice->GetBlockoutActorCount(), Baseline::Blocks);
	TestEqual(TEXT("Static mesh blocks"), StaticMeshActors, Baseline::StaticMeshActors);
	TestEqual(TEXT("Hill chunks with collision"), HillChunks, Baseline::HillChunks);
	TestEqual(TEXT("NPCs"), Npcs, Baseline::Npcs);
	TestEqual(TEXT("Enemies"), Enemies, Baseline::Enemies);
	TestEqual(TEXT("Player starts"), PlayerStarts, Baseline::PlayerStarts);
	TestEqual(TEXT("Points of interest"), Points, Baseline::PointsOfInterest);
	TestTrue(FString::Printf(TEXT("Block locations unchanged (%.3f, was %.3f)"), LocationSum, Baseline::LocationSum), FMath::IsNearlyEqual(LocationSum, Baseline::LocationSum, 1.0));
	TestTrue(FString::Printf(TEXT("Block sizes unchanged (%.4f, was %.4f)"), ScaleSum, Baseline::ScaleSum), FMath::IsNearlyEqual(ScaleSum, Baseline::ScaleSum, 0.01));
	TestTrue(FString::Printf(TEXT("Block rotations unchanged (%.3f, was %.3f)"), RotationSum, Baseline::RotationSum), FMath::IsNearlyEqual(RotationSum, Baseline::RotationSum, 0.1));
	TestTrue(FString::Printf(TEXT("Points of interest unchanged (%.3f, was %.3f)"), PointSum, Baseline::PointSum), FMath::IsNearlyEqual(PointSum, Baseline::PointSum, 1.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsSitesRegisterTest, "ShadowGods.World.SitesRegisterWithoutCollisions", ShadowGodsSiteTests::Flags)
bool FShadowGodsSitesRegisterTest::RunTest(const FString& Parameters)
{
	// Every site registers once; points of interest and moorings are unique across sites and lie
	// inside their site's bounds; no two sites' bounds overlap.
	const TArray<TUniquePtr<IShadowGodsContinentSite>>& Sites = FShadowGodsSiteRegistrar::GetPrototypes();
	TestTrue(TEXT("Valcrest and the Proving are registered"), FShadowGodsSiteRegistrar::FindPrototype(ShadowGodsSites::Valcrest) && FShadowGodsSiteRegistrar::FindPrototype(ShadowGodsSites::Proving));
	TestTrue(TEXT("The home site comes first"), Sites.Num() > 0 && Sites[0]->GetContinentID() == ShadowGodsSites::Valcrest);

	TMap<FName, FName> PointOwners;
	TMap<FName, FName> MooringOwners;
	TSet<FName> Ids;
	for (const TUniquePtr<IShadowGodsContinentSite>& Site : Sites)
	{
		const FName Id = Site->GetContinentID();
		TestFalse(FString::Printf(TEXT("%s registers once"), *Id.ToString()), Ids.Contains(Id));
		Ids.Add(Id);
		const FBox Bounds = Site->GetBounds();
		TestTrue(FString::Printf(TEXT("%s has bounds"), *Id.ToString()), Bounds.IsValid != 0);

		TMap<FName, FVector> Points;
		Site->GetPointsOfInterest(Points);
		TestTrue(FString::Printf(TEXT("%s has points of interest"), *Id.ToString()), Points.Num() > 0);
		for (const TPair<FName, FVector>& Point : Points)
		{
			if (const FName* Owner = PointOwners.Find(Point.Key))
			{
				AddError(FString::Printf(TEXT("Point of interest %s belongs to both %s and %s"), *Point.Key.ToString(), *Owner->ToString(), *Id.ToString()));
			}
			PointOwners.Add(Point.Key, Id);
			TestTrue(FString::Printf(TEXT("%s's %s lies inside its bounds"), *Id.ToString(), *Point.Key.ToString()), Bounds.IsInsideOrOn(Point.Value));
		}

		TArray<FShadowGodsMooring> Moorings;
		Site->GetMoorings(Moorings);
		for (const FShadowGodsMooring& Mooring : Moorings)
		{
			if (const FName* Owner = MooringOwners.Find(Mooring.LandingID))
			{
				AddError(FString::Printf(TEXT("Mooring %s belongs to both %s and %s"), *Mooring.LandingID.ToString(), *Owner->ToString(), *Id.ToString()));
			}
			MooringOwners.Add(Mooring.LandingID, Id);
			TestTrue(FString::Printf(TEXT("%s's mooring %s lands on one of its points of interest"), *Id.ToString(), *Mooring.LandingID.ToString()), Points.Contains(Mooring.LandingID));
		}
		TArray<FShadowGodsTransfer> Transfers;
		Site->GetTransfers(Transfers);
		for (const FShadowGodsTransfer& Transfer : Transfers)
		{
			TestTrue(FString::Printf(TEXT("%s's transfer leaves from its own %s"), *Id.ToString(), *Transfer.FromLandingID.ToString()), Points.Contains(Transfer.FromLandingID));
		}

		for (const TUniquePtr<IShadowGodsContinentSite>& Other : Sites)
		{
			if (Other.Get() != Site.Get())
			{
				TestFalse(FString::Printf(TEXT("%s and %s keep apart"), *Id.ToString(), *Other->GetContinentID().ToString()), Bounds.Intersect(Other->GetBounds()));
			}
		}
	}

	// The voyage menu's moorings are every site's, in site order: Valcrest's four first, unchanged.
	const TArray<FShadowGodsMooring>& Moorings = UShadowGodsVoyageSubsystem::GetMoorings();
	const FName ValcrestMoorings[] = { UShadowGodsSliceWorldSubsystem::POI_GaleportFerry, UShadowGodsSliceWorldSubsystem::POI_FerryVale, UShadowGodsSliceWorldSubsystem::POI_DuskwatchMast, UShadowGodsSliceWorldSubsystem::POI_AshgraveMast };
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ValcrestMoorings); ++Index)
	{
		TestTrue(FString::Printf(TEXT("Mooring %d is %s"), Index, *ValcrestMoorings[Index].ToString()), Moorings.IsValidIndex(Index) && Moorings[Index].LandingID == ValcrestMoorings[Index]);
	}

	// Every roster and encounter row is anchored on exactly one site's spot.
	ShadowGodsSiteTests::ForEachRowSpot([this, &Sites](const FString& Row, FName SpotID)
	{
		int32 Owners = 0;
		for (const TUniquePtr<IShadowGodsContinentSite>& Site : Sites)
		{
			FTransform Spot;
			Owners += Site->FindSpot(SpotID, Spot) ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("%s's spot %s belongs to one site"), *Row, *SpotID.ToString()), Owners, 1);
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsRosterTablesTest, "ShadowGods.World.RosterTablesLoad", ShadowGodsSiteTests::Flags)
bool FShadowGodsRosterTablesTest::RunTest(const FString& Parameters)
{
	// DT_Roster and DT_Encounters load cleanly, and every enemy class resolves.
	TArray<FString> Problems;
	const UDataTable* Roster = UShadowGodsDataSubsystem::LoadTable(GetTransientPackage(), TEXT("DT_Roster"), FST_NpcSpawn::StaticStruct(), &Problems);
	const UDataTable* Encounters = UShadowGodsDataSubsystem::LoadTable(GetTransientPackage(), TEXT("DT_Encounters"), FST_EncounterSpawn::StaticStruct(), &Problems);
	for (const FString& Problem : Problems)
	{
		AddError(Problem);
	}
	if (!TestNotNull(TEXT("DT_Roster loads"), Roster) || !TestNotNull(TEXT("DT_Encounters loads"), Encounters))
	{
		return false;
	}
	Roster->ForeachRow<FST_NpcSpawn>(TEXT("Test"), [this](const FName& Name, const FST_NpcSpawn& Row)
	{
		TestFalse(FString::Printf(TEXT("%s names its NPC"), *Name.ToString()), Row.QuestNpcID.IsNone() || Row.DisplayName.IsEmpty());
		TestTrue(FString::Printf(TEXT("%s has lines"), *Name.ToString()), Row.FallbackLines.Num() > 0);
	});
	Encounters->ForeachRow<FST_EncounterSpawn>(TEXT("Test"), [this](const FName& Name, const FST_EncounterSpawn& Row)
	{
		const UClass* Class = Row.EnemyClass.LoadSynchronous();
		TestTrue(FString::Printf(TEXT("%s's enemy class %s resolves to an enemy"), *Name.ToString(), *Row.EnemyClass.ToString()), Class && Class->IsChildOf(AShadowGodsEnemyCharacterBase::StaticClass()));
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsVariantRowsTest, "ShadowGods.World.VariantRowsFollowWorldEvents", ShadowGodsSiteTests::Flags)
bool FShadowGodsVariantRowsTest::RunTest(const FString& Parameters)
{
	// Two rows for one NPC, keyed on a world event: before it, the first shows and the second is
	// hidden (no collision, so nobody can talk to it); once the event happens, they swap. An enemy
	// row that the event blocks hides and sleeps.
	FShadowGodsTestWorld TestWorld;
	AShadowGodsGameState* GameState = TestWorld.World->GetGameState<AShadowGodsGameState>();
	if (!TestNotNull(TEXT("Game state"), GameState))
	{
		return false;
	}
	const ShadowGodsSiteTests::FTestSite Site;
	const FName Event(TEXT("Event_GaleportDefended"));
	FST_NpcSpawn Before;
	Before.QuestNpcID = TEXT("npc_test_variant");
	Before.DisplayName = TEXT("Warden (before)");
	Before.SpotID = TEXT("Spot_Test");
	Before.FallbackLines = { TEXT("Before.") };
	Before.BlockedByWorldEvents = { Event };
	FST_NpcSpawn After = Before;
	After.DisplayName = TEXT("Warden (after)");
	After.BlockedByWorldEvents.Reset();
	After.RequiredWorldEvents = { Event };
	FST_EncounterSpawn Foe;
	Foe.EncounterID = TEXT("Encounter_TestVariant");
	Foe.EnemyClass = AShadowGodsEnemy_Undead::StaticClass();
	Foe.SpotID = TEXT("Spot_Test");
	Foe.Offset = FVector(400.f, 0.f, 0.f);
	Foe.BlockedByWorldEvents = { Event };

	AShadowGodsNPCActor* First = ShadowGodsRoster::SpawnNpc(*TestWorld.World, Site, Before);
	AShadowGodsNPCActor* Second = ShadowGodsRoster::SpawnNpc(*TestWorld.World, Site, After);
	AShadowGodsEnemyCharacterBase* Enemy = ShadowGodsRoster::SpawnEnemy(*TestWorld.World, Site, Foe);
	if (!TestNotNull(TEXT("First row spawns"), First) || !TestNotNull(TEXT("Second row spawns"), Second) || !TestNotNull(TEXT("Enemy row spawns"), Enemy))
	{
		return false;
	}
	TestTrue(TEXT("The row stands on its spot"), FVector::Dist2D(First->GetActorLocation(), FVector::ZeroVector) < 100.f);
	TestTrue(TEXT("The enemy stands at its offset, turned with the spot"), FVector::Dist2D(Enemy->GetActorLocation(), FVector(0.f, 400.f, 0.f)) < 100.f);

	auto Shows = [](const AActor* Actor) { return !Actor->IsHidden() && Actor->GetActorEnableCollision(); };
	TestTrue(TEXT("Before the event, the first row shows"), Shows(First));
	TestFalse(TEXT("Before the event, the second row is hidden"), Shows(Second));
	TestTrue(TEXT("Before the event, the enemy shows"), Shows(Enemy));
	TestTrue(TEXT("...and is awake"), Enemy->IsActorTickEnabled());

	GameState->SetWorldStateTag(FGameplayTag::RequestGameplayTag(Event), true);
	TestFalse(TEXT("After the event, the first row is hidden"), Shows(First));
	TestTrue(TEXT("After the event, the second row shows"), Shows(Second));
	TestFalse(TEXT("After the event, the enemy is hidden"), Shows(Enemy));
	TestFalse(TEXT("...and sleeps"), Enemy->IsActorTickEnabled());

	GameState->SetWorldStateTag(FGameplayTag::RequestGameplayTag(Event), false);
	TestTrue(TEXT("Clearing the event brings the first row back"), Shows(First));
	TestFalse(TEXT("...and hides the second"), Shows(Second));
	TestTrue(TEXT("...and wakes the enemy"), Shows(Enemy) && Enemy->IsActorTickEnabled());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsSitesSleepTest, "ShadowGods.World.EmptySitesSleep", ShadowGodsSiteTests::Flags)
bool FShadowGodsSitesSleepTest::RunTest(const FString& Parameters)
{
	// The server puts the AI of sites with no player to sleep, and wakes it when one arrives.
	FShadowGodsTestWorld TestWorld(true);
	UShadowGodsSliceWorldSubsystem* Sites = UShadowGodsSliceWorldSubsystem::Get(TestWorld.World);
	if (!TestNotNull(TEXT("Sites"), Sites) || !TestTrue(TEXT("The Proving's gameplay builds"), Sites->EnsureSiteBuilt(ShadowGodsSites::Proving, EShadowGodsSiteLayer::Gameplay)))
	{
		return false;
	}
	FVector Landing, Herald;
	Sites->GetPointOfInterest(TEXT("POI_ProvingLanding"), Landing);
	Sites->GetPointOfInterest(UShadowGodsSliceWorldSubsystem::POI_Herald, Herald);
	auto Awake = [&TestWorld, Sites](FName Site)
	{
		int32 Count = 0;
		for (TActorIterator<AShadowGodsEnemyCharacterBase> It(TestWorld.World); It; ++It)
		{
			if (Sites->GetSiteAt(It->GetActorLocation())->GetContinentID() == Site && It->IsActorTickEnabled() && It->GetCharacterMovement()->IsComponentTickEnabled())
			{
				++Count;
			}
		}
		return Count;
	};
	TestEqual(TEXT("The Proving's two wights are awake once built"), Awake(ShadowGodsSites::Proving), 2);

	// A player in Millhaven only: the Proving sleeps once its grace is over, Valcrest stays awake.
	Sites->UpdateSites(1000.0, { Herald });
	TestEqual(TEXT("With nobody there, the Proving's wights sleep"), Awake(ShadowGodsSites::Proving), 0);
	TestTrue(TEXT("The Proving is asleep"), Sites->IsSiteAsleep(ShadowGodsSites::Proving));
	TestFalse(TEXT("Valcrest, with a player, is awake"), Sites->IsSiteAsleep(ShadowGodsSites::Valcrest));
	TestTrue(TEXT("Valcrest's enemies are awake"), Awake(ShadowGodsSites::Valcrest) > 20);

	// The player sails to the Proving: it wakes at once; Valcrest sleeps after its grace.
	Sites->UpdateSites(1001.0, { Landing });
	TestEqual(TEXT("A player on the Proving wakes its wights"), Awake(ShadowGodsSites::Proving), 2);
	TestFalse(TEXT("Valcrest keeps awake a while after the player left"), Sites->IsSiteAsleep(ShadowGodsSites::Valcrest));
	Sites->UpdateSites(1001.0 + UShadowGodsSliceWorldSubsystem::SleepAfterSeconds + 1.0, { Landing });
	TestTrue(TEXT("...then sleeps"), Sites->IsSiteAsleep(ShadowGodsSites::Valcrest));
	TestEqual(TEXT("...all its enemies"), Awake(ShadowGodsSites::Valcrest), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsProvingFarOutTest, "ShadowGods.World.ProvingBuildsFarOut", ShadowGodsSiteTests::Flags)
bool FShadowGodsProvingFarOutTest::RunTest(const FString& Parameters)
{
	// The spike for coordinates far from the origin, 300 km out: the Proving builds where it
	// should, its people and enemies stand clear of walls on solid ground, and the navmesh finds a
	// path across it. Movement and rigid bodies need a ticking world: -SGSiteSpike walks a character
	// along the navmesh and drops a crate there, and at Valcrest for the control, in a live game.
	FShadowGodsTestWorld TestWorld(true, true);
	UWorld* World = TestWorld.World;
	UShadowGodsSliceWorldSubsystem* Sites = UShadowGodsSliceWorldSubsystem::Get(World);
	if (!TestNotNull(TEXT("Sites"), Sites))
	{
		return false;
	}
	const double BuildStart = FPlatformTime::Seconds();
	TestTrue(TEXT("The Proving builds"), Sites->EnsureSiteBuilt(ShadowGodsSites::Proving, EShadowGodsSiteLayer::Gameplay));
	AddInfo(FString::Printf(TEXT("The Proving built its collision and gameplay in %.3f s."), FPlatformTime::Seconds() - BuildStart));
	TestTrue(TEXT("Its gameplay layer is built"), Sites->IsSiteBuilt(ShadowGodsSites::Proving, EShadowGodsSiteLayer::Gameplay));
	const IShadowGodsContinentSite* Proving = Sites->GetSite(ShadowGodsSites::Proving);
	const FBox Bounds = Proving->GetBounds();
	TestTrue(TEXT("The Proving lies about 300 km from the origin"), FMath::IsNearlyEqual(Bounds.GetCenter().Size2D(), 3.0e7, 5.0e4));

	FVector Landing, Shrine, Warden, Field, Court;
	TestTrue(TEXT("Landing"), Sites->GetPointOfInterest(TEXT("POI_ProvingLanding"), Landing));
	TestTrue(TEXT("Court"), Sites->GetPointOfInterest(TEXT("POI_ProvingCourt"), Court));
	TestTrue(TEXT("Shrine"), Sites->GetPointOfInterest(TEXT("POI_ProvingShrine"), Shrine));
	TestTrue(TEXT("Warden"), Sites->GetPointOfInterest(TEXT("POI_ProvingWarden"), Warden));
	TestTrue(TEXT("Field"), Sites->GetPointOfInterest(TEXT("POI_ProvingField"), Field));
	TestTrue(TEXT("The landing is the Proving's"), Sites->GetSiteOfPoint(TEXT("POI_ProvingLanding")) == Proving && Sites->GetSiteAt(Landing) == Proving);

	// Its people and its encounter, clear of walls, on solid ground.
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ShadowGodsProving), false);
	const FCollisionObjectQueryParams Statics(ECC_WorldStatic);
	TSet<FName> Npcs;
	for (TActorIterator<AShadowGodsNPCActor> It(World); It; ++It)
	{
		if (Bounds.IsInside(It->GetActorLocation()))
		{
			Npcs.Add(It->QuestNpcID);
			TestFalse(FString::Printf(TEXT("%s stands clear of walls"), *It->DisplayName),
				World->OverlapAnyTestByObjectType(It->GetActorLocation(), FQuat::Identity, Statics, FCollisionShape::MakeCapsule(30.f, 60.f), Query));
		}
	}
	for (const TCHAR* Id : { TEXT("npc_proving_keeper"), TEXT("npc_proving_shrine"), TEXT("npc_proving_warden") })
	{
		TestTrue(FString::Printf(TEXT("%s is placed"), Id), Npcs.Contains(Id));
	}
	int32 Wights = 0;
	for (TActorIterator<AShadowGodsEnemyCharacterBase> It(World); It; ++It)
	{
		if (Bounds.IsInside(It->GetActorLocation()))
		{
			Wights += It->EncounterID == TEXT("Encounter_Proving") ? 1 : 0;
		}
	}
	TestEqual(TEXT("The field's encounter has its 2 enemies"), Wights, 2);
	for (const FVector& Point : { Landing, Shrine, Warden, Field })
	{
		FHitResult Ground;
		TestTrue(FString::Printf(TEXT("Ground under %s"), *Point.ToCompactString()), World->LineTraceSingleByObjectType(Ground, Point, Point - FVector(0.f, 0.f, 400.f), Statics, Query));
		TestTrue(FString::Printf(TEXT("The floor at %s is where the site put it"), *Point.ToCompactString()), FMath::IsNearlyEqual(Ground.ImpactPoint.Z, Point.Z - 100.f, 2.0));
	}

	// The navmesh, built in one go over both sites' bounds as the game builds it tile by tile. The
	// path goes from the landing into the court (round its wall, through its gate); an NPC's spot
	// is no goal, as its capsule cuts a hole in the navmesh.
	UShadowGodsNavigationSystem* Navigation = Cast<UShadowGodsNavigationSystem>(FNavigationSystem::GetCurrent<UNavigationSystemV1>(World));
	if (!TestNotNull(TEXT("The test world has the project's navigation system"), Navigation))
	{
		return false;
	}
	TestTrue(TEXT("The Proving registered its own navigation bounds"), Navigation->GetRuntimeBounds(ShadowGodsSites::Proving).IsValid != 0);
	const double NavStart = FPlatformTime::Seconds();
	Navigation->GatherNavigationBounds();
	// A test world spawns no navigation data by itself: ask for the default (the RecastNavMesh) first.
	const ARecastNavMesh* NavMesh = Cast<ARecastNavMesh>(Navigation->GetDefaultNavDataInstance(FNavigationSystem::Create));
	Navigation->Build();
	for (int32 Step = 0; Step < 400 && Navigation->IsNavigationBuildInProgress(); ++Step)
	{
		Navigation->Tick(0.05f);
		FPlatformProcess::Sleep(0.01f);
	}
	NavMesh = Cast<ARecastNavMesh>(Navigation->GetDefaultNavDataInstance(FNavigationSystem::DontCreate));
	AddInfo(FString::Printf(TEXT("Navmesh built in %.2f s: %s, %d tiles with data, tile size %.0f cm (%d supported agents)."), FPlatformTime::Seconds() - NavStart,
		*GetNameSafe(NavMesh), NavMesh ? NavMesh->GetNumActiveTiles() : 0, NavMesh ? NavMesh->GetTileSizeUU() : 0.f, Navigation->GetSupportedAgents().Num()));
	FNavLocation OnNavmesh;
	TestTrue(TEXT("The landing, 300 km out, lies on the navmesh"), Navigation->ProjectPointToNavigation(Landing, OnNavmesh, FVector(100.f, 100.f, 250.f)));
	UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, Landing, Court);
	if (TestTrue(TEXT("The navmesh finds a path from the landing into the court, 300 km out"), Path && Path->IsValid() && !Path->IsPartial()))
	{
		double Length = 0.0;
		for (int32 Index = 1; Index < Path->PathPoints.Num(); ++Index)
		{
			Length += FVector::Dist(Path->PathPoints[Index - 1], Path->PathPoints[Index]);
			TestTrue(TEXT("Every path point lies on the Proving"), Bounds.IsInside(Path->PathPoints[Index]));
		}
		AddInfo(FString::Printf(TEXT("Path: %d points, %.0f cm (straight line %.0f cm)."), Path->PathPoints.Num(), Length, FVector::Dist(Landing, Court)));
		TestTrue(TEXT("The path goes round the court's wall to its gate"), Length > FVector::Dist2D(Landing, Court) + 300.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsProvingRoutesTest, "ShadowGods.World.Proving.RoutesClearTheIsland", ShadowGodsSiteTests::Flags)
bool FShadowGodsProvingRoutesTest::RunTest(const FString& Parameters)
{
	// Agents without a navmesh walk the Proving's plan leg by leg (FShadowGodsSitePlan): between
	// every pair of its points of interest no leg may cut through a wall, the obelisk or a rail,
	// and walking each route with replanning arrives. The template for <C>.RoutesClearTheCapital.
	FShadowGodsTestWorld TestWorld(true);
	UShadowGodsSliceWorldSubsystem* Sites = UShadowGodsSliceWorldSubsystem::Get(TestWorld.World);
	if (!TestNotNull(TEXT("Sites"), Sites) || !TestTrue(TEXT("The Proving builds"), Sites->EnsureSiteBuilt(ShadowGodsSites::Proving, EShadowGodsSiteLayer::Collision)))
	{
		return false;
	}
	TArray<FName> Places;
	TArray<FVector> Starts;
	for (const TPair<FName, FVector>& Point : Sites->GetPointsOfInterest())
	{
		if (Sites->GetSiteOfPoint(Point.Key) == Sites->GetSite(ShadowGodsSites::Proving))
		{
			Places.Add(Point.Key);
			Starts.Add(Point.Value);
		}
	}
	TestTrue(TEXT("The Proving has its places"), Places.Num() >= 5);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ShadowGodsProvingRoute), false);
	const FCollisionObjectQueryParams Statics(ECC_WorldStatic);
	int32 Legs = 0;
	for (const FVector& Start : Starts)
	{
		for (const FName& Goal : Places)
		{
			FVector GoalLocation;
			Sites->GetPointOfInterest(Goal, GoalLocation);
			TArray<FVector> Route;
			Sites->GetRoute(Start, Goal, Route);
			TestTrue(TEXT("A route ends at its goal"), Route.Num() > 0 && Route.Last().Equals(GoalLocation, 1.0));
			FVector Previous = Start;
			for (const FVector& Point : Route)
			{
				if (FVector::Dist2D(Previous, Point) > 1.f)
				{
					++Legs;
					FHitResult Hit;
					if (TestWorld.World->SweepSingleByObjectType(Hit, Previous + FVector(0.f, 0.f, 20.f), Point + FVector(0.f, 0.f, 20.f), FQuat::Identity, Statics, FCollisionShape::MakeCapsule(34.f, 70.f), Query) && !Hit.bStartPenetrating)
					{
						AddError(FString::Printf(TEXT("Route to %s: leg %s -> %s runs into %s"), *Goal.ToString(), *Previous.ToCompactString(), *Point.ToCompactString(), *GetNameSafe(Hit.GetActor())));
					}
				}
				Previous = Point;
			}

			// Walked with a replan every 2 s, as the bot does: it must arrive, never going back and forth.
			FVector Position = Start;
			bool bArrived = false;
			for (int32 Step = 0; Step < 400 && !bArrived; ++Step)
			{
				Sites->GetRoute(Position, Goal, Route);
				for (int32 Stride = 0, Index = 0; Stride < 12 && Index < Route.Num(); ++Stride)
				{
					const FVector ToNext = (Route[Index] - Position) * FVector(1.f, 1.f, 0.f);
					if (ToNext.Size() <= 60.f)
					{
						Position = FVector(Route[Index].X, Route[Index].Y, Position.Z);
						++Index;
					}
					else
					{
						Position += ToNext.GetSafeNormal() * 60.f;
					}
				}
				bArrived = FVector::Dist2D(Position, GoalLocation) < 100.f;
			}
			TestTrue(FString::Printf(TEXT("Walking from %s reaches %s"), *Start.ToCompactString(), *Goal.ToString()), bArrived);
		}
	}
	TestTrue(TEXT("Some legs were checked"), Legs > 10);
	return true;
}

#endif
