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
		MudWeight = FMath::Max(MudWeight, 0.6f * Smooth(0.2f, 0.6f, Broad) * (1.f - Smooth(1600.f, 2600.f, Radius)));

		float Cobble = 1.f - Smooth(650.f, 1000.f, Radius + Fine * 140.f);
		Cobble = FMath::Max(Cobble, (1.f - Smooth(120.f, 230.f, Road + Fine * 40.f)) * (1.f - Smooth(1300.f, 1900.f, Radius)));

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
	const float H = HouseWallHeight;
	const float Plinth = 70.f;

	Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, Plinth * 0.5f), FVector(L + 12.f, W + 12.f, Plinth * 0.5f), 3.f);
	Builder.AddBox(Plaster, FVector(0.f, 0.f, (Plinth + H) * 0.5f), FVector(L, W, (H - Plinth) * 0.5f));

	// Timber frame: corner posts, sill / middle rail / top plate, studs and braces.
	const float Proud = 4.f;
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			Builder.AddBeam(DarkPlanks, FVector(SX * (L + Proud), SY * (W + Proud), Plinth), FVector(SX * (L + Proud), SY * (W + Proud), H + 6.f), 18.f);
		}
	}
	const float Rails[] = { Plinth + 6.f, 215.f, H - 6.f };
	for (float Z : Rails)
	{
		Builder.AddBeam(DarkPlanks, FVector(-L - Proud, W + Proud, Z), FVector(L + Proud, W + Proud, Z), 14.f);
		Builder.AddBeam(DarkPlanks, FVector(-L - Proud, -W - Proud, Z), FVector(L + Proud, -W - Proud, Z), 14.f);
		Builder.AddBeam(DarkPlanks, FVector(L + Proud, -W - Proud, Z), FVector(L + Proud, W + Proud, Z), 14.f);
		Builder.AddBeam(DarkPlanks, FVector(-L - Proud, -W - Proud, Z), FVector(-L - Proud, W + Proud, Z), 14.f);
	}

	// The door faces the square.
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
		// Braces in the end bays.
		Builder.AddBeam(DarkPlanks, FVector(-L, Y, Plinth + 10.f), FVector(-L + 125.f, Y, 205.f), 10.f);
		Builder.AddBeam(DarkPlanks, FVector(L, Y, Plinth + 10.f), FVector(L - 125.f, Y, 205.f), 10.f);
		Builder.AddBeam(DarkPlanks, FVector(-L, Y, 225.f), FVector(-L + 125.f, Y, H - 10.f), 10.f);
		Builder.AddBeam(DarkPlanks, FVector(L, Y, 225.f), FVector(L - 125.f, Y, H - 10.f), 10.f);

		// Windows between the studs; some lit from within.
		for (float X : { -202.f, 202.f })
		{
			const FVector Center(X, Y + SY * 2.f, 268.f);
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
	for (float SX : { -1.f, 1.f })
	{
		const FVector Center(SX * (L + Proud + 2.f), 0.f, 268.f);
		Builder.AddBox(Random.FRand() < 0.5f ? FName(TEXT("Glow_Candle")) : FName(TEXT("Stone_Rock:Void")), Center - FVector(SX * 4.f, 0.f, 0.f), FVector(3.f, 32.f, 30.f));
		Builder.AddBeam(DarkPlanks, Center + FVector(0.f, -36.f, -34.f), Center + FVector(0.f, 36.f, -34.f), 10.f);
		Builder.AddBeam(DarkPlanks, Center + FVector(0.f, -36.f, 34.f), Center + FVector(0.f, 36.f, 34.f), 10.f);
	}

	// Roof, ridge and chimney.
	const bool bThatch = Index % 3 == 1;
	const float RoofHeight = bThatch ? 290.f : 250.f;
	Builder.AddGableRoof(bThatch ? Thatch : Slate, Plaster, FVector(0.f, 0.f, H), L * 2.f + 10.f, W * 2.f + 10.f, RoofHeight, bThatch ? 60.f : 45.f, bThatch ? 32.f : 14.f);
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

	// Lantern posts around the square.
	{
		FShadowGodsMeshBuilder Builder(1500);
		const FVector2D Spots[] = { FVector2D(620.f, 560.f), FVector2D(-600.f, 620.f), FVector2D(640.f, -600.f), FVector2D(-560.f, -640.f) };
		for (const FVector2D& Spot2D : Spots)
		{
			const FVector Base(Spot2D, 0.f);
			const FVector Arm = FVector(-Spot2D.GetSafeNormal(), 0.f) * 45.f;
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
