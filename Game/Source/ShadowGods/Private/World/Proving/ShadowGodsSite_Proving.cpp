#include "World/ShadowGodsContinentSite.h"
#include "World/ShadowGodsSitePlan.h"
#include "World/ShadowGodsBlockoutBuilder.h"
#include "World/ShadowGodsArtBuilderBase.h"
#include "World/ShadowGodsSliceLayout.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "Components/PointLightComponent.h"
#include "Engine/PointLight.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

/**
 * The Proving: a test island 300 km south of Valcrest (Game/Docs/kingdoms-implementation-plan.md,
 * section 1), the farthest any site lies from the world's origin. It holds the spike for
 * coordinates far from the origin (navigation, movement, physics, shadows and Lumen out there; see
 * ShadowGods.World.ProvingBuildsFarOut), is the voyage test bed, and is the template for the
 * continents: a site that authors everything in its own space, a walkable plan for the routes
 * (FShadowGodsSitePlan), its NPCs and enemies as data (DT_Roster.csv, DT_Encounters.csv rows
 * anchored on its spots), and an art builder on FShadowGodsArtBuilderBase.
 *
 * The island: a 200 m plateau on cliffs over the sea, walled at its edge. A deck runs out east to
 * the landing, where the keeper waits by the mooring mast (his ferry goes back to Millhaven's
 * mast). An obelisk stands in the middle, where the Warden of the Proving keeps watch; a walled
 * court in the north-west holds the shrine, through a gate in its south wall; two wights haunt the
 * field in the south-east.
 */
