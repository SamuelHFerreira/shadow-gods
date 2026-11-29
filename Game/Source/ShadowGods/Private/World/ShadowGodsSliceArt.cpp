#include "World/ShadowGodsSliceArt.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Art/ShadowGodsLightFlickerComponent.h"
#include "Audio/ShadowGodsAudioSubsystem.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "Components/PointLightComponent.h"
#include "Engine/PointLight.h"
#include "Engine/World.h"
#include "GameFramework/RotatingMovementComponent.h"
#include "ProceduralMeshComponent.h"

using namespace ShadowGodsSliceLayout;

namespace ShadowGodsSliceArtPrivate
{
	float DistanceToSegment(const FVector2D& Point, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / FMath::Max(AB.SizeSquared(), 1.0), 0.0, 1.0);
		return static_cast<float>(FVector2D::Distance(Point, A + AB * T));
	}

	float Smooth(float Edge0, float Edge1, float X)
	{
		return FMath::SmoothStep(Edge0, Edge1, X);
	}

	uint8 ToByte(float Value)
	{
		return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Value * 255.f), 0, 255));
	}

	// Surfaces (see Game/Tools/art/generate_textures.py).
	const FName Masonry(TEXT("Stone_Masonry"));
	const FName Rock(TEXT("Stone_Rock"));
	const FName Planks(TEXT("Wood_Planks"));
	const FName DarkPlanks(TEXT("Wood_Planks:Dark"));
	const FName Bark(TEXT("Wood_Bark"));
	const FName Slate(TEXT("Roof_Slate"));
	const FName Thatch(TEXT("Roof_Thatch"));
	const FName Plaster(TEXT("Plaster_Daub"));
	const FName Rust(TEXT("Metal_RustIron"));
	const FName Steel(TEXT("Metal_DarkSteel"));
	const FName Bone(TEXT("Bone_Aged"));
	const FName Mud(TEXT("Ground_Mud"));
	const FName Grass(TEXT("Ground_AutumnGrass"));
	const FName Leaves(TEXT("Foliage_Autumn"));
	const FName Needles(TEXT("Foliage_Dark"));
	const FName Sackcloth(TEXT("Cloth_Rough:Umber"));
	const FName Terrain(TEXT("Terrain"));
}

using namespace ShadowGodsSliceArtPrivate;

FShadowGodsSliceArt::FShadowGodsSliceArt(UWorld& InWorld, UShadowGodsArtSubsystem& InArt, const FShadowGodsSliceArtLayout& InLayout, const TMap<FName, FVector>& InPointsOfInterest)
	: World(InWorld)
	, Art(InArt)
	, Layout(InLayout)
	, PointsOfInterest(InPointsOfInterest)
{
}

int32 FShadowGodsSliceArt::Build()
{
	BuildTerrain();
	BuildBoundary();
	BuildMillhaven();
	BuildCastle();
	BuildSunkenField();
	BuildThornhollow();
	BuildDuskwatch();
	BuildBarrow();
	BuildSky();
	return Triangles;
}

// --- infrastructure ----------------------------------------------------------------------------

AActor* FShadowGodsSliceArt::Spawn(const FShadowGodsMeshBuilder& Builder, const TCHAR* Label, bool bMovable, bool bCastShadow)
{
	if (Builder.IsEmpty())
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Name = MakeUniqueObjectName(World.PersistentLevel, AActor::StaticClass(), FName(FString::Printf(TEXT("Art_%s"), Label)));
	AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Actor)
	{
		return nullptr;
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Actor, TEXT("Mesh"));
	Mesh->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(bCastShadow);
	Actor->SetRootComponent(Mesh);
	Mesh->RegisterComponent();
	Builder.Commit(Mesh, [this](FName Surface) { return MaterialFor(Surface); });
	Triangles += Builder.NumTriangles();
	return Actor;
}

UMaterialInterface* FShadowGodsSliceArt::MaterialFor(FName Surface)
{
	if (UMaterialInterface** Found = Materials.Find(Surface))
	{
		return *Found;
	}
	UMaterialInterface* Result = Art.ResolveBuilderSurface(Surface);
	Materials.Add(Surface, Result);
	return Result;
}

void FShadowGodsSliceArt::SpawnLight(const FVector& Location, const FLinearColor& Color, float Intensity, float Radius, bool bFlicker, float FireVolume)
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	APointLight* Point = World.SpawnActor<APointLight>(Location, FRotator::ZeroRotator, Params);
	if (!Point)
	{
		return;
	}
	UPointLightComponent* Light = Cast<UPointLightComponent>(Point->GetLightComponent());
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetLightColor(Color);
	Light->SetIntensity(Intensity);
	Light->SetAttenuationRadius(Radius);
	Light->SetCastShadows(false);
	if (bFlicker)
	{
		UShadowGodsLightFlickerComponent* Flicker = NewObject<UShadowGodsLightFlickerComponent>(Point);
		Flicker->RegisterComponent();
		Flicker->Setup(Light);
	}
	if (FireVolume > 0.f)
	{
		if (UShadowGodsAudioSubsystem* Audio = UShadowGodsAudioSubsystem::Get(&World))
		{
			Audio->AttachLoop(Point->GetRootComponent(), TEXT("Loop_Fire"), FireVolume);
		}
	}
}

// --- terrain and boundary ----------------------------------------------------------------------

void FShadowGodsSliceArt::BuildTerrain()
{
	// Vertex colour = layer weights for M_SG_Terrain: base autumn grass, R mud, G cobbles,
	// B scorched earth, A forest floor.
	auto Weights = [](const FVector2D& P) -> FColor
	{
		const float Broad = FMath::PerlinNoise2D(P * 0.0011f);
		const float Fine = FMath::PerlinNoise2D(P * 0.0047f + FVector2D(31.7f, 7.1f));

		float Road = DistanceToSegment(P, RoadEastStart, RoadEastEnd);
		Road = FMath::Min(Road, DistanceToSegment(P, FVector2D::ZeroVector, RoadNorthEnd));
		Road = FMath::Min(Road, DistanceToSegment(P, FVector2D::ZeroVector, RoadSouthEnd));
		const float Trails = FMath::Min(
			DistanceToSegment(P, FVector2D(0.f, -3800.f), RoadEastStart),
			DistanceToSegment(P, RoadEastEnd, FVector2D(0.f, 6900.f))) + 60.f;
		Road = FMath::Min(Road, Trails);

		const float Radius = static_cast<float>(P.Size());
		float MudWeight = 1.f - Smooth(RoadHalfWidth * 0.55f, RoadHalfWidth * 1.5f, Road + Fine * 90.f);
		MudWeight = FMath::Max(MudWeight, 0.6f * Smooth(0.2f, 0.6f, Broad) * (1.f - Smooth(TownRadius - 900.f, TownRadius, Radius)));

		// Cobbles: the ring of streets round the citadel, the square before its gate, and the
		// streets out of town.
		const float RingDistance = FMath::Max(FMath::Abs(static_cast<float>(P.X)), FMath::Abs(static_cast<float>(P.Y)));
		float Cobble = 1.f - Smooth(CastleRingRadius - 300.f, CastleRingRadius, RingDistance + Fine * 120.f);
		const float SquareOutside = FMath::Max(
			FMath::Max(GateSquareX.X - static_cast<float>(P.X), static_cast<float>(P.X) - GateSquareX.Y),
			FMath::Max(GateSquareY.X - static_cast<float>(P.Y), static_cast<float>(P.Y) - GateSquareY.Y));
		Cobble = FMath::Max(Cobble, 1.f - Smooth(-150.f, 60.f, SquareOutside + Fine * 90.f));
		Cobble = FMath::Max(Cobble, (1.f - Smooth(150.f, 260.f, Road + Fine * 40.f)) * (1.f - Smooth(TownRadius - 500.f, TownRadius, Radius)));
		MudWeight *= 1.f - Cobble * 0.8f;

		const FVector2D Field = (P - SunkenFieldCenter) / FVector2D(1750.f, 2100.f);
		float Scorched = 1.f - Smooth(0.7f, 1.05f, static_cast<float>(Field.Size()) + Broad * 0.18f);
		if (P.X < BarrowNorthX + 500.f)
		{
			Scorched = FMath::Max(Scorched, 0.65f * Smooth(-0.1f, 0.4f, Broad + Fine * 0.3f));
		}
		// Scorch and cracked stone around the cult's tower.
		const float Tower = static_cast<float>(FVector2D::Distance(P, FVector2D(TowerPlatformCenter.X, TowerPlatformCenter.Y)));
		Scorched = FMath::Max(Scorched, 0.7f * (1.f - Smooth(800.f, 1300.f, Tower + Broad * 200.f)));

		float Forest = Smooth(3400.f, 4100.f, static_cast<float>(P.Y) + Broad * 250.f) * (1.f - Smooth(2700.f, 3200.f, FMath::Abs(static_cast<float>(P.X)) + Fine * 150.f));
		Forest *= 1.f - MudWeight * 0.85f;
		Scorched *= 1.f - MudWeight * 0.6f;
		return FColor(ToByte(MudWeight), ToByte(Cobble), ToByte(Scorched), ToByte(Forest));
	};

	FShadowGodsMeshBuilder Builder(11);
	const float E = GroundHalfExtent + 1500.f;
	Builder.AddGrid(ShadowGodsSliceArtPrivate::Terrain, FVector2D(-E, -E), FVector2D(E, E), 168, 168, [](const FVector2D&) { return 0.f; }, Weights);
	Spawn(Builder, TEXT("Terrain"), false, false);
}

void FShadowGodsSliceArt::BuildBoundary()
{
	// Rock cliffs stand in for the boundary walls: a near row hugging the wall's inner face and a
	// taller row behind it. The walls keep their collision; the rocks only overlap them.
	int32 Seed = 300;
	for (const FShadowGodsSliceArtLayout::FWall& Wall : Layout.Walls)
	{
		if (Wall.Kind != FShadowGodsSliceArtLayout::EWallKind::Boundary)
		{
			continue;
		}
		FShadowGodsMeshBuilder Builder(++Seed);
		FRandomStream& Random = Builder.GetRandom();
		const FVector Along = (Wall.To - Wall.From).GetSafeNormal2D();
		FVector Out(-Along.Y, Along.X, 0.f);
		const FVector Mid = (Wall.From + Wall.To) * 0.5f;
		if (FVector::DotProduct(Out, Mid) < 0.f)
		{
			Out = -Out;
		}
		const float Length = FVector::Dist2D(Wall.From, Wall.To);
		const FVector InnerFace = -Out * (Wall.Thickness * 0.5f);
		for (float Distance = 0.f; Distance < Length + 400.f; Distance += Random.FRandRange(330.f, 480.f))
		{
			const FVector Spot = Wall.From + Along * Distance + InnerFace;
			const FVector Near(Random.FRandRange(320.f, 480.f), Random.FRandRange(320.f, 480.f), Random.FRandRange(300.f, 600.f));
			Builder.AddBlob(Rock, Spot + Out * (Near.X * 0.95f) + FVector(0.f, 0.f, Near.Z * 0.1f), Near, 3, 0.42f, 2.4f, -0.55f, true);
			const FVector Far(Random.FRandRange(650.f, 1050.f), Random.FRandRange(650.f, 1050.f), Random.FRandRange(700.f, 1450.f));
			Builder.AddBlob(TEXT("Stone_Rock:Dark"), Spot + Along * 220.f + Out * (Far.X + 450.f) + FVector(0.f, 0.f, Far.Z * 0.05f), Far, 3, 0.4f, 2.f, -0.6f, true);
			if (Random.FRand() < 0.35f)
			{
				// Fallen boulders at the cliff's foot.
				const FVector Small(Random.FRandRange(60.f, 120.f), Random.FRandRange(60.f, 120.f), Random.FRandRange(50.f, 100.f));
				Builder.AddBlob(Rock, Spot - Out * Random.FRandRange(-20.f, 60.f) + Along * Random.FRandRange(-150.f, 150.f), Small, 1, 0.25f, 2.2f, -0.3f);
			}
		}
		Spawn(Builder, TEXT("Cliffs"));
	}
}

// --- Millhaven ---------------------------------------------------------------------------------

