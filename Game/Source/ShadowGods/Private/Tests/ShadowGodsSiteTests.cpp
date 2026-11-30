#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/ShadowGodsTestWorld.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/PlayerStart.h"
#include "Net/ShadowGodsNPCActor.h"
#include "ProceduralMeshComponent.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"

// The world's sites (Game/Docs/kingdoms-implementation-plan.md, section 2): Valcrest builds exactly
// as it did before the site refactor.

namespace ShadowGodsSiteTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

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

#endif