namespace ShadowGodsProving
{
	/**
	 * 300 km south of Valcrest's origin (UE axes: +X north, +Y east). -SGProvingKm=<km> moves it
	 * (development builds), to try the spike at other distances.
	 */
	FVector GetOrigin()
	{
		double Kilometres = 300.0;
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("SGProvingKm="), Kilometres);
#endif
		return FVector(-Kilometres * 100000.0, 0.0, 0.0);
	}
	constexpr float IslandHalf = 10000.f;
	constexpr float CliffDepth = 3000.f;
	constexpr float SeaZ = -2900.f;
	constexpr float RimHeight = 250.f;
	constexpr float RimThickness = 60.f;
	/** The rim's opening for the deck, either side of its axis. */
	constexpr float RimGapHalf = 400.f;
	constexpr float DeckHalfWidth = 300.f;
	constexpr float DeckRootY = IslandHalf - 300.f;
	constexpr float DeckEndY = IslandHalf + 2400.f;
	constexpr float RailHeight = 150.f;
	const FVector2D MastCenter(520.f, IslandHalf + 2250.f);
	constexpr float MastRadius = 100.f;
	constexpr float MastTop = 2200.f;
	constexpr float ObeliskRadius = 150.f;
	constexpr float ObeliskHeight = 900.f;
	/** The court: north and south ends (X), west and east sides (Y), and its gate in the south wall. */
	constexpr float CourtSouthX = 3000.f;
	constexpr float CourtNorthX = 7000.f;
	constexpr float CourtWestY = -7000.f;
	constexpr float CourtEastY = -3000.f;
	constexpr float CourtGateY = -5000.f;
	constexpr float CourtGateHalf = 400.f;
	constexpr float CourtWallHeight = 450.f;
	constexpr float CourtWallThickness = 80.f;
	const FVector2D ShrineSpot(5500.f, -5000.f);
	const FVector2D ShrinePillar(5650.f, -5150.f);
	const FVector2D WardenSpot(0.f, -700.f);
	const FVector2D FieldSpot(-5500.f, 4500.f);
	const FVector2D LandingSpot(0.f, IslandHalf + 1500.f);
	const FVector2D KeeperSpot(180.f, IslandHalf + 2000.f);

	const FName POI_Landing(TEXT("POI_ProvingLanding"));
	const FName POI_Shrine(TEXT("POI_ProvingShrine"));
	const FName POI_Warden(TEXT("POI_ProvingWarden"));
	const FName POI_Field(TEXT("POI_ProvingField"));
	const FName POI_Court(TEXT("POI_ProvingCourt"));

	const FLinearColor CliffColor(0.18f, 0.17f, 0.16f);
	const FLinearColor TurfColor(0.12f, 0.16f, 0.06f);
	const FLinearColor SeaColor(0.02f, 0.05f, 0.07f);

	/** Standing height (the floor plus 100 cm), like every point of interest. */
	FVector Stand(const FVector2D& Spot) { return FVector(Spot, 100.f); }

	FShadowGodsSitePlan MakePlan()
	{
		FShadowGodsSitePlan Plan;
		Plan.Places.Add(POI_Landing, Stand(LandingSpot));
		Plan.Places.Add(POI_Shrine, Stand(ShrineSpot));
		Plan.Places.Add(POI_Warden, Stand(WardenSpot));
		Plan.Places.Add(POI_Field, Stand(FieldSpot));
		Plan.Places.Add(POI_Court, Stand(FVector2D(CourtSouthX + 800.f, CourtGateY)));

		Plan.Spots.Add(TEXT("Spot_Proving_Keeper"), FTransform(FRotator(0.f, -90.f, 0.f), Stand(KeeperSpot)));
		Plan.Spots.Add(TEXT("Spot_Proving_Shrine"), FTransform(FRotator(0.f, 180.f, 0.f), Stand(ShrineSpot)));
		Plan.Spots.Add(TEXT("Spot_Proving_Warden"), FTransform(FRotator(0.f, 90.f, 0.f), Stand(WardenSpot)));
		Plan.Spots.Add(TEXT("Spot_Proving_Field"), FTransform(FRotator(0.f, 0.f, 0.f), FVector(FieldSpot, 110.f)));

		// Walkable: the plateau inside its rim, and the deck through the rim's opening.
		Plan.AddArea(FVector(0.f, 0.f, 100.f), FVector2D(IslandHalf - RimThickness - 90.f));
		Plan.AddArea(FVector(0.f, (DeckRootY + DeckEndY) * 0.5f, 100.f), FVector2D(DeckHalfWidth - 70.f, (DeckEndY - DeckRootY) * 0.5f - 60.f));
		// In the way: the obelisk, the shrine's pillar, the court's walls either side of the gate.
		Plan.AddRoundBlocker(FVector2D::ZeroVector, ObeliskRadius);
		Plan.AddRoundBlocker(ShrinePillar, 70.f);
		const float Half = CourtWallThickness * 0.5f;
		Plan.AddBoxBlocker(FVector2D(CourtNorthX, (CourtWestY + CourtEastY) * 0.5f), FVector2D(Half, (CourtEastY - CourtWestY) * 0.5f + Half));
		Plan.AddBoxBlocker(FVector2D((CourtSouthX + CourtNorthX) * 0.5f, CourtWestY), FVector2D((CourtNorthX - CourtSouthX) * 0.5f + Half, Half));
		Plan.AddBoxBlocker(FVector2D((CourtSouthX + CourtNorthX) * 0.5f, CourtEastY), FVector2D((CourtNorthX - CourtSouthX) * 0.5f + Half, Half));
		Plan.AddBoxBlocker(FVector2D(CourtSouthX, (CourtWestY + CourtGateY - CourtGateHalf) * 0.5f), FVector2D(Half, (CourtGateY - CourtGateHalf - CourtWestY) * 0.5f));
		Plan.AddBoxBlocker(FVector2D(CourtSouthX, (CourtGateY + CourtGateHalf + CourtEastY) * 0.5f), FVector2D(Half, (CourtEastY - CourtGateY - CourtGateHalf) * 0.5f));

		// The graph: the deck, a ring round the obelisk, and on to the court's gate, the field and the Warden.
		const int32 Landing = Plan.AddNode(Stand(LandingSpot), TEXT("Landing"));
		const int32 DeckRoot = Plan.AddNode(Stand(FVector2D(0.f, DeckRootY - 300.f)), TEXT("DeckRoot"));
		const int32 East = Plan.AddNode(Stand(FVector2D(0.f, 1300.f)), TEXT("East"));
		const int32 North = Plan.AddNode(Stand(FVector2D(1300.f, 0.f)), TEXT("North"));
		const int32 West = Plan.AddNode(Stand(FVector2D(0.f, -1300.f)), TEXT("West"));
		const int32 South = Plan.AddNode(Stand(FVector2D(-1300.f, 0.f)), TEXT("South"));
		const int32 GateOut = Plan.AddNode(Stand(FVector2D(CourtSouthX - 800.f, CourtGateY)), TEXT("GateOut"));
		const int32 GateIn = Plan.AddNode(Stand(FVector2D(CourtSouthX + 800.f, CourtGateY)), TEXT("GateIn"));
		const int32 Shrine = Plan.AddNode(Stand(ShrineSpot - FVector2D(300.f, 0.f)), TEXT("Shrine"));
		const int32 Field = Plan.AddNode(Stand(FieldSpot), TEXT("Field"));
		const int32 Warden = Plan.AddNode(Stand(WardenSpot - FVector2D(0.f, 300.f)), TEXT("Warden"));
		Plan.AddEdge(Landing, DeckRoot, DeckHalfWidth - 70.f);
		Plan.AddEdge(DeckRoot, East, 600.f);
		Plan.AddEdge(East, North, 400.f);
		Plan.AddEdge(North, West, 400.f);
		Plan.AddEdge(West, South, 400.f);
		Plan.AddEdge(South, East, 400.f);
		Plan.AddEdge(West, GateOut, 400.f);
		Plan.AddEdge(GateOut, GateIn, CourtGateHalf - 90.f);
		Plan.AddEdge(GateIn, Shrine, 400.f);
		Plan.AddEdge(South, Field, 400.f);
		Plan.AddEdge(West, Warden, 300.f);
		return Plan;
	}
}