void FShadowGodsSliceArt::AddHouse(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& House, int32 Index)
{
	FRandomStream& Random = Builder.GetRandom();
	const FTransform Frame(House.Rotation, House.Location);
	Builder.SetTransform(Frame);

	const float L = HouseLength * 0.5f;
	const float W = HouseWidth * 0.5f;
	const float H = House.Height > 0.f ? House.Height : HouseWallHeight;
	const bool bUpper = H > HouseWallHeight + 1.f;
	const float Plinth = 70.f;
	// Window rows: the ground floor, and the upper floor's when there is one.
	TArray<float, TInlineAllocator<2>> WindowRows = { 268.f };
	if (bUpper)
	{
		WindowRows.Add(268.f + HouseUpperStory);
	}
	// Limewash in a few shades, so the streets aren't one colour.
	static const FName Washes[] = { Plaster, FName(TEXT("Plaster_Daub:Ash")), FName(TEXT("Plaster_Daub:Umber")) };
	const FName Wash = Washes[Index % UE_ARRAY_COUNT(Washes)];

	Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, Plinth * 0.5f), FVector(L + 12.f, W + 12.f, Plinth * 0.5f), 3.f);
	Builder.AddBox(Wash, FVector(0.f, 0.f, (Plinth + H) * 0.5f), FVector(L, W, (H - Plinth) * 0.5f));

	// Timber frame: corner posts, sill / middle rail / top plate, studs and braces.
	const float Proud = 4.f;
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			Builder.AddBeam(DarkPlanks, FVector(SX * (L + Proud), SY * (W + Proud), Plinth), FVector(SX * (L + Proud), SY * (W + Proud), H + 6.f), 18.f);
		}
	}
	TArray<float, TInlineAllocator<5>> Rails = { Plinth + 6.f, 215.f };
	if (bUpper)
	{
		Rails.Add(HouseWallHeight - 6.f); // the upper floor's sill beam
	}
	Rails.Add(H - 6.f);
	for (float Z : Rails)
	{
		Builder.AddBeam(DarkPlanks, FVector(-L - Proud, W + Proud, Z), FVector(L + Proud, W + Proud, Z), 14.f);
		Builder.AddBeam(DarkPlanks, FVector(-L - Proud, -W - Proud, Z), FVector(L + Proud, -W - Proud, Z), 14.f);
		Builder.AddBeam(DarkPlanks, FVector(L + Proud, -W - Proud, Z), FVector(L + Proud, W + Proud, Z), 14.f);
		Builder.AddBeam(DarkPlanks, FVector(-L - Proud, -W - Proud, Z), FVector(-L - Proud, W + Proud, Z), 14.f);
	}

	// The door faces the street, on the citadel's side.
	const FVector ToSquare = Frame.InverseTransformPosition(FVector::ZeroVector);
	const float DoorSide = ToSquare.Y >= 0.f ? 1.f : -1.f;
	for (int32 SideIndex = 0; SideIndex < 2; ++SideIndex)
	{
		const float SY = SideIndex == 0 ? 1.f : -1.f;
		const float Y = SY * (W + Proud);
		for (float X = -L + 135.f; X < L - 60.f; X += 135.f)
		{
			const bool bDoorBay = SY == DoorSide && FMath::Abs(X) < 70.f;
			if (!bDoorBay)
			{
				Builder.AddBeam(DarkPlanks, FVector(X, Y, Plinth), FVector(X, Y, H), 12.f);
			}
		}
		// Braces in the end bays, one per panel between the rails.
		for (int32 Rail = 0; Rail + 1 < Rails.Num(); ++Rail)
		{
			const float Bottom = Rails[Rail] + 10.f;
			const float Top = Rails[Rail + 1] - 10.f;
			Builder.AddBeam(DarkPlanks, FVector(-L, Y, Bottom), FVector(-L + 125.f, Y, Top), 10.f);
			Builder.AddBeam(DarkPlanks, FVector(L, Y, Bottom), FVector(L - 125.f, Y, Top), 10.f);
		}

		// Windows between the studs; some lit from within.
		for (int32 Window = 0; Window < 2 * WindowRows.Num(); ++Window)
		{
			const float X = (Window % 2 == 0) ? -202.f : 202.f;
			const FVector Center(X, Y + SY * 2.f, WindowRows[Window / 2]);
			const bool bLit = Random.FRand() < 0.55f;
			Builder.AddBox(bLit ? FName(TEXT("Glow_Candle")) : FName(TEXT("Stone_Rock:Void")), Center - FVector(0.f, SY * 4.f, 0.f), FVector(32.f, 3.f, 30.f));
			Builder.AddBeam(DarkPlanks, Center + FVector(-36.f, 0.f, -34.f), Center + FVector(36.f, 0.f, -34.f), 10.f);
			Builder.AddBeam(DarkPlanks, Center + FVector(-36.f, 0.f, 34.f), Center + FVector(36.f, 0.f, 34.f), 10.f);
			Builder.AddBeam(DarkPlanks, Center + FVector(0.f, 0.f, -30.f), Center + FVector(0.f, 0.f, 30.f), 5.f);
			// An open shutter.
			Builder.AddOrientedBox(Planks, Center + FVector(-62.f, SY * 14.f, 0.f), FRotator(0.f, SY * 35.f, 0.f), FVector(22.f, 2.5f, 32.f));
		}
	}

	// Door, frame and step.
	const float DoorY = DoorSide * (W + 6.f);
	Builder.AddBox(DarkPlanks, FVector(0.f, DoorY, Plinth + 100.f), FVector(52.f, 4.f, 100.f));
	Builder.AddBeam(Planks, FVector(-60.f, DoorY, Plinth), FVector(-60.f, DoorY, Plinth + 212.f), 12.f);
	Builder.AddBeam(Planks, FVector(60.f, DoorY, Plinth), FVector(60.f, DoorY, Plinth + 212.f), 12.f);
	Builder.AddBeam(Planks, FVector(-66.f, DoorY, Plinth + 212.f), FVector(66.f, DoorY, Plinth + 212.f), 14.f);
	Builder.AddBox(Rust, FVector(32.f, DoorY + DoorSide * 5.f, Plinth + 95.f), FVector(6.f, 2.f, 6.f));
	Builder.AddRoughBox(Masonry, FVector(0.f, DoorSide * (W + 45.f), 12.f), FVector(70.f, 32.f, 12.f), 2.f);

	// Short-wall windows.
	for (int32 Window = 0; Window < 2 * WindowRows.Num(); ++Window)
	{
		const float SX = (Window % 2 == 0) ? -1.f : 1.f;
		const FVector Center(SX * (L + Proud + 2.f), 0.f, WindowRows[Window / 2]);
		Builder.AddBox(Random.FRand() < 0.5f ? FName(TEXT("Glow_Candle")) : FName(TEXT("Stone_Rock:Void")), Center - FVector(SX * 4.f, 0.f, 0.f), FVector(3.f, 32.f, 30.f));
		Builder.AddBeam(DarkPlanks, Center + FVector(0.f, -36.f, -34.f), Center + FVector(0.f, 36.f, -34.f), 10.f);
		Builder.AddBeam(DarkPlanks, Center + FVector(0.f, -36.f, 34.f), Center + FVector(0.f, 36.f, 34.f), 10.f);
	}

	// Roof, ridge and chimney.
	const bool bThatch = Index % 3 == 1;
	const float RoofHeight = bThatch ? 290.f : 250.f;
	Builder.AddGableRoof(bThatch ? Thatch : Slate, Wash, FVector(0.f, 0.f, H), L * 2.f + 10.f, W * 2.f + 10.f, RoofHeight, bThatch ? 60.f : 45.f, bThatch ? 32.f : 14.f);
	if (!bThatch)
	{
		Builder.AddBeam(DarkPlanks, FVector(-L - 50.f, 0.f, H + RoofHeight + 6.f), FVector(L + 50.f, 0.f, H + RoofHeight + 6.f), 18.f);
	}
	if (Index % 2 == 0)
	{
		const FVector ChimneyBase(L * 0.45f, -W * 0.35f, H);
		Builder.AddRoughBox(Masonry, ChimneyBase + FVector(0.f, 0.f, 170.f), FVector(32.f, 32.f, 170.f), 2.f);
		Builder.AddRoughBox(Masonry, ChimneyBase + FVector(0.f, 0.f, 345.f), FVector(38.f, 38.f, 8.f), 1.f);
	}

	// Clutter by the back wall: a barrel and a woodpile.
	Builder.ResetTransform();
	AddBarrel(Builder, Frame.TransformPosition(FVector(L - 40.f, -DoorSide * (W + 45.f), 0.f)));
	Builder.SetTransform(Frame);
	for (int32 Log = 0; Log < 5; ++Log)
	{
		const float Row = Log < 3 ? 0.f : 1.f;
		const float Column = Log < 3 ? Log : (Log - 3) + 0.5f;
		const FVector Start(-L + 30.f, -DoorSide * (W + 28.f + Column * 25.f), 13.f + Row * 22.f);
		Builder.AddBeam(Bark, Start, Start + FVector(120.f, 0.f, 0.f), 23.f);
	}
	Builder.ResetTransform();
}

void FShadowGodsSliceArt::AddBarrel(FShadowGodsMeshBuilder& Builder, const FVector& Base)
{
	Builder.AddCylinder(Planks, Base, 27.f, 32.f, 42.f, 14, true, false);
	Builder.AddCylinder(Planks, Base + FVector(0.f, 0.f, 42.f), 32.f, 27.f, 42.f, 14, false, true);
	for (float Z : { 10.f, 40.f, 72.f })
	{
		const float Radius = Z < 42.f ? FMath::Lerp(27.f, 32.f, Z / 42.f) : FMath::Lerp(32.f, 27.f, (Z - 42.f) / 42.f);
		Builder.AddCylinder(Rust, Base + FVector(0.f, 0.f, Z - 3.f), Radius + 1.2f, Radius + 1.2f, 6.f, 14, false, false);
	}
}

