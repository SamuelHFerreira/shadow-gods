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
#include "Engine/StaticMeshActor.h"
#include "GameFramework/PlayerStart.h"
#include "Net/ShadowGodsNPCActor.h"
#include "ProceduralMeshComponent.h"
#include "World/ShadowGodsContinentSite.h"
#include "World/ShadowGodsRosterTypes.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"

// The world's sites (Game/Docs/kingdoms-implementation-plan.md, section 2): Valcrest builds exactly
// as it did before the site refactor; roster and encounter rows spawn on their sites' spots and
// follow the world's events.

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
	for (const TPair<FName, FVector>& Point : Slice->GetPointsOfInterest())
	{
		PointSum += FMath::Abs(Point.Value.X) + FMath::Abs(Point.Value.Y) + FMath::Abs(Point.Value.Z);
	}

	AddInfo(FString::Printf(TEXT("Valcrest: %d blocks, %d static mesh actors, %d hill chunks, %d NPCs, %d enemies, %d player starts, %d points of interest; sums: location %.3f, scale %.4f, rotation %.3f, points %.3f"),
		Slice->GetBlockoutActorCount(), StaticMeshActors, HillChunks, Npcs, Enemies, PlayerStarts, Slice->GetPointsOfInterest().Num(), LocationSum, ScaleSum, RotationSum, PointSum));

	TestEqual(TEXT("Blockout blocks"), Slice->GetBlockoutActorCount(), Baseline::Blocks);
	TestEqual(TEXT("Static mesh blocks"), StaticMeshActors, Baseline::StaticMeshActors);
	TestEqual(TEXT("Hill chunks with collision"), HillChunks, Baseline::HillChunks);
	TestEqual(TEXT("NPCs"), Npcs, Baseline::Npcs);
	TestEqual(TEXT("Enemies"), Enemies, Baseline::Enemies);
	TestEqual(TEXT("Player starts"), PlayerStarts, Baseline::PlayerStarts);
	TestEqual(TEXT("Points of interest"), Slice->GetPointsOfInterest().Num(), Baseline::PointsOfInterest);
	TestTrue(FString::Printf(TEXT("Block locations unchanged (%.3f, was %.3f)"), LocationSum, Baseline::LocationSum), FMath::IsNearlyEqual(LocationSum, Baseline::LocationSum, 1.0));
	TestTrue(FString::Printf(TEXT("Block sizes unchanged (%.4f, was %.4f)"), ScaleSum, Baseline::ScaleSum), FMath::IsNearlyEqual(ScaleSum, Baseline::ScaleSum, 0.01));
	TestTrue(FString::Printf(TEXT("Block rotations unchanged (%.3f, was %.3f)"), RotationSum, Baseline::RotationSum), FMath::IsNearlyEqual(RotationSum, Baseline::RotationSum, 0.1));
	TestTrue(FString::Printf(TEXT("Points of interest unchanged (%.3f, was %.3f)"), PointSum, Baseline::PointSum), FMath::IsNearlyEqual(PointSum, Baseline::PointSum, 1.0));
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
	// The server puts the AI of a site with no player to sleep once its grace is over, and wakes it
	// as soon as one arrives.
	FShadowGodsTestWorld TestWorld(true);
	UShadowGodsSliceWorldSubsystem* Sites = UShadowGodsSliceWorldSubsystem::Get(TestWorld.World);
	if (!TestNotNull(TEXT("Sites"), Sites))
	{
		return false;
	}
	FVector Herald;
	Sites->GetPointOfInterest(UShadowGodsSliceWorldSubsystem::POI_Herald, Herald);
	auto Awake = [&TestWorld]()
	{
		int32 Count = 0;
		for (TActorIterator<AShadowGodsEnemyCharacterBase> It(TestWorld.World); It; ++It)
		{
			Count += It->IsActorTickEnabled() && It->GetCharacterMovement()->IsComponentTickEnabled() ? 1 : 0;
		}
		return Count;
	};
	const int32 Enemies = Awake();
	TestTrue(TEXT("Valcrest's enemies are awake once built"), Enemies > 20);

	Sites->UpdateSites(UShadowGodsSliceWorldSubsystem::SleepAfterSeconds * 0.5, {});
	TestFalse(TEXT("Within its grace, an empty site stays awake"), Sites->IsSiteAsleep(ShadowGodsSites::Valcrest));
	Sites->UpdateSites(1000.0, {});
	TestTrue(TEXT("With nobody there, Valcrest sleeps"), Sites->IsSiteAsleep(ShadowGodsSites::Valcrest));
	TestEqual(TEXT("...all its enemies"), Awake(), 0);
	Sites->UpdateSites(1001.0, { Herald });
	TestFalse(TEXT("A player in Millhaven wakes it"), Sites->IsSiteAsleep(ShadowGodsSites::Valcrest));
	TestEqual(TEXT("...all its enemies, as they were"), Awake(), Enemies);
	return true;
}

#endif