/** Dresses the island with the art plugin's surfaces (the template for FShadowGodsArt_<C>). */
class FShadowGodsArt_Proving : public FShadowGodsArtBuilderBase
{
public:
	using FShadowGodsArtBuilderBase::FShadowGodsArtBuilderBase;

	int32 Build()
	{
		using namespace ShadowGodsProving;
		const FName SurfaceGrass(TEXT("Ground_AutumnGrass"));
		const FName SurfaceRock(TEXT("Stone_Rock"));
		const FName SurfaceMasonry(TEXT("Stone_Masonry"));
		const FName SurfaceDarkMasonry(TEXT("Stone_Masonry:Dark"));
		const FName SurfacePlanks(TEXT("Wood_Planks"));
		const FName SurfaceDarkPlanks(TEXT("Wood_Planks:Dark"));
		const FName SurfaceGilt(TEXT("Metal_DarkSteel:Gold"));
		const FName SurfaceWater(TEXT("Stone_Rock:Water"));
		const FName SurfaceGlow(TEXT("Glow_Candle"));
		/** FShadowGodsMeshBuilder::AddBox's face bits: +X -X +Y -Y +Z -Z. */
		constexpr uint8 TopFace = 1 << 4;

		// The plateau: turf on top, rough cliffs falling to the sea, the sea round it.
		{
			FShadowGodsMeshBuilder Land(7101);
			Land.AddBox(SurfaceGrass, FVector(0.f, 0.f, -5.f), FVector(IslandHalf, IslandHalf, 5.f), static_cast<uint8>(0x3F & ~TopFace));
			// The cliffs' top stays under the turf whatever the roughness (60 cm) does to its corners.
			Land.AddRoughBox(SurfaceRock, FVector(0.f, 0.f, -CliffDepth * 0.5f - 40.f), FVector(IslandHalf + 40.f, IslandHalf + 40.f, CliffDepth * 0.5f - 40.f), 60.f);
			for (int32 Index = 0; Index < 40; ++Index)
			{
				// Boulders fallen at the cliffs' feet.
				const float Angle = Index * 9.f + Land.GetRandom().FRandRange(-3.f, 3.f);
				const FVector2D Dir = FVector2D(FMath::Cos(FMath::DegreesToRadians(Angle)), FMath::Sin(FMath::DegreesToRadians(Angle)));
				const float Reach = IslandHalf / FMath::Max(FMath::Abs(Dir.X), FMath::Abs(Dir.Y)) + Land.GetRandom().FRandRange(100.f, 900.f);
				// AddBlob's noise is relative to the radius (0.18: rough, not spiky); flattened where it sits.
				Land.AddBlob(SurfaceRock, FVector(Dir * Reach, SeaZ + 100.f), FVector(Land.GetRandom().FRandRange(300.f, 900.f)), 2, 0.18f, 1.6f, -0.3f);
			}
			Spawn(Land, TEXT("Proving_Land"));
			FShadowGodsMeshBuilder Sea(7102);
			Sea.AddQuad(SurfaceWater, FVector(-200000.f, -200000.f, SeaZ), FVector(200000.f, -200000.f, SeaZ), FVector(200000.f, 200000.f, SeaZ), FVector(-200000.f, 200000.f, SeaZ), FVector::UpVector);
			Spawn(Sea, TEXT("Proving_Sea"), false, false);
		}

		// The rim's walls, the court's walls, the obelisk and the shrine.
		{
			FShadowGodsMeshBuilder Stone(7103);
			auto Wall = [&Stone](const FVector2D& From, const FVector2D& To, float Height, float Thickness, FName Surface)
			{
				const FVector2D Delta = To - From;
				Stone.AddOrientedBox(Surface, FVector((From + To) * 0.5f, Height * 0.5f), FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X)), 0.f),
					FVector(Delta.Size() * 0.5f, Thickness * 0.5f, Height * 0.5f), 4.f);
			};
			const float E = IslandHalf - RimThickness * 0.5f;
			Wall(FVector2D(-E, -E), FVector2D(E, -E), RimHeight, RimThickness, SurfaceMasonry);
			Wall(FVector2D(-E, -E), FVector2D(-E, E), RimHeight, RimThickness, SurfaceMasonry);
			Wall(FVector2D(E, -E), FVector2D(E, E), RimHeight, RimThickness, SurfaceMasonry);
			Wall(FVector2D(-E, E), FVector2D(-RimGapHalf, E), RimHeight, RimThickness, SurfaceMasonry);
			Wall(FVector2D(RimGapHalf, E), FVector2D(E, E), RimHeight, RimThickness, SurfaceMasonry);
			Wall(FVector2D(CourtNorthX, CourtWestY), FVector2D(CourtNorthX, CourtEastY), CourtWallHeight, CourtWallThickness, SurfaceDarkMasonry);
			Wall(FVector2D(CourtSouthX, CourtWestY), FVector2D(CourtNorthX, CourtWestY), CourtWallHeight, CourtWallThickness, SurfaceDarkMasonry);
			Wall(FVector2D(CourtSouthX, CourtEastY), FVector2D(CourtNorthX, CourtEastY), CourtWallHeight, CourtWallThickness, SurfaceDarkMasonry);
			Wall(FVector2D(CourtSouthX, CourtWestY), FVector2D(CourtSouthX, CourtGateY - CourtGateHalf), CourtWallHeight, CourtWallThickness, SurfaceDarkMasonry);
			Wall(FVector2D(CourtSouthX, CourtGateY + CourtGateHalf), FVector2D(CourtSouthX, CourtEastY), CourtWallHeight, CourtWallThickness, SurfaceDarkMasonry);
			Stone.AddCylinder(SurfaceDarkMasonry, FVector::ZeroVector, ObeliskRadius + 40.f, ObeliskRadius * 0.6f, ObeliskHeight, 8, false, false);
			Stone.AddCone(SurfaceGilt, FVector(0.f, 0.f, ObeliskHeight), FVector(0.f, 0.f, ObeliskHeight + 160.f), ObeliskRadius * 0.6f, 8);
			Stone.AddCylinder(SurfaceMasonry, FVector(ShrinePillar, 0.f), 70.f, 55.f, 300.f, 10, false, true);
			Stone.AddBlob(SurfaceGlow, FVector(ShrinePillar, 330.f), FVector(32.f), 1, 0.f, 0.f);
			Spawn(Stone, TEXT("Proving_Stone"));
		}

		// The deck out to the landing, its rails, and the mooring mast.
		{
			FShadowGodsMeshBuilder Deck(7104);
			const float Middle = (DeckRootY + DeckEndY) * 0.5f;
			const float HalfLength = (DeckEndY - DeckRootY) * 0.5f;
			Deck.AddBox(SurfacePlanks, FVector(0.f, Middle, -60.f), FVector(DeckHalfWidth, HalfLength, 60.f));
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Deck.AddBox(SurfaceDarkPlanks, FVector(Side * (DeckHalfWidth + 12.f), Middle + 150.f, RailHeight * 0.5f), FVector(12.f, HalfLength - 150.f, RailHeight * 0.5f));
				for (float Y = DeckRootY + 600.f; Y < DeckEndY; Y += 600.f)
				{
					Deck.AddCylinder(SurfaceDarkPlanks, FVector(Side * (DeckHalfWidth - 40.f), Y, SeaZ), 35.f, 30.f, -SeaZ - 120.f, 8, false, false);
				}
			}
			Deck.AddBox(SurfaceDarkPlanks, FVector(0.f, DeckEndY - 12.f, RailHeight * 0.5f), FVector(DeckHalfWidth + 24.f, 12.f, RailHeight * 0.5f));
			Deck.AddCylinder(SurfaceDarkPlanks, FVector(MastCenter, SeaZ), MastRadius, MastRadius * 0.8f, MastTop - SeaZ, 10, false, true);
			Spawn(Deck, TEXT("Proving_Deck"));
		}
		return Triangles;
	}
};