void FShadowGodsSliceArt::BuildMillhaven()
{
	int32 Index = 0;
	for (const FShadowGodsSliceArtLayout::FPlacement& House : Layout.Houses)
	{
		FShadowGodsMeshBuilder Builder(1000 + Index);
		AddHouse(Builder, House, Index);
		Spawn(Builder, TEXT("House"));
		++Index;
	}

	// The windmill: a stone tower, thatched cap and turning sails facing the village.
	{
		FShadowGodsMeshBuilder Builder(1100);
		Builder.AddCylinder(Masonry, MillCenter, MillRadius + 15.f, MillRadius - 10.f, MillHeight - 20.f, 24, false, false, 4.f, 6);
		for (float Z : { 280.f, 600.f })
		{
			Builder.AddCylinder(Rock, MillCenter + FVector(0.f, 0.f, Z), MillRadius + 14.f - Z * 0.028f, MillRadius + 12.f - Z * 0.028f, 22.f, 24, false, true);
		}
		Builder.AddCylinder(Thatch, MillCenter + FVector(0.f, 0.f, MillHeight - 30.f), MillRadius + 45.f, MillRadius + 40.f, 40.f, 24, true, false);
		Builder.AddCone(Thatch, MillCenter + FVector(0.f, 0.f, MillHeight + 10.f), MillCenter + FVector(0.f, 0.f, MillHeight + 330.f), MillRadius + 40.f, 24);

		const FVector ToVillage = (-MillCenter).GetSafeNormal2D();
		const FVector Right(-ToVillage.Y, ToVillage.X, 0.f);
		const FVector DoorBase = MillCenter + ToVillage * (MillRadius + 8.f);
		Builder.SetTransform(FTransform(ToVillage.Rotation(), DoorBase));
		Builder.AddBox(DarkPlanks, FVector(0.f, 0.f, 110.f), FVector(6.f, 55.f, 110.f));
		Builder.AddBeam(Planks, FVector(4.f, -62.f, 0.f), FVector(4.f, -62.f, 228.f), 14.f);
		Builder.AddBeam(Planks, FVector(4.f, 62.f, 0.f), FVector(4.f, 62.f, 228.f), 14.f);
		Builder.AddBeam(Planks, FVector(4.f, -68.f, 228.f), FVector(4.f, 68.f, 228.f), 16.f);
		Builder.AddBox(TEXT("Glow_Candle"), FVector(-6.f, 0.f, 470.f), FVector(4.f, 22.f, 30.f));
		Builder.ResetTransform();
		AddBarrel(Builder, DoorBase + Right * 110.f + ToVillage * 30.f);
		for (int32 Sack = 0; Sack < 3; ++Sack)
		{
			Builder.AddBlob(Sackcloth, DoorBase - Right * (100.f + Sack * 30.f) + ToVillage * 40.f + FVector(0.f, 0.f, 22.f + (Sack == 2 ? 30.f : 0.f)), FVector(24.f, 20.f, 26.f), 1, 0.15f, 2.f, -0.5f);
		}
		Spawn(Builder, TEXT("Mill"));

		// Sails: their own movable actor, turning slowly.
		FShadowGodsMeshBuilder Sails(1101);
		Sails.AddCylinder(DarkPlanks, FVector(-30.f, 0.f, 0.f), 26.f, 22.f, 1.f, 12, false, false);
		Sails.SetTransform(FTransform(FRotator(90.f, 0.f, 0.f), FVector::ZeroVector));
		Sails.AddCylinder(DarkPlanks, FVector(0.f, 0.f, -40.f), 24.f, 24.f, 80.f, 12, true, true);
		Sails.ResetTransform();
		for (int32 Arm = 0; Arm < 4; ++Arm)
		{
			const float Angle = Arm * 90.f + 15.f;
			const FVector Direction(0.f, FMath::Cos(FMath::DegreesToRadians(Angle)), FMath::Sin(FMath::DegreesToRadians(Angle)));
			const FVector Across(0.f, -Direction.Z, Direction.Y);
			Sails.AddBeam(DarkPlanks, Direction * 20.f, Direction * 480.f, 14.f);
			for (float Distance = 120.f; Distance <= 460.f; Distance += 68.f)
			{
				Sails.AddBeam(Planks, Direction * Distance, Direction * Distance + Across * 95.f, 6.f);
			}
			Sails.AddBeam(Planks, Direction * 110.f + Across * 95.f, Direction * 470.f + Across * 95.f, 6.f);
			Sails.SetTransform(FTransform(FRotationMatrix::MakeFromXZ(FVector::ForwardVector, Direction).Rotator(), Direction * 290.f + Across * 50.f + FVector(4.f, 0.f, 0.f)));
			Sails.AddBox(TEXT("Cloth_Rough:Umber"), FVector::ZeroVector, FVector(1.5f, 44.f, 170.f));
			Sails.ResetTransform();
		}
		if (AActor* SailActor = Spawn(Sails, TEXT("MillSails"), true))
		{
			SailActor->SetActorLocationAndRotation(MillCenter + ToVillage * (MillRadius + 40.f) + FVector(0.f, 0.f, 760.f), ToVillage.Rotation());
			URotatingMovementComponent* Rotation = NewObject<URotatingMovementComponent>(SailActor);
			Rotation->RotationRate = FRotator(0.f, 0.f, 9.f);
			Rotation->RegisterComponent();
		}
	}

	// The trader's stall: counter, posts, a crimson awning, wares.
	{
		FShadowGodsMeshBuilder Builder(1200);
		const FVector C = StallCenter;
		Builder.AddRoughBox(Planks, C + FVector(0.f, 0.f, 48.f), FVector(StallSize.X * 0.5f, StallSize.Y * 0.5f, 48.f), 1.5f);
		Builder.AddBox(DarkPlanks, C + FVector(0.f, 0.f, 99.f), FVector(StallSize.X * 0.5f + 8.f, StallSize.Y * 0.5f + 8.f, 4.f));
		for (int32 SX = -1; SX <= 1; SX += 2)
		{
			for (int32 SY = -1; SY <= 1; SY += 2)
			{
				const float Top = SY > 0 ? 250.f : 205.f;
				Builder.AddBeam(DarkPlanks, C + FVector(SX * 78.f, SY * 128.f, 0.f), C + FVector(SX * 78.f, SY * 128.f, Top), 12.f);
			}
		}
		const FVector Back = C + FVector(0.f, 150.f, 255.f);
		const FVector Front = C + FVector(0.f, -190.f, 196.f);
		Builder.SetTransform(FTransform(FRotationMatrix::MakeFromYZ((Back - Front).GetSafeNormal(), FVector::UpVector).Rotator(), (Back + Front) * 0.5f));
		Builder.AddBox(TEXT("Cloth_Rough:Crimson"), FVector::ZeroVector, FVector(100.f, FVector::Dist(Back, Front) * 0.5f, 1.5f));
		Builder.ResetTransform();
		for (int32 Item = 0; Item < 7; ++Item)
		{
			const FVector Spot = C + FVector(FMath::Lerp(-55.f, 55.f, (Item % 2) * 1.f), FMath::Lerp(-110.f, 110.f, Item / 6.f), 103.f);
			if (Item % 3 == 0)
			{
				Builder.AddCylinder(TEXT("Glow_Ember"), Spot, 6.f, 4.f, 16.f, 8, true, true);
			}
			else
			{
				Builder.AddBlob(Sackcloth, Spot + FVector(0.f, 0.f, 14.f), FVector(18.f, 16.f, 16.f), 1, 0.15f, 2.f, -0.4f);
			}
		}
		AddBarrel(Builder, C + FVector(-60.f, -190.f, 0.f));
		AddBarrel(Builder, C + FVector(40.f, -205.f, 0.f));
		Builder.AddRoughBox(Planks, C + FVector(115.f, 30.f, 30.f), FVector(32.f, 32.f, 30.f), 1.f);
		Builder.AddRoughBox(Planks, C + FVector(112.f, 32.f, 82.f), FVector(26.f, 26.f, 22.f), 1.f);
		Spawn(Builder, TEXT("Stall"));
	}

	// The well: a stone ring, dark water, a little roof and a bucket.
	{
		FShadowGodsMeshBuilder Builder(1300);
		const FVector C = WellCenter;
		Builder.AddCylinder(Masonry, C, WellRadius + 8.f, WellRadius + 4.f, WellHeight - 8.f, 20, false, false, 2.f, 2);
		for (int32 Block = 0; Block < 14; ++Block)
		{
			const float Angle = 2.f * PI * Block / 14;
			const FVector Spot = C + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * (WellRadius - 4.f) + FVector(0.f, 0.f, WellHeight - 4.f);
			Builder.AddOrientedBox(Masonry, Spot, FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FVector(14.f, 19.f, 7.f), 1.5f);
		}
		Builder.AddCylinder(TEXT("Stone_Rock:Water"), C + FVector(0.f, 0.f, 60.f), WellRadius - 12.f, WellRadius - 12.f, 1.f, 20, false, true);
		Builder.AddBeam(DarkPlanks, C + FVector(0.f, -WellRadius - 6.f, 0.f), C + FVector(0.f, -WellRadius - 6.f, 240.f), 14.f);
		Builder.AddBeam(DarkPlanks, C + FVector(0.f, WellRadius + 6.f, 0.f), C + FVector(0.f, WellRadius + 6.f, 240.f), 14.f);
		Builder.AddBeam(Planks, C + FVector(0.f, -WellRadius - 20.f, 205.f), C + FVector(0.f, WellRadius + 20.f, 205.f), 10.f);
		Builder.SetTransform(FTransform(FRotator(0.f, 90.f, 0.f), C + FVector(0.f, 0.f, 236.f)));
		Builder.AddGableRoof(Slate, Planks, FVector::ZeroVector, 230.f, 80.f, 55.f, 25.f, 8.f);
		Builder.ResetTransform();
		Builder.AddBeam(Bark, C + FVector(0.f, 20.f, 205.f), C + FVector(0.f, 20.f, 150.f), 2.f);
		Builder.AddCylinder(Planks, C + FVector(0.f, 20.f, 128.f), 12.f, 14.f, 22.f, 10, true, false);
		Spawn(Builder, TEXT("Well"));
	}

	// The Shrine of the Vale: stepped base, banded pillar, a held light, candles.
	if (const FVector* ShrinePoint = PointsOfInterest.Find(UShadowGodsSliceWorldSubsystem::POI_MillhavenShrine))
	{
		FShadowGodsMeshBuilder Builder(1400);
		const FVector P = *ShrinePoint + ShrinePillarOffset;
		Builder.AddCylinder(Masonry, P, 112.f, 108.f, 18.f, 20, false, true, 1.5f);
		Builder.AddCylinder(Masonry, P + FVector(0.f, 0.f, 18.f), 86.f, 82.f, 18.f, 20, false, true, 1.5f);
		Builder.AddCylinder(Masonry, P + FVector(0.f, 0.f, 36.f), 62.f, 58.f, 16.f, 20, false, true, 1.f);
		Builder.AddCylinder(Masonry, P + FVector(0.f, 0.f, 52.f), 34.f, 30.f, 222.f, 16, false, false, 1.f, 4);
		for (float Z : { 80.f, 160.f, 250.f })
		{
			Builder.AddCylinder(Rock, P + FVector(0.f, 0.f, Z), 37.f - Z * 0.012f, 37.f - Z * 0.012f, 9.f, 16, true, true);
		}
		Builder.AddCylinder(Masonry, P + FVector(0.f, 0.f, 274.f), 30.f, 46.f, 22.f, 16, false, true);
		Builder.AddBlob(TEXT("Glow_Shrine"), P + FVector(0.f, 0.f, 334.f), FVector(28.f), 2, 0.06f, 2.f);
		for (int32 Prong = 0; Prong < 3; ++Prong)
		{
			const float Angle = 2.f * PI * Prong / 3;
			const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			Builder.AddCone(Steel, P + Out * 40.f + FVector(0.f, 0.f, 294.f), P + Out * 18.f + FVector(0.f, 0.f, 370.f), 5.f, 6);
		}
		for (int32 Candle = 0; Candle < 9; ++Candle)
		{
			const float Angle = 2.f * PI * Candle / 9 + 0.3f;
			const float Height = 10.f + (Candle % 3) * 6.f;
			const FVector Spot = P + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * 74.f + FVector(0.f, 0.f, 36.f);
			Builder.AddCylinder(Bone, Spot, 3.5f, 3.2f, Height, 8, false, true);
			Builder.AddBlob(TEXT("Glow_Candle"), Spot + FVector(0.f, 0.f, Height + 3.f), FVector(1.6f, 1.6f, 3.f), 1, 0.f, 1.f);
		}
		Spawn(Builder, TEXT("Shrine"));
		SpawnLight(P + FVector(0.f, 0.f, 60.f), FLinearColor(1.f, 0.7f, 0.35f), 900.f, 350.f, true);
	}

	// Lantern posts: the square, the foot of the citadel's walls, the streets. Each arm leans over
	// the way people walk.
	{
		FShadowGodsMeshBuilder Builder(1500);
		struct FLantern { FVector2D Spot; FVector2D Arm; };
		const float Foot = CastleHalfSize + 150.f;
		const FLantern Lanterns[] = {
			{ FVector2D(900.f, -1380.f), FVector2D(-1.f, 0.f) },
			{ FVector2D(-900.f, -1380.f), FVector2D(1.f, 0.f) },
			{ FVector2D(330.f, -2630.f), FVector2D(-1.f, 0.f) },
			{ FVector2D(-330.f, -2630.f), FVector2D(1.f, 0.f) },
			{ FVector2D(Foot, 500.f), FVector2D(1.f, 0.f) },
			{ FVector2D(Foot, -500.f), FVector2D(1.f, 0.f) },
			{ FVector2D(500.f, Foot), FVector2D(0.f, 1.f) },
			{ FVector2D(-500.f, Foot), FVector2D(0.f, 1.f) },
			{ FVector2D(-Foot, 500.f), FVector2D(-1.f, 0.f) },
			{ FVector2D(-Foot, -500.f), FVector2D(-1.f, 0.f) },
			{ FVector2D(330.f, 2630.f), FVector2D(-1.f, 0.f) },
			{ FVector2D(2630.f, -330.f), FVector2D(0.f, 1.f) },
		};
		for (const FLantern& Post : Lanterns)
		{
			const FVector Base(Post.Spot, 0.f);
			const FVector Arm = FVector(Post.Arm, 0.f) * 45.f;
			Builder.AddRoughBox(Masonry, Base + FVector(0.f, 0.f, 15.f), FVector(22.f, 22.f, 15.f), 1.f);
			Builder.AddBeam(DarkPlanks, Base + FVector(0.f, 0.f, 30.f), Base + FVector(0.f, 0.f, 300.f), 14.f);
			Builder.AddBeam(DarkPlanks, Base + FVector(0.f, 0.f, 290.f), Base + Arm + FVector(0.f, 0.f, 290.f), 9.f);
			const FVector Lantern = Base + Arm + FVector(0.f, 0.f, 255.f);
			Builder.AddBox(TEXT("Glow_Candle"), Lantern, FVector(11.f, 11.f, 15.f));
			Builder.AddCone(Rust, Lantern + FVector(0.f, 0.f, 15.f), Lantern + FVector(0.f, 0.f, 32.f), 17.f, 4);
			for (int32 SX = -1; SX <= 1; SX += 2)
			{
				for (int32 SY = -1; SY <= 1; SY += 2)
				{
					Builder.AddBeam(Rust, Lantern + FVector(SX * 12.f, SY * 12.f, -16.f), Lantern + FVector(SX * 12.f, SY * 12.f, 16.f), 2.5f);
				}
			}
			SpawnLight(Lantern, FLinearColor(1.f, 0.62f, 0.3f), 1500.f, 900.f, true, 0.25f);
		}
		Spawn(Builder, TEXT("Lanterns"));
	}

	// Market clutter round the square and the streets: barrels, crates and sacks by the walls.
	{
		FShadowGodsMeshBuilder Builder(1700);
		FRandomStream& Random = Builder.GetRandom();
		const FVector2D Piles[] = { FVector2D(-1180.f, -1960.f), FVector2D(1180.f, -1980.f), FVector2D(-330.f, -2050.f), FVector2D(1300.f, 1300.f), FVector2D(-1250.f, 1300.f), FVector2D(330.f, 2050.f) };
		for (const FVector2D& Pile : Piles)
		{
			const FVector Base(Pile, 0.f);
			AddBarrel(Builder, Base);
			AddBarrel(Builder, Base + FVector(Random.FRandRange(55.f, 70.f), Random.FRandRange(-20.f, 20.f), 0.f));
			const float Yaw = Random.FRandRange(-20.f, 20.f);
			Builder.AddOrientedBox(Planks, Base + FVector(-30.f, 70.f, 30.f), FRotator(0.f, Yaw, 0.f), FVector(32.f, 32.f, 30.f), 1.f);
			Builder.AddOrientedBox(Planks, Base + FVector(-26.f, 72.f, 82.f), FRotator(0.f, Yaw + 12.f, 0.f), FVector(24.f, 24.f, 22.f), 1.f);
			Builder.AddBlob(Sackcloth, Base + FVector(40.f, 75.f, 22.f), FVector(24.f, 20.f, 26.f), 1, 0.15f, 2.f, -0.5f);
		}
		Spawn(Builder, TEXT("Market"));
	}

	BuildTownArch();
}

void FShadowGodsSliceArt::BuildTownArch()
{
	// Where the western road enters the town: two masonry piers and a pointed arch of voussoirs,
	// coursed stone filling the spandrels, a crenellated top, the king's banners, a hanging lantern.
	FShadowGodsMeshBuilder Builder(1600);
	const float Y = TownArchY;
	const float PierHalf = 55.f;
	const float Inner = TownArchHalfSpan - PierHalf;   // half the opening
	const float Outer = TownArchHalfSpan + PierHalf;
	const float Spring = 420.f;
	const float Radius = Inner + 55.f;                  // a blunt two-centred arch
	const float Ring = 55.f;                            // depth of the voussoirs
	const float Top = 1000.f;
	const FName Arch(TEXT("Stone_Masonry"));

	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		Builder.AddRoughBox(Arch, FVector(Side * TownArchHalfSpan, Y, Spring * 0.5f), FVector(PierHalf + 4.f, PierHalf + 4.f, Spring * 0.5f), 2.f);
		Builder.AddRoughBox(Masonry, FVector(Side * TownArchHalfSpan, Y, 20.f), FVector(PierHalf + 12.f, PierHalf + 12.f, 20.f), 2.f);
		Builder.AddRoughBox(Arch, FVector(Side * TownArchHalfSpan, Y, Spring + 8.f), FVector(PierHalf + 10.f, PierHalf + 10.f, 8.f), 1.f);
	}
	// Voussoirs on the two arcs (centres either side of the middle), and the keystone.
	const float CentreX = Inner - Radius;
	const float Sweep = FMath::Acos(-CentreX / Radius);
	constexpr int32 Stones = 7;
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		for (int32 Stone = 0; Stone < Stones; ++Stone)
		{
			const float Angle = Sweep * (Stone + 0.5f) / Stones;
			const FVector Radial(Side * FMath::Cos(Angle), 0.f, FMath::Sin(Angle));
			const FVector Tangent(-Side * FMath::Sin(Angle), 0.f, FMath::Cos(Angle));
			const FVector Center = FVector(Side * CentreX, Y, Spring) + Radial * (Radius + Ring * 0.5f);
			Builder.AddOrientedBox(Arch, Center, FRotationMatrix::MakeFromYZ(Tangent, Radial).Rotator(), FVector(PierHalf, Radius * Sweep / Stones * 0.5f - 1.5f, Ring * 0.5f), 1.5f);
		}
	}
	const float Apex = Spring + FMath::Sqrt(Radius * Radius - CentreX * CentreX);
	Builder.AddRoughBox(Arch, FVector(0.f, Y, Apex + Ring * 0.5f), FVector(22.f, PierHalf + 6.f, Ring * 0.6f), 1.f);
	// Coursed spandrels up to the top, each course stopping at the arch's back.
	for (float Z = Spring + 20.f; Z < Top; Z += 40.f)
	{
		const float Above = Z - Spring;
		const float Extrados = Radius + Ring;
		const float Opening = Above < Extrados ? FMath::Max(0.f, FMath::Sqrt(Extrados * Extrados - Above * Above) + CentreX) : 0.f;
		const float Fill = Outer - Opening;
		if (Fill > 8.f)
		{
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Builder.AddRoughBox(Masonry, FVector(Side * (Opening + Fill * 0.5f), Y, Z), FVector(Fill * 0.5f, PierHalf - 4.f, 19.f), 1.5f);
			}
		}
	}
	Builder.AddRoughBox(Arch, FVector(0.f, Y, Top + 10.f), FVector(Outer + 12.f, PierHalf + 10.f, 12.f), 1.f);
	for (float X = -Outer + 30.f; X < Outer; X += 95.f)
	{
		Builder.AddRoughBox(Masonry, FVector(X, Y, Top + 55.f), FVector(26.f, PierHalf - 4.f, 34.f), 1.5f);
	}
	// Banners on the side the road comes from, a lantern on a chain under the arch.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		AddBanner(Builder, FVector(Side * TownArchHalfSpan, Y - PierHalf - 8.f, Top - 30.f), -90.f, 360.f, TEXT("Cloth_Rough:Crimson"), true);
	}
	const FVector Lantern(0.f, Y, Apex - 150.f);
	Builder.AddBeam(Rust, Lantern + FVector(0.f, 0.f, 16.f), FVector(0.f, Y, Apex - 4.f), 2.5f);
	Builder.AddBox(TEXT("Glow_Candle"), Lantern, FVector(11.f, 11.f, 15.f));
	Builder.AddCone(Rust, Lantern + FVector(0.f, 0.f, 15.f), Lantern + FVector(0.f, 0.f, 32.f), 17.f, 4);
	Spawn(Builder, TEXT("TownArch"));
	SpawnLight(Lantern, FLinearColor(1.f, 0.62f, 0.3f), 1500.f, 900.f, true, 0.25f);
}

// --- the citadel -------------------------------------------------------------------------------

namespace ShadowGodsCastleArt
{
	const FName Stone(TEXT("Stone_Masonry:Dark"));
	const FName Trim(TEXT("Stone_Masonry:Ash"));
	const FName Gold(TEXT("Metal_DarkSteel:Gold"));
	const FName Void(TEXT("Stone_Rock:Void"));
	const FName ColdGlow(TEXT("Glow_Rune"));
	const FName WarmGlow(TEXT("Glow_Candle"));