class FShadowGodsSite_Proving : public IShadowGodsContinentSite
{
public:
	FShadowGodsSite_Proving()
		: Plan(ShadowGodsProving::MakePlan())
		, Frame(ShadowGodsProving::GetOrigin())
	{
	}

	virtual FName GetContinentID() const override { return ShadowGodsSites::Proving; }
	virtual FTransform GetFrame() const override { return Frame; }

	virtual FBox GetBounds() const override
	{
		using namespace ShadowGodsProving;
		return FBox(Frame.TransformPosition(FVector(-IslandHalf - 600.f, -IslandHalf - 600.f, -CliffDepth - 200.f)),
			Frame.TransformPosition(FVector(IslandHalf + 600.f, DeckEndY + 600.f, 1500.f)));
	}

	virtual void GetPointsOfInterest(TMap<FName, FVector>& Out) const override
	{
		for (const TPair<FName, FVector>& Place : Plan.Places)
		{
			Out.Add(Place.Key, Frame.TransformPosition(Place.Value));
		}
	}

	virtual bool FindSpot(FName SpotID, FTransform& Out) const override
	{
		const FTransform* Spot = Plan.Spots.Find(SpotID);
		if (!Spot)
		{
			return false;
		}
		Out = *Spot * Frame;
		return true;
	}