	/**
	 * A pointed arch's outline (X across, Y up, base on Y = 0): straight jambs, then two arcs of
	 * radius Width * RadiusScale meeting at the apex (1 = equilateral; lower is blunter).
	 */
	TArray<FVector2D> PointedArch(float Width, float Height, float RadiusScale = 1.f)
	{
		const float A = Width * 0.5f;
		const float R = FMath::Max(A + 1.f, Width * RadiusScale);
		const float Rise = FMath::Sqrt(R * R - (R - A) * (R - A));
		const float Spring = FMath::Max(0.f, Height - Rise);
		const float Sweep = FMath::Acos((R - A) / R);
		constexpr int32 Steps = 6;
		TArray<FVector2D> Outline = { FVector2D(-A, 0.f), FVector2D(A, 0.f) };
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const float Angle = Sweep * Step / Steps;
			Outline.Add(FVector2D(A - R + R * FMath::Cos(Angle), Spring + R * FMath::Sin(Angle)));
		}
		for (int32 Step = Steps - 1; Step >= 0; --Step)
		{
			const float Angle = Sweep * Step / Steps;
			Outline.Add(FVector2D(-(A - R + R * FMath::Cos(Angle)), Spring + R * FMath::Sin(Angle)));
		}
		return Outline;
	}

	/** Half the opening's width at height Z inside the arch above (same parameters as PointedArch). */
	float ArchHalfWidthAt(float Width, float Height, float Z, float RadiusScale = 1.f)
	{
		const float A = Width * 0.5f;
		const float R = FMath::Max(A + 1.f, Width * RadiusScale);
		const float Spring = FMath::Max(0.f, Height - FMath::Sqrt(R * R - (R - A) * (R - A)));
		if (Z <= Spring)
		{
			return A;
		}
		const float Above = Z - Spring;
		return Above >= R ? 0.f : FMath::Max(0.f, FMath::Sqrt(R * R - Above * Above) - (R - A));
	}

	/** An arched slab standing on Base, its face across Along (the current space's up stays up). */
	void AddArchedPanel(FShadowGodsMeshBuilder& Builder, FName Surface, const FVector& Base, const FVector& Along, float Width, float Height, float Depth, float RadiusScale = 1.f)
	{
		const FTransform Parent = Builder.GetTransform();
		Builder.SetTransform(FTransform(FRotationMatrix::MakeFromXY(Along, FVector::UpVector).ToQuat(), Base) * Parent);
		Builder.AddExtrudedPolygon(Surface, PointedArch(Width, Height, RadiusScale), Depth);
		Builder.SetTransform(Parent);
	}

	/** A lancet window on a wall face: a pale surround, the glass (or darkness) proud of it, a mullion and a sill. */
	void AddLancet(FShadowGodsMeshBuilder& Builder, FName Glass, const FVector& Base, const FVector& Along, const FVector& Out, float Width, float Height)
	{
		AddArchedPanel(Builder, Trim, Base + Out * 4.f, Along, Width + 26.f, Height + 18.f, 8.f);
		AddArchedPanel(Builder, Glass, Base + Out * 8.f + FVector(0.f, 0.f, 9.f), Along, Width, Height - 4.f, 4.f);
		if (Width > 70.f)
		{
			Builder.AddBeam(Trim, Base + Out * 11.f + FVector(0.f, 0.f, 9.f), Base + Out * 11.f + FVector(0.f, 0.f, Height - Width * 0.75f), 7.f);
		}
		Builder.AddOrientedBox(Trim, Base + Out * 9.f, FRotationMatrix::MakeFromXY(Along, FVector::UpVector).Rotator(), FVector(Width * 0.5f + 18.f, 6.f, 9.f));
	}

	/** A round window with spokes of tracery, facing Out. */
	void AddRoseWindow(FShadowGodsMeshBuilder& Builder, FName Glass, const FVector& Center, const FVector& Out, float Radius)
	{
		const FTransform Parent = Builder.GetTransform();
		Builder.SetTransform(FTransform(FRotationMatrix::MakeFromZ(Out).ToQuat(), Center) * Parent);
		Builder.AddCylinder(Trim, FVector(0.f, 0.f, -6.f), Radius + 28.f, Radius + 28.f, 14.f, 28, true, true);
		Builder.AddCylinder(Glass, FVector(0.f, 0.f, 6.f), Radius, Radius, 5.f, 28, false, true);
		Builder.AddCylinder(Trim, FVector(0.f, 0.f, 6.f), Radius * 0.26f, Radius * 0.26f, 9.f, 14, false, true);
		for (int32 Spoke = 0; Spoke < 12; ++Spoke)
		{
			const float Angle = 2.f * PI * Spoke / 12;
			const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			Builder.AddBeam(Trim, Direction * Radius * 0.26f + FVector(0.f, 0.f, 13.f), Direction * Radius + FVector(0.f, 0.f, 13.f), 6.f);
		}
		TArray<FVector> Ring;
		TArray<float> Radii;
		for (int32 Step = 0; Step <= 36; ++Step)
		{
			const float Angle = 2.f * PI * Step / 36;
			Ring.Add(FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Radius * 0.64f + FVector(0.f, 0.f, 13.f));
			Radii.Add(3.5f);
		}
		Builder.AddTube(Trim, Ring, Radii, 5, false);
		Builder.SetTransform(Parent);
	}

	/** A needle spire of slate with banding and a gilded finial. */
	void AddSpire(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Radius, float Height, int32 Sides)
	{
		Builder.AddCone(Slate, Base, Base + FVector(0.f, 0.f, Height), Radius, Sides);
		for (float Fraction : { 0.28f, 0.56f })
		{
			const float Band = Height * 0.015f;
			Builder.AddCylinder(Steel, Base + FVector(0.f, 0.f, Height * Fraction), Radius * (1.f - Fraction) + 3.f, Radius * (1.f - Fraction - 0.015f) + 3.f, Band, Sides, false, false);
		}
		const FVector Tip = Base + FVector(0.f, 0.f, Height);
		const float Rod = FMath::Max(3.f, Radius * 0.025f);
		Builder.AddBeam(Gold, Tip - FVector(0.f, 0.f, Height * 0.04f), Tip + FVector(0.f, 0.f, Height * 0.07f), Rod);
		Builder.AddBlob(Gold, Tip + FVector(0.f, 0.f, Height * 0.015f), FVector(Rod * 2.4f), 1, 0.f, 1.f);
		Builder.AddBeam(Gold, Tip + FVector(-Rod * 5.f, 0.f, Height * 0.05f), Tip + FVector(Rod * 5.f, 0.f, Height * 0.05f), Rod * 0.8f);
	}

	/** A slender pinnacle: a shaft, a pale collar, a pointed cap and a knob. */
	void AddPinnacle(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Size, float Height)
	{
		Builder.AddBox(Stone, Base + FVector(0.f, 0.f, Height * 0.2f), FVector(Size, Size, Height * 0.2f));
		Builder.AddBox(Trim, Base + FVector(0.f, 0.f, Height * 0.4f + 3.f), FVector(Size + 4.f, Size + 4.f, 4.f));
		Builder.AddCone(Stone, Base + FVector(0.f, 0.f, Height * 0.4f + 7.f), Base + FVector(0.f, 0.f, Height), Size * 1.2f, 8);
		Builder.AddBlob(Trim, Base + FVector(0.f, 0.f, Height + 4.f), FVector(Size * 0.32f), 1, 0.f, 1.f);
	}

	/**
	 * A round tower standing on Base: battered foot, string courses, corbelled crenellated crown,
	 * a slate needle spire; arrow slits and one lit window face Outward.
	 */
	void AddRoundTower(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Radius, float Height, float SpireHeight, const FVector& Outward, FName WindowGlow)
	{
		constexpr int32 Sides = 28;
		const float Crown = Height - 90.f;
		Builder.AddCylinder(Stone, Base, Radius + ShadowGodsSliceLayout::CastleBatter, Radius, 200.f, Sides, false, false, 2.f, 2);
		Builder.AddCylinder(Stone, Base + FVector(0.f, 0.f, 200.f), Radius, Radius - 8.f, Crown - 200.f, Sides, false, false, 2.5f, 6);
		for (float Z : { 200.f, Height * 0.46f })
		{
			Builder.AddCylinder(Trim, Base + FVector(0.f, 0.f, Z), Radius + 7.f, Radius + 6.f, 14.f, Sides, false, true);
		}
		// The crown flares out on a ring of corbels.
		Builder.AddCylinder(Stone, Base + FVector(0.f, 0.f, Crown), Radius - 8.f, Radius + 26.f, 90.f, Sides, false, false);
		for (int32 Corbel = 0; Corbel < 22; ++Corbel)
		{
			const float Angle = 2.f * PI * Corbel / 22;
			const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			Builder.AddOrientedBox(Trim, Base + Direction * (Radius + 4.f) + FVector(0.f, 0.f, Crown + 26.f), FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FVector(14.f, 8.f, 26.f));
		}
		Builder.AddCylinder(Stone, Base + FVector(0.f, 0.f, Height), Radius + 26.f, Radius + 26.f, 50.f, Sides, false, true);
		for (int32 Merlon = 0; Merlon < 12; ++Merlon)
		{
			const float Angle = 2.f * PI * (Merlon + 0.5f) / 12;
			const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			Builder.AddOrientedBox(Stone, Base + Direction * (Radius + 18.f) + FVector(0.f, 0.f, Height + 82.f), FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FVector(10.f, 24.f, 32.f), 1.5f);
		}
		AddSpire(Builder, Base + FVector(0.f, 0.f, Height + 30.f), Radius + 4.f, SpireHeight, 16);

		// Arrow slits on three sides of the outward face, at two levels; a lit window near the top.
		const float OutYaw = FMath::RadiansToDegrees(FMath::Atan2(Outward.Y, Outward.X));
		for (float Offset : { -55.f, 0.f, 55.f })
		{
			const float Angle = FMath::DegreesToRadians(OutYaw + Offset);
			const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			for (float Fraction : { 0.3f, 0.62f })
			{
				Builder.AddOrientedBox(Void, Base + Direction * (Radius - 3.f) + FVector(0.f, 0.f, Height * Fraction), FRotator(0.f, OutYaw + Offset, 0.f), FVector(5.f, 7.f, 42.f));
			}
		}
		const FVector Along(-Outward.Y, Outward.X, 0.f);
		AddLancet(Builder, WindowGlow, Base + Outward * (Radius - 12.f) + FVector(0.f, 0.f, Height * 0.72f), Along, Outward, 48.f, 130.f);
	}

	/** A square belfry tower: clasping buttresses, paired belfry lancets, corner pinnacles, an octagonal spire. */
	void AddBelfryTower(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Half, float Height, float SpireHeight, FName Glow)
	{
		Builder.AddBox(Stone, Base + FVector(0.f, 0.f, Height * 0.5f), FVector(Half, Half, Height * 0.5f));
		for (int32 SX = -1; SX <= 1; SX += 2)
		{
			for (int32 SY = -1; SY <= 1; SY += 2)
			{
				for (int32 Stage = 0; Stage < 3; ++Stage)
				{
					const float Z0 = Height * 0.3f * Stage;
					const float Z1 = Stage == 2 ? Height : Height * 0.3f * (Stage + 1);
					const float Size = 30.f - Stage * 6.f;
					const float Inset = Stage * 7.f;
					Builder.AddRoughBox(Stone, Base + FVector(SX * (Half + 12.f - Inset), SY * (Half + 12.f - Inset), (Z0 + Z1) * 0.5f), FVector(Size, Size, (Z1 - Z0) * 0.5f), 1.5f);
				}
			}
		}
		for (float Fraction : { 0.3f, 0.6f })
		{
			Builder.AddBox(Trim, Base + FVector(0.f, 0.f, Height * Fraction), FVector(Half + 7.f, Half + 7.f, 7.f));
		}
		const FVector Faces[] = { FVector(1.f, 0.f, 0.f), FVector(-1.f, 0.f, 0.f), FVector(0.f, 1.f, 0.f), FVector(0.f, -1.f, 0.f) };
		for (const FVector& Out : Faces)
		{
			const FVector Along(-Out.Y, Out.X, 0.f);
			for (int32 Pair = -1; Pair <= 1; Pair += 2)
			{
				AddLancet(Builder, Glow, Base + Out * Half + Along * (Pair * Half * 0.38f) + FVector(0.f, 0.f, Height * 0.64f), Along, Out, Half * 0.42f, Height * 0.27f);
			}
			AddLancet(Builder, Void, Base + Out * Half + FVector(0.f, 0.f, Height * 0.36f), Along, Out, Half * 0.3f, Height * 0.15f);
		}
		Builder.AddBox(Trim, Base + FVector(0.f, 0.f, Height + 10.f), FVector(Half + 16.f, Half + 16.f, 10.f));
		for (int32 SX = -1; SX <= 1; SX += 2)
		{
			for (int32 SY = -1; SY <= 1; SY += 2)
			{
				AddPinnacle(Builder, Base + FVector(SX * (Half + 2.f), SY * (Half + 2.f), Height + 20.f), 20.f, 420.f);
			}
		}
		AddSpire(Builder, Base + FVector(0.f, 0.f, Height + 20.f), Half * 0.92f, SpireHeight, 8);
	}
}

void FShadowGodsSliceArt::BuildCastle()
{
	using namespace ShadowGodsCastleArt;
	const float S = CastleHalfSize;
	const float T = CastleWallThickness;
	const float H = CastleWallHeight;

	// --- The curtain wall, its towers and the gatehouse -----------------------------------------
	FShadowGodsMeshBuilder Walls(7000);
	// Each side in its own frame: +X out of the castle, +Y along the wall. The gate is in the west side.
	const float SideYaws[] = { -90.f, 0.f, 90.f, 180.f };
	for (float Yaw : SideYaws)
	{
		const bool bGateSide = Yaw == -90.f;
		Walls.SetTransform(FTransform(FRotator(0.f, Yaw, 0.f)));
		auto Clear = [bGateSide](float Y, float Margin) { return !bGateSide || FMath::Abs(Y) > GateTowerOffset + GateTowerRadius + Margin; };

		Walls.AddBox(Stone, FVector(S - T * 0.5f, 0.f, H * 0.5f), FVector(T * 0.5f, S, H * 0.5f));
		// A battered skirt, then a plinth course.
		Walls.AddQuad(Stone, FVector(S + CastleBatter, -S, 0.f), FVector(S + CastleBatter, S, 0.f), FVector(S, S, 200.f), FVector(S, -S, 200.f), FVector(1.f, 0.f, 0.25f));
		Walls.AddRoughBox(Trim, FVector(S + 5.f, 0.f, 206.f), FVector(8.f, S, 7.f), 1.f);
		// Pilaster buttresses.
		for (float Y = -S + 250.f; Y < S - 200.f; Y += 500.f)
		{
			if (Clear(Y, 60.f))
			{
				Walls.AddRoughBox(Stone, FVector(S + 18.f, Y, 430.f), FVector(20.f, 38.f, 430.f), 2.f);
			}
		}
		// Arrow slits between the buttresses (the gate side has the banners there instead).
		for (float Y : { -500.f, 500.f })
		{
			if (!bGateSide)
			{
				for (float Z : { 420.f, 640.f })
				{
					Walls.AddBox(Void, FVector(S + 1.f, Y, Z), FVector(4.f, 7.f, 42.f));
				}
			}
		}
		// Machicolations: a projecting parapet on corbels, crenellated.
		Walls.AddBox(Stone, FVector(S - T * 0.5f + 20.f, 0.f, H - 10.f), FVector(T * 0.5f + 20.f, S, 30.f));
		for (float Y = -S + 60.f; Y < S - 40.f; Y += 62.f)
		{
			Walls.AddBox(Trim, FVector(S + 18.f, Y, H - 70.f), FVector(16.f, 10.f, 28.f));
		}
		for (float Y = -S + 70.f; Y < S - 50.f; Y += 112.f)
		{
			if (Clear(Y, 10.f))
			{
				Walls.AddRoughBox(Stone, FVector(S + 24.f, Y, H + 60.f), FVector(15.f, 32.f, 40.f), 1.5f);
			}
		}
		// The king's banners hang from the parapet: two on the gate side, one on each other side.
		for (float Y : bGateSide ? TArray<float>{ -650.f, 650.f } : TArray<float>{ 0.f })
		{
			AddBanner(Walls, FVector(S + 46.f, Y, H - 60.f), 0.f, 430.f, TEXT("Cloth_Rough:Crimson"), true);
		}
	}
	Walls.ResetTransform();

	// Corner towers: lit windows on the two facing the town's approach, dark on the far side.
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			const FVector Outward = FVector(SX, SY, 0.f).GetSafeNormal();
			AddRoundTower(Walls, FVector(SX * S, SY * S, 0.f), CastleTowerRadius, CastleTowerHeight, 950.f, Outward, SY < 0 ? WarmGlow : Void);
		}
	}

	// The gatehouse: two towers, a crenellated block between them, a bretèche over the gate, the
	// portcullis down.
	const float GateFront = -S - 40.f;
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		AddRoundTower(Walls, FVector(Side * GateTowerOffset, -S, 0.f), GateTowerRadius, GateTowerHeight, 680.f, FVector(Side * 0.35f, -1.f, 0.f).GetSafeNormal(), WarmGlow);
	}
	Walls.AddBox(Stone, FVector(0.f, -S + 50.f, 575.f), FVector(GateTowerOffset, 90.f, 575.f));
	Walls.AddBox(Trim, FVector(0.f, GateFront, 1150.f), FVector(GateTowerOffset + 10.f, 12.f, 10.f));
	for (float X = -GateTowerOffset + 40.f; X < GateTowerOffset - 20.f; X += 100.f)
	{
		Walls.AddRoughBox(Stone, FVector(X, GateFront + 14.f, 1200.f), FVector(30.f, 14.f, 40.f), 1.5f);
	}
	Walls.AddBox(Stone, FVector(0.f, GateFront - 38.f, 740.f), FVector(170.f, 36.f, 60.f));
	for (float X = -150.f; X <= 150.f; X += 50.f)
	{
		Walls.AddBox(Trim, FVector(X, GateFront - 30.f, 662.f), FVector(10.f, 26.f, 22.f));
	}
	for (float X : { -120.f, 0.f, 120.f })
	{
		Walls.AddRoughBox(Stone, FVector(X, GateFront - 60.f, 830.f), FVector(26.f, 12.f, 30.f), 1.f);
	}
	// The gate: a deep pointed arch, darkness behind an iron portcullis.
	{
		const float Width = GateHalfWidth * 2.f;
		const float Height = 580.f;
		AddArchedPanel(Walls, Trim, FVector(0.f, GateFront - 6.f, 0.f), FVector(1.f, 0.f, 0.f), Width + 80.f, Height + 60.f, 12.f);
		AddArchedPanel(Walls, Void, FVector(0.f, GateFront - 12.f, 0.f), FVector(1.f, 0.f, 0.f), Width, Height, 8.f);
		const float BarsY = GateFront - 20.f;
		for (float X = -GateHalfWidth + 15.f; X < GateHalfWidth - 5.f; X += 30.f)
		{
			// Each bar rises until it meets the arch.
			float Top = 0.f;
			while (Top < Height && ArchHalfWidthAt(Width, Height, Top) >= FMath::Abs(X) + 4.f)
			{
				Top += 5.f;
			}
			Walls.AddBeam(Rust, FVector(X, BarsY, 0.f), FVector(X, BarsY, Top), 6.f);
		}
		for (float Z = 70.f; Z < Height - 40.f; Z += 80.f)
		{
			const float HalfWidth = ArchHalfWidthAt(Width, Height, Z) - 6.f;
			if (HalfWidth > 10.f)
			{
				Walls.AddBeam(Rust, FVector(-HalfWidth, BarsY - 3.f, Z), FVector(HalfWidth, BarsY - 3.f, Z), 7.f);
			}
		}
	}
	Spawn(Walls, TEXT("CastleWalls"));

	// Braziers either side of the gate.
	{
		FShadowGodsMeshBuilder Fires(7050);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			AddBrazier(Fires, FVector(Side * 560.f, -S - 260.f, 0.f));
		}
		Spawn(Fires, TEXT("CastleFires"));
	}

	// --- The keep: a gothic cathedral-fortress -----------------------------------------------------
	// Nave along Y with its west front towards the gate, aisles and flying buttresses on both sides,
	// a polygonal apse to the east, twin belfry towers on the front and a lantern tower with the
	// tallest spire over the middle.
	FShadowGodsMeshBuilder Keep(7100);
	const float NaveHalf = 380.f;
	const float NaveFront = -560.f;
	const float NaveBack = 380.f;
	const float NaveHeight = 2000.f;
	const float NaveMid = (NaveFront + NaveBack) * 0.5f;
	const float NaveHalfLength = (NaveBack - NaveFront) * 0.5f;
	const float RoofRise = 760.f;

	Keep.AddBox(Stone, FVector(0.f, NaveMid, NaveHeight * 0.5f), FVector(NaveHalf, NaveHalfLength, NaveHeight * 0.5f));
	Keep.AddBox(Trim, FVector(0.f, NaveMid, NaveHeight + 8.f), FVector(NaveHalf + 14.f, NaveHalfLength + 4.f, 10.f));
	Keep.SetTransform(FTransform(FRotator(0.f, 90.f, 0.f), FVector(0.f, NaveMid, NaveHeight + 16.f)));
	Keep.AddGableRoof(Slate, Stone, FVector::ZeroVector, NaveBack - NaveFront, NaveHalf * 2.f, RoofRise, 26.f, 18.f);
	Keep.ResetTransform();
	// Iron cresting along the ridge.
	for (float Y = NaveFront + 40.f; Y < NaveBack - 20.f; Y += 70.f)
	{
		Keep.AddCone(Steel, FVector(0.f, Y, NaveHeight + 16.f + RoofRise - 4.f), FVector(0.f, Y, NaveHeight + 16.f + RoofRise + 70.f), 7.f, 4);
	}

	// Aisles with lean-to roofs.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		Keep.AddBox(Stone, FVector(Side * 490.f, NaveMid, 425.f), FVector(110.f, NaveHalfLength, 425.f));
		Keep.AddQuad(Slate, FVector(Side * NaveHalf, NaveFront, 1100.f), FVector(Side * NaveHalf, NaveBack, 1100.f), FVector(Side * 625.f, NaveBack, 860.f), FVector(Side * 625.f, NaveFront, 860.f), FVector(Side * 0.7f, 0.f, 1.f));
	}

	// Bays: wall buttresses, flying buttresses over the aisles to outer piers, clerestory lancets between.
	const float Bays[] = { -400.f, -160.f, 80.f, 320.f };
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const FVector Out(Side, 0.f, 0.f);
		for (float Y : Bays)
		{
			Keep.AddBox(Stone, FVector(Side * (NaveHalf + 20.f), Y, NaveHeight * 0.5f), FVector(20.f, 32.f, NaveHeight * 0.5f));
			AddPinnacle(Keep, FVector(Side * (NaveHalf + 20.f), Y, NaveHeight + 16.f), 16.f, 320.f);

			Keep.AddRoughBox(Stone, FVector(Side * 730.f, Y, 700.f), FVector(42.f, 46.f, 700.f), 2.f);
			Keep.AddBox(Trim, FVector(Side * 730.f, Y, 1404.f), FVector(48.f, 52.f, 6.f));
			AddPinnacle(Keep, FVector(Side * 730.f, Y, 1410.f), 28.f, 440.f);

			// The flyer: a straight strut on top, an arch beneath, two struts between.
			const FVector StrutFrom(Side * 700.f, Y, 1380.f);
			const FVector StrutTo(Side * (NaveHalf + 40.f), Y, 1840.f);
			Keep.AddBeam(Stone, StrutFrom, StrutTo, 30.f);
			TArray<FVector> Arch;
			TArray<float> Radii;
			for (int32 Step = 0; Step <= 8; ++Step)
			{
				const float Fraction = Step / 8.f;
				Arch.Add(FVector(Side * FMath::Lerp(700.f, NaveHalf + 40.f, Fraction), Y, 1160.f + 500.f * FMath::Sin(Fraction * HALF_PI)));
				Radii.Add(14.f);
			}
			Keep.AddTube(Trim, Arch, Radii, 6, false);
			for (float Fraction : { 0.35f, 0.68f })
			{
				const FVector Top = FMath::Lerp(StrutFrom, StrutTo, Fraction);
				Keep.AddBeam(Trim, FVector(Top.X, Y, 1160.f + 500.f * FMath::Sin(Fraction * HALF_PI)), Top, 8.f);
			}
		}
		for (float Y : { -280.f, -40.f, 200.f })
		{
			AddLancet(Keep, ColdGlow, FVector(Side * (NaveHalf - 2.f), Y, 1260.f), FVector(0.f, 1.f, 0.f), Out, 120.f, 560.f);
		}
	}

	// The apse: a ten-sided chevet with tall lancets and its own conical roof.
	{
		const FVector Apse(0.f, NaveBack, 0.f);
		Keep.AddCylinder(Stone, Apse, NaveHalf, NaveHalf, NaveHeight, 10, false, false, 1.5f, 4);
		Keep.AddCylinder(Trim, Apse + FVector(0.f, 0.f, NaveHeight), NaveHalf + 14.f, NaveHalf + 14.f, 16.f, 10, false, true);
		Keep.AddCone(Slate, Apse + FVector(0.f, 0.f, NaveHeight + 16.f), Apse + FVector(0.f, 0.f, NaveHeight + 640.f), NaveHalf + 30.f, 10);
		const float FaceRadius = NaveHalf * FMath::Cos(PI / 10.f);
		for (int32 Face = 0; Face < 10; ++Face)
		{
			const float Angle = PI / 10.f + 2.f * PI * Face / 10;
			const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			if (Out.Y < 0.2f)
			{
				continue; // inside the nave
			}
			AddLancet(Keep, ColdGlow, Apse + Out * (FaceRadius - 2.f) + FVector(0.f, 0.f, 1000.f), FVector(-Out.Y, Out.X, 0.f), Out, 100.f, 720.f);
			const FVector Corner(FMath::Cos(Angle + PI / 10.f), FMath::Sin(Angle + PI / 10.f), 0.f);
			Keep.AddRoughBox(Stone, Apse + Corner * (NaveHalf + 18.f) + FVector(0.f, 0.f, NaveHeight * 0.5f), FVector(22.f, 22.f, NaveHeight * 0.5f), 1.5f);
			AddPinnacle(Keep, Apse + Corner * (NaveHalf + 18.f) + FVector(0.f, 0.f, NaveHeight + 16.f), 16.f, 300.f);
		}
	}

	// The west front: twin belfry towers, a portal under a gable, a gallery of niches, the rose window.
	const float TowerHalf = 150.f;
	const float FrontY = -800.f;
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		AddBelfryTower(Keep, FVector(Side * 330.f, FrontY + TowerHalf, 0.f), TowerHalf, 3200.f, 1850.f, Side < 0 ? ColdGlow : Void);
	}
	Keep.AddBox(Stone, FVector(0.f, (FrontY + NaveFront) * 0.5f, 1075.f), FVector(180.f, (NaveFront - FrontY) * 0.5f, 1075.f));
	{
		// The front's gable, then the portal: stepped orders, dark doors, a crocketed gable above.
		const FVector Out(0.f, -1.f, 0.f);
		const FVector Across(1.f, 0.f, 0.f);
		Keep.SetTransform(FTransform(FRotationMatrix::MakeFromXY(Across, FVector::UpVector).ToQuat(), FVector(0.f, FrontY + 20.f, 2150.f)));
		Keep.AddExtrudedPolygon(Stone, { FVector2D(-180.f, 0.f), FVector2D(180.f, 0.f), FVector2D(0.f, 520.f) }, 40.f);
		Keep.ResetTransform();
		AddPinnacle(Keep, FVector(0.f, FrontY + 20.f, 2650.f), 18.f, 360.f);

		AddArchedPanel(Keep, Trim, FVector(0.f, FrontY - 6.f, 0.f), Across, 340.f, 640.f, 12.f);
		AddArchedPanel(Keep, Stone, FVector(0.f, FrontY - 12.f, 0.f), Across, 290.f, 590.f, 8.f);
		AddArchedPanel(Keep, DarkPlanks, FVector(0.f, FrontY - 17.f, 0.f), Across, 230.f, 530.f, 6.f);
		for (float Z : { 120.f, 300.f })
		{
			Keep.AddBeam(Rust, FVector(-110.f, FrontY - 21.f, Z), FVector(110.f, FrontY - 21.f, Z), 6.f);
		}
		Keep.SetTransform(FTransform(FRotationMatrix::MakeFromXY(Across, FVector::UpVector).ToQuat(), FVector(0.f, FrontY - 14.f, 640.f)));
		Keep.AddExtrudedPolygon(Trim, { FVector2D(-200.f, 0.f), FVector2D(200.f, 0.f), FVector2D(0.f, 330.f) }, 14.f);
		Keep.ResetTransform();
		AddPinnacle(Keep, FVector(0.f, FrontY - 14.f, 965.f), 10.f, 160.f);

		Keep.AddBox(Trim, FVector(0.f, FrontY - 6.f, 1080.f), FVector(185.f, 8.f, 8.f));
		for (float X = -125.f; X <= 126.f; X += 62.5f)
		{
			AddArchedPanel(Keep, Void, FVector(X, FrontY - 4.f, 1090.f), Across, 38.f, 150.f, 6.f);
		}
		AddRoseWindow(Keep, ColdGlow, FVector(0.f, FrontY - 4.f, 1560.f), Out, 165.f);
	}

	// The lantern tower over the nave: eight tall lancets, pinnacles at its corners, the great spire.
	{
		const FVector Lantern(0.f, -40.f, 0.f);
		const float Radius = 270.f;
		const float Bottom = NaveHeight - 60.f;
		const float Top = 3900.f;
		Keep.AddCylinder(Stone, Lantern + FVector(0.f, 0.f, Bottom), Radius, Radius - 10.f, Top - Bottom, 8, false, false, 1.5f, 4);
		Keep.AddCylinder(Trim, Lantern + FVector(0.f, 0.f, NaveHeight + RoofRise + 60.f), Radius + 6.f, Radius + 6.f, 14.f, 8, false, true);
		Keep.AddCylinder(Trim, Lantern + FVector(0.f, 0.f, Top - 10.f), Radius + 20.f, Radius + 20.f, 24.f, 8, false, true);
		const float FaceRadius = (Radius - 6.f) * FMath::Cos(PI / 8.f);
		for (int32 Face = 0; Face < 8; ++Face)
		{
			const float Angle = PI / 8.f + 2.f * PI * Face / 8;
			const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			AddLancet(Keep, ColdGlow, Lantern + Out * FaceRadius + FVector(0.f, 0.f, 2900.f), FVector(-Out.Y, Out.X, 0.f), Out, 96.f, 760.f);
			const FVector Corner(FMath::Cos(Angle + PI / 8.f), FMath::Sin(Angle + PI / 8.f), 0.f);
			AddPinnacle(Keep, Lantern + Corner * (Radius + 6.f) + FVector(0.f, 0.f, Top + 14.f), 18.f, 460.f);
		}
		AddSpire(Keep, Lantern + FVector(0.f, 0.f, Top + 14.f), Radius - 14.f, 2500.f, 8);
	}

	// Gargoyles at the nave's corners, leaning out over the aisles.
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (float Y : { NaveFront + 30.f, NaveBack - 30.f })
		{
			const FVector Perch(SX * (NaveHalf + 30.f), Y, NaveHeight - 30.f);
			Keep.AddBlob(Stone, Perch, FVector(38.f, 16.f, 18.f), 1, 0.25f, 3.f);
			Keep.AddBlob(Stone, Perch + FVector(SX * 40.f, 0.f, 6.f), FVector(16.f, 13.f, 14.f), 1, 0.2f, 3.f);
			for (int32 Horn = -1; Horn <= 1; Horn += 2)
			{
				Keep.AddCone(Bone, Perch + FVector(SX * 40.f, Horn * 8.f, 16.f), Perch + FVector(SX * 30.f, Horn * 16.f, 42.f), 4.f, 5);
			}
		}
	}
	Spawn(Keep, TEXT("CastleKeep"));

	// A cold glow before the rose window, so the front reads at dusk.
	SpawnLight(FVector(0.f, FrontY - 260.f, 1500.f), FLinearColor(0.55f, 0.45f, 1.f), 900.f, 900.f, false);
}