	virtual void BuildCollision(FShadowGodsSiteContext& Context) override
	{
		using namespace ShadowGodsProving;
		using namespace ShadowGodsSliceLayout;
		FShadowGodsBlockoutBuilder& Blockout = Context.Blockout;

		// The plateau and its cliffs, the sea far below (the look only).
		Blockout.SpawnBox(FVector(0.f, 0.f, -CliffDepth * 0.5f), FVector(IslandHalf * 2.f, IslandHalf * 2.f, CliffDepth), CliffColor);
		Blockout.SpawnCosmetic(Blockout.GetCube(), FVector(0.f, 0.f, 1.f), FRotator::ZeroRotator, FVector(IslandHalf * 2.f / 100.f - 1.f, IslandHalf * 2.f / 100.f - 1.f, 0.02f), TurfColor);
		Blockout.SpawnCosmetic(Blockout.GetCube(), FVector(0.f, 0.f, SeaZ), FRotator::ZeroRotator, FVector(4000.f, 4000.f, 0.1f), SeaColor);

		// The rim, open where the deck leaves.
		const float E = IslandHalf - RimThickness * 0.5f;
		Blockout.SpawnWallSegment(FVector(-E, -E, 0.f), FVector(E, -E, 0.f), RimHeight, RimThickness, DarkStoneColor);
		Blockout.SpawnWallSegment(FVector(-E, -E, 0.f), FVector(-E, E, 0.f), RimHeight, RimThickness, DarkStoneColor);
		Blockout.SpawnWallSegment(FVector(E, -E, 0.f), FVector(E, E, 0.f), RimHeight, RimThickness, DarkStoneColor);
		Blockout.SpawnWallSegment(FVector(-E, E, 0.f), FVector(-RimGapHalf, E, 0.f), RimHeight, RimThickness, DarkStoneColor);
		Blockout.SpawnWallSegment(FVector(RimGapHalf, E, 0.f), FVector(E, E, 0.f), RimHeight, RimThickness, DarkStoneColor);

		// The deck, its rails and the mooring mast beside its end.
		const float Middle = (DeckRootY + DeckEndY) * 0.5f;
		Blockout.SpawnBox(FVector(0.f, Middle, -60.f), FVector(DeckHalfWidth * 2.f, DeckEndY - DeckRootY, 120.f), WallColor);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Blockout.SpawnBox(FVector(Side * (DeckHalfWidth + 12.f), Middle + 150.f, RailHeight * 0.5f), FVector(24.f, DeckEndY - DeckRootY - 300.f, RailHeight), TrunkColor);
		}
		Blockout.SpawnBox(FVector(0.f, DeckEndY - 12.f, RailHeight * 0.5f), FVector(DeckHalfWidth * 2.f + 48.f, 24.f, RailHeight), TrunkColor);
		Blockout.SpawnBlock(Blockout.GetCylinder(), FVector(MastCenter, (SeaZ + MastTop) * 0.5f), FRotator::ZeroRotator, FVector(MastRadius / 50.f, MastRadius / 50.f, (MastTop - SeaZ) / 100.f), DarkStoneColor);