// --- the Sunken Field --------------------------------------------------------------------------

void FShadowGodsSliceArt::AddGrave(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& Grave, int32 Index)
{
	FRandomStream& Random = Builder.GetRandom();
	const FRotator Lean(Random.FRandRange(-9.f, 9.f), Grave.Rotation.Yaw, Random.FRandRange(-6.f, 6.f));
	Builder.SetTransform(FTransform(Lean, Grave.Location));
	switch (Index % 4)
	{
	case 0:
	case 3:
		// A weathered headstone with a rounded top.
		Builder.AddRoughBox(Rock, FVector(0.f, 0.f, 36.f), FVector(15.f, 48.f, 36.f), 2.5f);
		Builder.AddBlob(Rock, FVector(0.f, 0.f, 72.f), FVector(15.f, 47.f, 22.f), 1, 0.08f, 2.f, 0.f);
		break;
	case 1:
	{
		// A ringed stone cross.
		Builder.AddRoughBox(Rock, FVector(0.f, 0.f, 8.f), FVector(22.f, 32.f, 8.f), 2.f);
		Builder.AddBeam(Rock, FVector(0.f, 0.f, 10.f), FVector(0.f, 0.f, 108.f), 16.f);
		Builder.AddBeam(Rock, FVector(0.f, -36.f, 78.f), FVector(0.f, 36.f, 78.f), 15.f);
		TArray<FVector> Ring;
		TArray<float> Radii;
		for (int32 Step = 0; Step <= 16; ++Step)
		{
			const float Angle = 2.f * PI * Step / 16;
			Ring.Add(FVector(0.f, FMath::Cos(Angle) * 23.f, 78.f + FMath::Sin(Angle) * 23.f));
			Radii.Add(3.5f);
		}
		Builder.AddTube(Rock, Ring, Radii, 6, false);
		break;
	}
	default:
		// A soldier's grave: a rusted sword driven in, a dented helm on its pommel.
		Builder.AddBlade(Rust, DarkPlanks, 120.f, 8.f, 40.f);
		Builder.AddBlob(Steel, FVector(0.f, 0.f, 112.f), FVector(13.f, 12.f, 14.f), 1, 0.1f, 2.f, -0.2f);
		break;
	}
	// The earth over the grave.
	Builder.ResetTransform();
	const FVector Forward = Grave.Rotation.RotateVector(FVector(1.f, 0.f, 0.f));
	Builder.AddBlob(Mud, Grave.Location + Forward * 70.f - FVector(0.f, 0.f, 8.f), FVector(70.f, 42.f, 16.f), 1, 0.18f, 2.f, 0.f);
}

void FShadowGodsSliceArt::AddBrokenColumn(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& Pillar)
{
	FRandomStream& Random = Builder.GetRandom();
	Builder.SetTransform(FTransform(Pillar.Rotation, Pillar.Location));
	Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, 12.f), FVector(58.f, 58.f, 12.f), 3.f);
	float Z = 24.f;
	while (Z < Pillar.Height - 40.f)
	{
		const float Drum = FMath::Min(Random.FRandRange(55.f, 75.f), Pillar.Height - Z);
		Builder.AddCylinder(Masonry, FVector(Random.FRandRange(-2.f, 2.f), Random.FRandRange(-2.f, 2.f), Z), 44.f, 43.f, Drum - 2.f, 16, false, true, 1.2f);
		Z += Drum;
	}
	// The broken top: a jagged crown of chunks.
	for (int32 Chunk = 0; Chunk < 4; ++Chunk)
	{
		const float Angle = 2.f * PI * Chunk / 4 + Random.FRandRange(0.f, 0.8f);
		const FVector Spot(FMath::Cos(Angle) * 22.f, FMath::Sin(Angle) * 22.f, Z + Random.FRandRange(4.f, 26.f));
		Builder.AddOrientedBox(Masonry, Spot, FRotator(Random.FRandRange(-20.f, 20.f), FMath::RadiansToDegrees(Angle), Random.FRandRange(-20.f, 20.f)), FVector(18.f, 14.f, Random.FRandRange(8.f, 24.f)), 3.f);
	}
	Builder.ResetTransform();
	// Fallen drums and rubble around the base.
	for (int32 Piece = 0; Piece < 5; ++Piece)
	{
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		const FVector Spot = Pillar.Location + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Random.FRandRange(90.f, 190.f);
		if (Piece == 0)
		{
			Builder.SetTransform(FTransform(FRotator(90.f, FMath::RadiansToDegrees(Angle) + 90.f, 0.f), Spot + FVector(0.f, 0.f, 42.f)));
			Builder.AddCylinder(Masonry, FVector(0.f, 0.f, -32.f), 42.f, 42.f, 64.f, 16, true, true, 1.5f);
			Builder.ResetTransform();
		}
		else
		{
			Builder.AddOrientedBox(Masonry, Spot + FVector(0.f, 0.f, 8.f), FRotator(Random.FRandRange(-25.f, 25.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-25.f, 25.f)), FVector(Random.FRandRange(8.f, 18.f), Random.FRandRange(8.f, 16.f), Random.FRandRange(6.f, 12.f)), 2.f);
		}
	}
}

void FShadowGodsSliceArt::AddBanner(FShadowGodsMeshBuilder& Builder, const FVector& Top, float Yaw, float Height, FName Cloth, bool bSigil)
{
	const FTransform Parent = Builder.GetTransform();
	Builder.SetTransform(FTransform(FRotator(0.f, Yaw, 0.f), Top) * Parent);
	Builder.AddBeam(DarkPlanks, FVector(0.f, -55.f, 0.f), FVector(0.f, 55.f, 0.f), 7.f);
	// Cloth hangs from the crossbar, its lower edge cut into tatters.
	Builder.AddBox(Cloth, FVector(0.f, 0.f, -Height * 0.5f), FVector(1.5f, 48.f, Height * 0.5f));
	for (int32 Tatter = 0; Tatter < 4; ++Tatter)
	{
		Builder.AddCone(Cloth, FVector(0.f, -36.f + Tatter * 24.f, -Height), FVector(0.f, -36.f + Tatter * 24.f, -Height - 28.f), 12.f, 4);
	}
	if (bSigil)
	{
		// Antiga Alexandria's sigil: a crescent cradling a star.
		Builder.SetTransform(FTransform(FRotator(90.f, 0.f, 0.f), FVector(3.f, 0.f, -Height * 0.42f)) * FTransform(FRotator(0.f, Yaw, 0.f), Top) * Parent);
		TArray<FVector2D> Crescent;
		for (int32 Step = 0; Step <= 10; ++Step)
		{
			const float Angle = PI * (0.15f + 0.7f * Step / 10.f);
			Crescent.Add(FVector2D(FMath::Cos(Angle) * 30.f, -FMath::Sin(Angle) * 30.f));
		}
		Builder.AddExtrudedPolygon(TEXT("Metal_DarkSteel:Gold"), Crescent, 1.5f);
		TArray<FVector2D> Star;
		for (int32 Point = 0; Point < 8; ++Point)
		{
			const float Angle = PI * Point / 4.f;
			const float Radius = (Point % 2 == 0) ? 13.f : 5.f;
			Star.Add(FVector2D(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius - 2.f));
		}
		Builder.AddExtrudedPolygon(TEXT("Metal_DarkSteel:Gold"), Star, 1.5f);
	}
	Builder.SetTransform(Parent);
}

void FShadowGodsSliceArt::BuildSunkenField()
{
	FShadowGodsMeshBuilder Builder(2000);
	int32 Index = 0;
	for (const FShadowGodsSliceArtLayout::FPlacement& Grave : Layout.Graves)
	{
		AddGrave(Builder, Grave, Index++);
	}
	for (const FShadowGodsSliceArtLayout::FPlacement& Pillar : Layout.Pillars)
	{
		AddBrokenColumn(Builder, Pillar);
	}

	// What the Last War left: rusted blades, broken spears, tattered standards, bones.
	FRandomStream Random(2024);
	auto FieldSpot = [&Random]()
	{
		for (int32 Attempt = 0; Attempt < 20; ++Attempt)
		{
			const FVector Spot(SunkenFieldCenter.X + Random.FRandRange(-1500.f, 1500.f), Random.FRandRange(-1800.f, 1800.f), 0.f);
			if (FMath::Abs(Spot.Y) > 380.f)
			{
				return Spot;
			}
		}
		return FVector(SunkenFieldCenter.X, 900.f, 0.f);
	};
	for (int32 Blade = 0; Blade < 16; ++Blade)
	{
		const FVector Spot = FieldSpot();
		Builder.SetTransform(FTransform(FRotator(Random.FRandRange(-25.f, 25.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-20.f, 20.f)), Spot));
		Builder.AddBlade(Rust, DarkPlanks, 100.f, 7.f, 30.f);
		Builder.ResetTransform();
	}
	for (int32 Standard = 0; Standard < 6; ++Standard)
	{
		const FVector Spot = FieldSpot();
		const float Lean = Random.FRandRange(-14.f, 14.f);
		Builder.SetTransform(FTransform(FRotator(Lean, Random.FRandRange(0.f, 360.f), 0.f), Spot));
		Builder.AddBeam(DarkPlanks, FVector(0.f, 0.f, -20.f), FVector(0.f, 0.f, 330.f), 7.f);
		Builder.AddCone(Rust, FVector(0.f, 0.f, 330.f), FVector(0.f, 0.f, 365.f), 5.f, 4);
		AddBanner(Builder, FVector(0.f, 0.f, 310.f), 0.f, 150.f, TEXT("Cloth_Rough:Crimson"), Standard % 2 == 0);
		Builder.ResetTransform();
	}
	for (int32 Pile = 0; Pile < 14; ++Pile)
	{
		const FVector Spot = FieldSpot();
		for (int32 BoneIndex = 0; BoneIndex < 5; ++BoneIndex)
		{
			const FVector Offset(Random.FRandRange(-30.f, 30.f), Random.FRandRange(-30.f, 30.f), 3.f);
			const FVector Direction = FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f).Vector();
			Builder.AddTube(Bone, { Spot + Offset, Spot + Offset + Direction * Random.FRandRange(25.f, 40.f) }, { 2.4f, 2.f }, 6, true);
		}
		Builder.AddBlob(Bone, Spot + FVector(0.f, 0.f, 9.f), FVector(10.f, 8.f, 9.f), 1, 0.1f, 3.f, -0.4f);
	}
	Spawn(Builder, TEXT("SunkenField"));

	// Dead trees along the cliffs at the field's edge (away from the fighting).
	FShadowGodsMeshBuilder Trees(2100);
	for (int32 Tree = 0; Tree < 7; ++Tree)
	{
		const FVector Base(-2000.f - Tree * 520.f, (Tree % 2 == 0 ? -1.f : 1.f) * (GroundHalfExtent - 450.f - Random.FRandRange(0.f, 250.f)), 0.f);
		AddTree(Trees, Base, Random.FRandRange(420.f, 640.f), 0.f, 2100 + Tree, true);
	}
	Spawn(Trees, TEXT("DeadTrees"));
}

// --- Thornhollow Wood --------------------------------------------------------------------------