		// The obelisk in the middle; the court with its gate; the shrine's pillar inside it.
		Blockout.SpawnBlock(Blockout.GetCylinder(), FVector(0.f, 0.f, ObeliskHeight * 0.5f), FRotator::ZeroRotator, FVector(ObeliskRadius / 50.f, ObeliskRadius / 50.f, ObeliskHeight / 100.f), DarkStoneColor);
		Blockout.SpawnWallSegment(FVector(CourtNorthX, CourtWestY, 0.f), FVector(CourtNorthX, CourtEastY, 0.f), CourtWallHeight, CourtWallThickness, StoneColor);
		Blockout.SpawnWallSegment(FVector(CourtSouthX, CourtWestY, 0.f), FVector(CourtNorthX, CourtWestY, 0.f), CourtWallHeight, CourtWallThickness, StoneColor);
		Blockout.SpawnWallSegment(FVector(CourtSouthX, CourtEastY, 0.f), FVector(CourtNorthX, CourtEastY, 0.f), CourtWallHeight, CourtWallThickness, StoneColor);
		Blockout.SpawnWallSegment(FVector(CourtSouthX, CourtWestY, 0.f), FVector(CourtSouthX, CourtGateY - CourtGateHalf, 0.f), CourtWallHeight, CourtWallThickness, StoneColor);
		Blockout.SpawnWallSegment(FVector(CourtSouthX, CourtGateY + CourtGateHalf, 0.f), FVector(CourtSouthX, CourtEastY, 0.f), CourtWallHeight, CourtWallThickness, StoneColor);
		Blockout.SpawnBlock(Blockout.GetCylinder(), FVector(ShrinePillar, 150.f), FRotator::ZeroRotator, FVector(0.7f, 0.7f, 3.f), ShrineColor);