void FShadowGodsSliceArt::AddTree(FShadowGodsMeshBuilder& Builder, const FVector& Base, float TrunkHeight, float CanopyRadius, int32 Seed, bool bDead)
{
	FRandomStream Random(Seed);
	if (!bDead && Seed % 3 == 0)
	{
		// A black pine: straight trunk, stacked needle tiers.
		Builder.AddTube(Bark, { Base - FVector(0.f, 0.f, 10.f), Base + FVector(0.f, 0.f, TrunkHeight * 0.5f), Base + FVector(0.f, 0.f, TrunkHeight + CanopyRadius * 2.2f) },
			{ TreeTrunkRadius + 4.f, TreeTrunkRadius - 6.f, 4.f }, 9, true);
		const int32 Tiers = 5;
		for (int32 Tier = 0; Tier < Tiers; ++Tier)
		{
			const float Alpha = static_cast<float>(Tier) / Tiers;
			const float Radius = CanopyRadius * FMath::Lerp(1.05f, 0.35f, Alpha) * Random.FRandRange(0.9f, 1.1f);
			const float Bottom = TrunkHeight * 0.55f + Alpha * (TrunkHeight * 0.45f + CanopyRadius * 1.6f);
			const FVector TierBase = Base + FVector(Random.FRandRange(-8.f, 8.f), Random.FRandRange(-8.f, 8.f), Bottom);
			Builder.AddCone(Needles, TierBase, TierBase + FVector(0.f, 0.f, Radius * 1.25f), Radius, 11);
			Builder.AddBlob(Needles, TierBase + FVector(0.f, 0.f, Radius * 0.12f), FVector(Radius * 0.95f, Radius * 0.95f, Radius * 0.22f), 1, 0.35f, 3.f);
		}
		return;
	}
	const FVector Lean(Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f), 0.f);
	TArray<FVector> Trunk;
	TArray<float> Radii;
	const int32 Steps = 7;
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const float Alpha = static_cast<float>(Step) / Steps;
		const FVector Wobble(FMath::PerlinNoise1D(Alpha * 3.f + Seed * 0.37f), FMath::PerlinNoise1D(Alpha * 3.f + Seed * 0.71f + 9.f), 0.f);
		Trunk.Add(Base + FVector(0.f, 0.f, -10.f + (TrunkHeight + 10.f) * Alpha) + (Lean * 30.f * Alpha * Alpha) + Wobble * 14.f * Alpha);
		Radii.Add(FMath::Lerp(TreeTrunkRadius + 6.f, 12.f, FMath::Pow(Alpha, 0.8f)) * (1.f + 0.12f * FMath::PerlinNoise1D(Alpha * 7.f + Seed)));
	}
	Builder.AddTube(Bark, Trunk, Radii, 10, true);

	// Root flares.
	for (int32 Root = 0; Root < 4; ++Root)
	{
		const float Angle = 2.f * PI * Root / 4 + Random.FRandRange(-0.4f, 0.4f);
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		Builder.AddTube(Bark, { Base + FVector(0.f, 0.f, 45.f), Base + Out * 40.f + FVector(0.f, 0.f, 12.f), Base + Out * Random.FRandRange(80.f, 120.f) - FVector(0.f, 0.f, 8.f) },
			{ 17.f, 11.f, 3.f }, 6, true);
	}

	// Branches from the upper trunk, with the canopy clumped at their ends.
	const FName Foliage = (Seed % 5 == 1) ? Needles : Leaves;
	const int32 BranchCount = bDead ? Random.RandRange(4, 6) : Random.RandRange(3, 5);
	for (int32 Branch = 0; Branch < BranchCount; ++Branch)
	{
		const float Alpha = Random.FRandRange(0.55f, 0.92f);
		const int32 Joint = FMath::Clamp(FMath::RoundToInt(Alpha * Steps), 1, Steps);
		const FVector Start = Trunk[Joint];
		const float Angle = 2.f * PI * Branch / BranchCount + Random.FRandRange(-0.5f, 0.5f);
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		const float Reach = bDead ? Random.FRandRange(120.f, 220.f) : FMath::Max(80.f, CanopyRadius * Random.FRandRange(0.6f, 0.9f));
		const FVector Mid = Start + Out * Reach * 0.55f + FVector(0.f, 0.f, Random.FRandRange(30.f, 70.f));
		const FVector End = Start + Out * Reach + FVector(0.f, 0.f, Random.FRandRange(bDead ? -10.f : 40.f, bDead ? 90.f : 120.f));
		Builder.AddTube(Bark, { Start, Mid, End }, { 10.f, 6.f, 2.f }, 6, true);
		if (bDead && Random.FRand() < 0.6f)
		{
			const FVector Twig = End + FVector(Random.FRandRange(-40.f, 40.f), Random.FRandRange(-40.f, 40.f), Random.FRandRange(20.f, 60.f));
			Builder.AddTube(Bark, { Mid, (Mid + Twig) * 0.5f + FVector(0.f, 0.f, 10.f), Twig }, { 4.f, 2.5f, 1.f }, 5, true);
		}
		if (!bDead)
		{
			const float Clump = CanopyRadius * Random.FRandRange(0.45f, 0.65f);
			Builder.AddBlob(Foliage, End + FVector(0.f, 0.f, Clump * 0.3f), FVector(Clump, Clump, Clump * 0.8f), 2, 0.38f, 2.6f);
		}
	}
	if (!bDead)
	{
		// A cloud of clumps rather than one dome: denser at the core, ragged at the edge.
		const FVector Crown = Base + FVector(0.f, 0.f, TrunkHeight + CanopyRadius * 0.5f) + Lean * 30.f;
		Builder.AddBlob(Foliage, Crown, FVector(CanopyRadius * 0.62f, CanopyRadius * 0.62f, CanopyRadius * 0.55f), 2, 0.35f, 2.4f, -1.f, true);
		const int32 Clumps = Random.RandRange(7, 10);
		for (int32 Clump = 0; Clump < Clumps; ++Clump)
		{
			const float Yaw = 2.f * PI * Clump / Clumps + Random.FRandRange(-0.35f, 0.35f);
			const float Pitch = Random.FRandRange(-0.35f, 0.9f);
			const FVector Direction(FMath::Cos(Yaw) * FMath::Cos(Pitch), FMath::Sin(Yaw) * FMath::Cos(Pitch), FMath::Sin(Pitch));
			const float Size = CanopyRadius * Random.FRandRange(0.36f, 0.52f);
			Builder.AddBlob(Foliage, Crown + Direction * CanopyRadius * Random.FRandRange(0.5f, 0.75f), FVector(Size, Size, Size * 0.8f), 2, 0.4f, 3.2f, -1.f, true);
		}
	}
}

void FShadowGodsSliceArt::BuildThornhollow()
{
	// Trees in batches so each actor stays a reasonable size for culling.
	FShadowGodsMeshBuilder Batch(3000);
	int32 InBatch = 0;
	int32 Index = 0;
	for (const FShadowGodsSliceArtLayout::FPlacement& Tree : Layout.Trees)
	{
		AddTree(Batch, Tree.Location, Tree.Height, Tree.Size, 3000 + Index, false);
		++Index;
		if (++InBatch == 12)
		{
			Spawn(Batch, TEXT("Trees"));
			Batch = FShadowGodsMeshBuilder(3000 + Index);
			InBatch = 0;
		}
	}
	Spawn(Batch, TEXT("Trees"));

	// Undergrowth: ferns and brambles, mossy rocks; the Alpha's clearing is littered with bones.
	FShadowGodsMeshBuilder Ground(3500);
	FRandomStream Random(3501);
	const FVector Clearing = PointsOfInterest.FindRef(UShadowGodsSliceWorldSubsystem::POI_ThornhollowClearing);
	for (int32 Bush = 0; Bush < 110; ++Bush)
	{
		const FVector Spot(Random.FRandRange(-2700.f, 2700.f), Random.FRandRange(3700.f, 8700.f), 0.f);
		if (FMath::Abs(Spot.X) < 380.f || FVector::Dist2D(Spot, Clearing) < 850.f)
		{
			continue;
		}
		if (Bush % 4 == 0)
		{
			const float Size = Random.FRandRange(30.f, 70.f);
			Ground.AddBlob(TEXT("Stone_Rock:Moss"), Spot + FVector(0.f, 0.f, Size * 0.2f), FVector(Size * 1.3f, Size, Size * 0.7f), 1, 0.3f, 2.f, -0.5f);
		}
		else
		{
			const float Size = Random.FRandRange(45.f, 90.f);
			Ground.AddBlob(Bush % 3 == 0 ? Leaves : Needles, Spot + FVector(0.f, 0.f, Size * 0.3f), FVector(Size * 1.2f, Size * 1.2f, Size * 0.6f), 1, 0.45f, 3.f, -0.4f);
		}
	}
	for (int32 Pile = 0; Pile < 10; ++Pile)
	{
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		const FVector Spot = Clearing + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Random.FRandRange(200.f, 750.f);
		for (int32 BoneIndex = 0; BoneIndex < 6; ++BoneIndex)
		{
			const FVector Start = Spot + FVector(Random.FRandRange(-35.f, 35.f), Random.FRandRange(-35.f, 35.f), 4.f);
			Ground.AddTube(Bone, { Start, Start + FRotator(Random.FRandRange(-10.f, 10.f), Random.FRandRange(0.f, 360.f), 0.f).Vector() * Random.FRandRange(30.f, 55.f) }, { 3.f, 2.4f }, 6, true);
		}
		// An antlered skull.
		const FVector Skull = Spot + FVector(0.f, 0.f, 12.f);
		Ground.AddBlob(Bone, Skull, FVector(18.f, 12.f, 11.f), 1, 0.12f, 3.f, -0.3f);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Ground.AddTube(Bone, { Skull + FVector(4.f, Side * 8.f, 8.f), Skull + FVector(-6.f, Side * 30.f, 38.f), Skull + FVector(-20.f, Side * 42.f, 70.f) }, { 3.f, 2.2f, 0.8f }, 5, true);
		}
	}
	Spawn(Ground, TEXT("Undergrowth"));
}

// --- Duskwatch ---------------------------------------------------------------------------------

void FShadowGodsSliceArt::AddMasonryWall(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FWall& Wall, bool bCrenellated, bool bRuined)
{
	FRandomStream& Random = Builder.GetRandom();
	const FVector Delta = Wall.To - Wall.From;
	const float Length = Delta.Size2D();
	const FTransform Frame(FRotator(0.f, Delta.Rotation().Yaw, 0.f), Wall.From);
	Builder.SetTransform(Frame);
	const float T = Wall.Thickness * 0.5f + 2.f;

	Builder.AddBox(Masonry, FVector(Length * 0.5f, 0.f, Wall.Height * 0.5f), FVector(Length * 0.5f + 2.f, T, Wall.Height * 0.5f), 0);

	// Pilasters and a plinth course.
	Builder.AddRoughBox(Masonry, FVector(Length * 0.5f, 0.f, 18.f), FVector(Length * 0.5f + 4.f, T + 7.f, 18.f), 2.f);
	if (bRuined)
	{
		for (float X = 0.f; X <= Length; X += 330.f)
		{
			Builder.AddRoughBox(Masonry, FVector(X, 0.f, Wall.Height * 0.5f), FVector(26.f, T + 12.f, Wall.Height * 0.5f + Random.FRandRange(0.f, 30.f)), 3.f);
		}
		// A ragged top: blocks of uneven height, some fallen at the foot.
		for (float X = 30.f; X < Length - 30.f; X += Random.FRandRange(60.f, 110.f))
		{
			const float Height = Random.FRandRange(-10.f, 45.f);
			if (Height > 5.f)
			{
				Builder.AddRoughBox(Masonry, FVector(X, Random.FRandRange(-6.f, 6.f), Wall.Height + Height * 0.5f), FVector(Random.FRandRange(25.f, 40.f), T * 0.85f, Height * 0.5f), 4.f);
			}
			if (Random.FRand() < 0.2f)
			{
				const float Side = Random.FRand() < 0.5f ? -1.f : 1.f;
				Builder.AddOrientedBox(Masonry, FVector(X, Side * (T + Random.FRandRange(30.f, 90.f)), 12.f), FRotator(Random.FRandRange(-20.f, 20.f), Random.FRandRange(0.f, 90.f), Random.FRandRange(-20.f, 20.f)), FVector(20.f, 16.f, 12.f), 3.f);
			}
		}
	}
	if (bCrenellated)
	{
		Builder.AddRoughBox(Masonry, FVector(Length * 0.5f, 0.f, Wall.Height + 5.f), FVector(Length * 0.5f + 6.f, T + 5.f, 6.f), 1.f);
		for (float X = 35.f; X < Length - 20.f; X += 115.f)
		{
			Builder.AddRoughBox(Masonry, FVector(X, 0.f, Wall.Height + 40.f), FVector(28.f, T, 30.f), 2.f);
		}
	}
	Builder.ResetTransform();
}

void FShadowGodsSliceArt::AddBrazier(FShadowGodsMeshBuilder& Builder, const FVector& Base)
{
	for (int32 Leg = 0; Leg < 3; ++Leg)
	{
		const float Angle = 2.f * PI * Leg / 3;
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		Builder.AddBeam(Rust, Base + Out * 34.f, Base + Out * 16.f + FVector(0.f, 0.f, 86.f), 5.f);
	}
	Builder.AddCylinder(Rust, Base + FVector(0.f, 0.f, 80.f), 20.f, 40.f, 26.f, 12, true, false);
	Builder.AddBlob(TEXT("Glow_Ember"), Base + FVector(0.f, 0.f, 104.f), FVector(32.f, 32.f, 12.f), 1, 0.4f, 3.f);
	SpawnLight(Base + FVector(0.f, 0.f, 150.f), FLinearColor(1.f, 0.45f, 0.15f), 2600.f, 900.f, true, 1.f);
}