		// Graves in the field (the look only: they stand clear of the routes).
		FRandomStream Random(9301);
		for (int32 Index = 0; Index < 14; ++Index)
		{
			const FVector2D Spot = FieldSpot + FVector2D(Random.FRandRange(-2200.f, 2200.f), Random.FRandRange(-2200.f, 2200.f));
			if (FVector2D::Distance(Spot, FieldSpot) > 700.f)
			{
				Blockout.SpawnCosmetic(Blockout.GetCube(), FVector(Spot, 45.f), FRotator(0.f, Random.FRandRange(-30.f, 30.f), 0.f), FVector(0.4f, 1.1f, 0.9f), GraveColor);
			}
		}
	}

	virtual void BuildLighting(FShadowGodsSiteContext& Context) override
	{
		// The shrine's warm light (with or without the art plugin's look).
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		if (APointLight* Point = Context.World.SpawnActor<APointLight>(Frame.TransformPosition(FVector(ShadowGodsProving::ShrinePillar, 380.f)), FRotator::ZeroRotator, Params))
		{
			UPointLightComponent* Light = Cast<UPointLightComponent>(Point->GetLightComponent());
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetLightColor(FLinearColor(1.f, 0.85f, 0.5f));
			Light->SetIntensity(8000.f);
			Light->SetAttenuationRadius(900.f);
		}
	}

	virtual int32 BuildArt(FShadowGodsSiteContext& Context, UShadowGodsArtSubsystem& Art) override
	{
		FShadowGodsArt_Proving Builder(Context.World, Art, Frame);
		return Builder.Build();
	}

	virtual void GetRoute(const FVector& From, const FVector& Goal, TArray<FVector>& Out) const override
	{
		Plan.GetRoute(Frame.InverseTransformPosition(From), Frame.InverseTransformPosition(Goal), Out);
		for (FVector& Point : Out)
		{
			Point = Frame.TransformPosition(Point);
		}
		// The goal exactly as asked (no round trip through the frame).
		if (Out.Num() > 0)
		{
			Out.Last() = Goal;
		}
	}

	virtual bool IsStoneUnderfoot(const FVector& Location) const override
	{
		// The court is flagged.
		using namespace ShadowGodsProving;
		const FVector Local = Frame.InverseTransformPosition(Location);
		return Local.X > CourtSouthX && Local.X < CourtNorthX && Local.Y > CourtWestY && Local.Y < CourtEastY;
	}

	virtual void GetReviewShots(TArray<FShadowGodsReviewShot>& Out) const override
	{
		using namespace ShadowGodsProving;
		auto Shot = [this, &Out](const TCHAR* Name, const FVector& Camera, const FVector& Target, float FieldOfView)
		{
			FShadowGodsReviewShot& Added = Out.AddDefaulted_GetRef();
			Added.Name = Name;
			Added.Camera = Frame.TransformPosition(Camera);
			Added.Target = Frame.TransformPosition(Target);
			Added.FieldOfView = FieldOfView;
		};
		Shot(TEXT("proving_overview"), FVector(-9000.f, 19000.f, 6500.f), FVector(0.f, 0.f, 0.f), 70.f);
		Shot(TEXT("proving_landing"), FVector(300.f, DeckEndY - 200.f, 320.f), FVector(0.f, 0.f, 450.f), 72.f);
		Shot(TEXT("proving_court"), FVector(CourtSouthX - 2200.f, CourtGateY + 1800.f, 450.f), FVector(ShrineSpot, 200.f), 70.f);
		Shot(TEXT("proving_field"), FVector(FieldSpot.X + 2400.f, FieldSpot.Y - 2400.f, 380.f), FVector(FieldSpot, 120.f), 68.f);
	}

	const FShadowGodsSitePlan& GetPlan() const { return Plan; }

private:
	FShadowGodsSitePlan Plan;
	FTransform Frame;
};

static const FShadowGodsSiteRegistrar GProvingSite(ShadowGodsSites::Proving, [] { return MakeUnique<FShadowGodsSite_Proving>(); });