void FShadowGodsSliceArt::BuildDuskwatch()
{
	FShadowGodsMeshBuilder Builder(4000);
	FRandomStream& Random = Builder.GetRandom();
	const FVector C = TowerPlatformCenter;
	const float S = TowerPlatformHalfSize;
	const float H = TowerPlatformHeight;

	// The platform: masonry sides with buttresses, flagstones on top.
	Builder.AddBox(Masonry, C + FVector(0.f, 0.f, H * 0.5f), FVector(S + 2.f, S + 2.f, H * 0.5f), 16);
	for (float Offset = -S + 150.f; Offset <= S - 150.f; Offset += 300.f)
	{
		Builder.AddRoughBox(Masonry, C + FVector(S + 22.f, Offset, H * 0.5f - 20.f), FVector(28.f, 32.f, H * 0.5f - 20.f), 3.f);
		Builder.AddRoughBox(Masonry, C + FVector(Offset, S + 22.f, H * 0.5f - 20.f), FVector(32.f, 28.f, H * 0.5f - 20.f), 3.f);
		Builder.AddRoughBox(Masonry, C + FVector(Offset, -S - 22.f, H * 0.5f - 20.f), FVector(32.f, 28.f, H * 0.5f - 20.f), 3.f);
	}
	for (float X = -S + 60.f; X < S; X += 120.f)
	{
		for (float Y = -S + 60.f; Y < S; Y += 120.f)
		{
			Builder.AddRoughBox(Masonry, C + FVector(X, Y, H - 3.f), FVector(57.f, 57.f, 5.f), 1.2f);
		}
	}

	// The ramp: a sloped stone causeway with kerbs.
	{
		const float EndX = C.X - S;
		const FVector A(RampStartX, -RampHalfWidth, 0.f), B(RampStartX, RampHalfWidth, 0.f);
		const FVector D(EndX, -RampHalfWidth, H), E(EndX, RampHalfWidth, H);
		Builder.AddQuad(Masonry, A, B, E, D, FVector(-0.5f, 0.f, 1.f));
		Builder.AddQuad(Masonry, A, D, FVector(EndX, -RampHalfWidth, 0.f), FVector(EndX, -RampHalfWidth, 0.f), FVector(0.f, -1.f, 0.f));
		Builder.AddQuad(Masonry, B, FVector(EndX, RampHalfWidth, 0.f), E, E, FVector(0.f, 1.f, 0.f));
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Builder.AddBeam(Rock, FVector(RampStartX, Side * (RampHalfWidth + 8.f), 10.f), FVector(EndX, Side * (RampHalfWidth + 8.f), H + 12.f), 20.f, 30.f);
		}
	}

	// Parapets with merlons.
	for (const FShadowGodsSliceArtLayout::FWall& Wall : Layout.Walls)
	{
		if (Wall.Kind == FShadowGodsSliceArtLayout::EWallKind::Parapet)
		{
			AddMasonryWall(Builder, Wall, true, false);
		}
	}

	// The broken tower: a stone shaft, arrow slits, a ruined crown.
	const FVector TowerBase = C + TowerOffset + FVector(0.f, 0.f, H);
	Builder.AddCylinder(Masonry, TowerBase, TowerRadius + 14.f, TowerRadius + 2.f, 940.f, 26, false, false, 5.f, 8);
	for (int32 Slit = 0; Slit < 9; ++Slit)
	{
		const float Angle = 2.f * PI * (Slit % 3) / 3 + Slit * 0.9f;
		const float Z = 200.f + (Slit / 3) * 260.f;
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		Builder.AddOrientedBox(TEXT("Stone_Rock:Void"), TowerBase + Out * (TowerRadius + 8.f - Z * 0.0128f) + FVector(0.f, 0.f, Z), FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FVector(4.f, 9.f, 38.f));
	}
	for (int32 Block = 0; Block < 26; ++Block)
	{
		const float Angle = 2.f * PI * Block / 26;
		const float Height = (Block % 7 < 3) ? Random.FRandRange(0.f, 30.f) : Random.FRandRange(60.f, 320.f);
		if (Height < 8.f)
		{
			continue;
		}
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		Builder.AddOrientedBox(Masonry, TowerBase + Out * (TowerRadius - 12.f) + FVector(0.f, 0.f, 940.f + Height * 0.5f), FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FVector(16.f, 26.f, Height * 0.5f), 3.f);
	}

	// The cult's ritual circle, braziers and violet standards.
	const FVector Ritual = C + FVector(-120.f, -150.f, H + 3.f);
	for (float Radius : { 330.f, 260.f })
	{
		TArray<FVector> Ring;
		TArray<float> Radii;
		for (int32 Step = 0; Step <= 48; ++Step)
		{
			const float Angle = 2.f * PI * Step / 48;
			Ring.Add(Ritual + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f));
			Radii.Add(3.5f);
		}
		Builder.AddTube(TEXT("Glow_Rune"), Ring, Radii, 5, false);
	}
	for (int32 Rune = 0; Rune < 7; ++Rune)
	{
		const float Angle = 2.f * PI * Rune / 7;
		const FVector Spot = Ritual + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * 295.f;
		Builder.AddOrientedBox(TEXT("Glow_Rune"), Spot + FVector(0.f, 0.f, 1.f), FRotator(0.f, FMath::RadiansToDegrees(Angle) + 45.f, 0.f), FVector(16.f, 4.f, 1.5f));
		Builder.AddOrientedBox(Rock, Spot * 1.f + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * 70.f + FVector(0.f, 0.f, 40.f), FRotator(0.f, FMath::RadiansToDegrees(Angle), Random.FRandRange(-6.f, 6.f)), FVector(12.f, 22.f, 40.f), 3.f);
	}
	Builder.AddBlob(TEXT("Glow_CultFire"), Ritual + FVector(0.f, 0.f, 16.f), FVector(26.f, 26.f, 14.f), 1, 0.4f, 3.f);
	AddBrazier(Builder, C + FVector(-S + 120.f, S - 120.f, H));
	AddBrazier(Builder, C + FVector(-S + 120.f, -S + 120.f, H));
	AddBrazier(Builder, C + FVector(S - 160.f, -S + 140.f, H));
	for (int32 Corner = 0; Corner < 3; ++Corner)
	{
		const FVector Spot = C + FVector(Corner == 0 ? S - 20.f : -S + 20.f, Corner == 2 ? S - 20.f : -S + 20.f, H);
		if (Corner == 1)
		{
			continue; // the ramp side stays open
		}
		Builder.AddBeam(DarkPlanks, Spot, Spot + FVector(0.f, 0.f, 380.f), 9.f);
		AddBanner(Builder, Spot + FVector(0.f, 0.f, 360.f), Corner * 90.f + 45.f, 220.f, TEXT("Cloth_Rough:Violet"), false);
	}
	SpawnLight(Ritual + FVector(0.f, 0.f, 80.f), FLinearColor(0.45f, 1.f, 0.35f), 1800.f, 700.f, true, 0.9f);
	Spawn(Builder, TEXT("Duskwatch"));
}

// --- Ashgrave Barrow ---------------------------------------------------------------------------

void FShadowGodsSliceArt::BuildBarrow()
{
	FShadowGodsMeshBuilder Builder(5000);
	FRandomStream& Random = Builder.GetRandom();
	for (const FShadowGodsSliceArtLayout::FWall& Wall : Layout.Walls)
	{
		if (Wall.Kind == FShadowGodsSliceArtLayout::EWallKind::Barrow)
		{
			AddMasonryWall(Builder, Wall, false, true);
		}
	}

	// Lintels and jambs over the three doorways.
	auto Doorway = [&](const FVector& Center, float Yaw, float HalfWidth, float Thickness)
	{
		Builder.SetTransform(FTransform(FRotator(0.f, Yaw, 0.f), Center));
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Builder.AddRoughBox(Masonry, FVector(0.f, Side * (HalfWidth + 20.f), 200.f), FVector(Thickness * 0.5f + 14.f, 26.f, 200.f), 2.f);
		}
		Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, 415.f), FVector(Thickness * 0.5f + 12.f, HalfWidth + 60.f, 34.f), 2.f);
		Builder.AddBlob(Bone, FVector(Thickness * 0.5f + 14.f, 0.f, 412.f), FVector(10.f, 13.f, 14.f), 1, 0.08f, 3.f);
		Builder.ResetTransform();
	};
	Doorway(FVector(BarrowNorthX, 0.f, 0.f), 0.f, DoorHalfWidth, 80.f);
	Doorway(FVector(BarrowInnerX, 0.f, 0.f), 0.f, DoorHalfWidth, 80.f);
	Doorway(FVector((-5600.f + -6050.f) * 0.5f, BarrowSideWallY, 0.f), 90.f, 225.f, 60.f);

	// Flagstones across the barrow floor, on a bed of silt that shows in the joints.
	Builder.AddBox(Mud, FVector((BarrowNorthX + BarrowSouthX) * 0.5f, 0.f, -1.5f), FVector((BarrowNorthX - BarrowSouthX) * 0.5f, BarrowHalfWidth, 1.f), 32);
	for (float X = BarrowSouthX + 70.f; X < BarrowNorthX; X += 140.f)
	{
		for (float Y = -BarrowHalfWidth + 70.f; Y < BarrowHalfWidth; Y += 140.f)
		{
			Builder.AddRoughBox(TEXT("Stone_Masonry:Dark"), FVector(X + Random.FRandRange(-2.f, 2.f), Y + Random.FRandRange(-2.f, 2.f), -2.f), FVector(Random.FRandRange(64.f, 68.f), Random.FRandRange(64.f, 68.f), 4.f), 1.2f);
			if (Random.FRand() < 0.12f)
			{
				// Silt and debris washed between the flags.
				Builder.AddBlob(Mud, FVector(X + Random.FRandRange(-40.f, 40.f), Y + Random.FRandRange(-40.f, 40.f), 0.f), FVector(Random.FRandRange(40.f, 80.f), Random.FRandRange(30.f, 60.f), 5.f), 1, 0.3f, 2.f, 0.f);
			}
		}
	}

	// The sarcophagus and its knightly effigy.
	{
		const FVector P = SarcophagusCenter;
		Builder.AddRoughBox(Masonry, P + FVector(0.f, 0.f, 42.f), FVector(SarcophagusSize.X * 0.5f - 4.f, SarcophagusSize.Y * 0.5f - 4.f, 42.f), 1.5f);
		Builder.AddRoughBox(Rock, P + FVector(0.f, 0.f, 90.f), FVector(SarcophagusSize.X * 0.5f + 6.f, SarcophagusSize.Y * 0.5f + 6.f, 8.f), 1.f);
		Builder.AddBlob(Rock, P + FVector(-8.f, 0.f, 106.f), FVector(62.f, 24.f, 12.f), 2, 0.08f, 2.f, -0.5f);
		Builder.AddBlob(Rock, P + FVector(70.f, 0.f, 112.f), FVector(15.f, 13.f, 13.f), 1, 0.05f, 2.f);
		Builder.SetTransform(FTransform(FRotator(0.f, 0.f, 90.f), P + FVector(0.f, 0.f, 120.f)));
		Builder.AddExtrudedPolygon(Rust, { FVector2D(-80.f, -3.f), FVector2D(40.f, -4.f), FVector2D(52.f, 0.f), FVector2D(40.f, 4.f), FVector2D(-80.f, 3.f) }, 2.f, 0.8f);
		Builder.ResetTransform();
		Builder.AddBeam(Rust, P + FVector(40.f, -16.f, 120.f), P + FVector(40.f, 16.f, 120.f), 4.f);
		for (int32 Candle = 0; Candle < 12; ++Candle)
		{
			const float Angle = 2.f * PI * Candle / 12;
			const FVector Spot = P + FVector(FMath::Cos(Angle) * 175.f, FMath::Sin(Angle) * 110.f, 0.f);
			const float Height = 12.f + (Candle % 4) * 7.f;
			Builder.AddCylinder(Bone, Spot, 4.f, 3.5f, Height, 8, false, true);
			Builder.AddBlob(TEXT("Glow_Candle"), Spot + FVector(0.f, 0.f, Height + 3.f), FVector(1.8f, 1.8f, 3.4f), 1, 0.f, 1.f);
		}
		SpawnLight(P + FVector(0.f, 0.f, 160.f), FLinearColor(1.f, 0.6f, 0.3f), 1400.f, 650.f, true, 0.2f);
	}

	// Skull piles along the hall's walls, banners bearing Antiga Alexandria's sigil.
	for (int32 Pile = 0; Pile < 9; ++Pile)
	{
		const float Side = (Pile % 2 == 0) ? -1.f : 1.f;
		const FVector Spot(Random.FRandRange(BarrowSouthX + 150.f, BarrowNorthX - 200.f), Side * (BarrowHalfWidth - 90.f), 0.f);
		for (int32 Skull = 0; Skull < 14; ++Skull)
		{
			const float Layer = Skull < 7 ? 0.f : (Skull < 11 ? 1.f : 2.f);
			const FVector Offset(Random.FRandRange(-55.f, 55.f) * (1.f - Layer * 0.3f), Random.FRandRange(-25.f, 25.f), 10.f + Layer * 17.f);
			Builder.AddBlob(Bone, Spot + Offset, FVector(10.f, 8.f, 9.f), 1, 0.12f, 3.f, -0.3f);
		}
	}
	for (int32 Banner = 0; Banner < 4; ++Banner)
	{
		const float Side = (Banner % 2 == 0) ? -1.f : 1.f;
		const float X = BarrowInnerX - 300.f - (Banner / 2) * 650.f;
		AddBanner(Builder, FVector(X, Side * (BarrowHalfWidth - 52.f), 400.f), Side > 0.f ? -90.f : 90.f, 230.f, TEXT("Cloth_Rough:Crimson"), true);
	}
	Spawn(Builder, TEXT("Barrow"));

	// Burial mounds outside, grassed over, one with a standing stone.
	FShadowGodsMeshBuilder Mounds(5100);
	int32 Index = 0;
	for (const FShadowGodsSliceArtLayout::FPlacement& Mound : Layout.Mounds)
	{
		Mounds.AddBlob(Grass, Mound.Location, FVector(Mound.Size, Mound.Size, Mound.Height), 3, 0.08f, 1.6f, -1.f, true);
		if (Index++ % 2 == 0)
		{
			Mounds.AddRoughBox(Rock, Mound.Location + FVector(0.f, 0.f, Mound.Height - 70.f + 95.f), FVector(22.f, 38.f, 95.f), 5.f);
		}
	}
	Spawn(Mounds, TEXT("Mounds"));
}

// --- the sky -----------------------------------------------------------------------------------

void FShadowGodsSliceArt::BuildSky()
{
	// The eclipse: a black disc and its burning corona.
	FShadowGodsMeshBuilder Eclipse(6000);
	Eclipse.AddBlob(TEXT("Stone_Rock:Void"), EclipseCenter, FVector(EclipseRadius), 3, 0.f, 1.f);
	const FVector ToViewer = (-EclipseCenter).GetSafeNormal();
	const FVector Right = FVector::CrossProduct(ToViewer, FVector::UpVector).GetSafeNormal();
	const FVector Up = FVector::CrossProduct(Right, ToViewer);
	for (const TPair<float, float>& Ring : { TPair<float, float>(EclipseRadius * 1.04f, 160.f), TPair<float, float>(EclipseRadius * 1.16f, 60.f) })
	{
		TArray<FVector> Points;
		TArray<float> Radii;
		for (int32 Step = 0; Step <= 64; ++Step)
		{
			const float Angle = 2.f * PI * Step / 64;
			Points.Add(EclipseCenter + ToViewer * 900.f + (Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle)) * Ring.Key);
			Radii.Add(Ring.Value * (1.f + 0.35f * FMath::Sin(Angle * 5.f + 1.3f)));
		}
		Eclipse.AddTube(TEXT("Glow_Corona"), Points, Radii, 6, false);
	}
	Spawn(Eclipse, TEXT("Eclipse"), false, false);

	// Mountains ring the Vale beyond the cliffs.
	FShadowGodsMeshBuilder Mountains(6100);
	FRandomStream& Random = Mountains.GetRandom();
	for (int32 Peak = 0; Peak < 22; ++Peak)
	{
		const float Angle = 2.f * PI * Peak / 22 + Random.FRandRange(-0.08f, 0.08f);
		const float Distance = Random.FRandRange(24000.f, 34000.f);
		const FVector Radii(Random.FRandRange(6000.f, 9500.f), Random.FRandRange(6000.f, 9500.f), Random.FRandRange(3500.f, 9000.f));
		Mountains.AddBlob(TEXT("Stone_Rock:Void"), FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, -Radii.Z * 0.2f), Radii, 4, 0.45f, 2.3f, -0.3f, true);
	}
	Spawn(Mountains, TEXT("Mountains"), false, false);
}
