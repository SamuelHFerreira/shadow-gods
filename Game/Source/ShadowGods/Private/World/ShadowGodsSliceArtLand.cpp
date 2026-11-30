#include "World/ShadowGodsSliceArt.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/StaticMesh.h"
#include "ShadowGods.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"

// The land: the Vale's floor and hills, its wooded sides at the boundary, the mountains beyond,
// and the sky (the eclipse, Corvane Keep on the northern skyline).

using namespace ShadowGodsSliceLayout;
using namespace ShadowGodsSliceArtPrivate;

namespace ShadowGodsSliceArtLand
{
	/**
	 * The far landscape is lit by the sun alone (lighting channel 1; see
	 * UShadowGodsSliceWorldSubsystem::BuildLighting): the fill lights that keep the town's shaded
	 * walls from going black would flatten the ridges into one pale wall.
	 */
	void LightBySunOnly(AActor* Actor)
	{
		if (UPrimitiveComponent* Mesh = Actor ? Cast<UPrimitiveComponent>(Actor->GetRootComponent()) : nullptr)
		{
			Mesh->SetLightingChannels(false, true, false);
		}
	}

	/**
	 * With the generated horizon: the rim between the Vale's sides (the square boundary) and the
	 * horizon's inner edge (a circle HorizonInnerRadius out, pinned at HorizonInnerHeight). It runs
	 * from the Vale's own ground at the boundary to that edge height along every ray, with rolling
	 * wooded hills between, kept low towards Corvane Keep (north) and over the western road. Beyond
	 * the edge it tucks under the horizon's first slopes, so no gap ever shows the sky.
	 */
	float GetRimHeight(const FVector2D& P)
	{
		const float E = GroundHalfExtent;
		const float C = static_cast<float>(FMath::Max(FMath::Abs(P.X), FMath::Abs(P.Y)));
		if (C <= E)
		{
			// On the boundary itself the rim sits a little lower than the Vale's finer grid, so the
			// Vale's edge always overlaps it and the T-junctions never open onto the sky.
			return GetGroundHeight(P) - (C > E - 1.f ? 60.f : 0.f);
		}
		const float R = static_cast<float>(P.Size());
		const float Greyspire = GetGreyspireHeight(P);
		if (R >= HorizonInnerRadius)
		{
			return FMath::Max(Greyspire, HorizonInnerHeight - 400.f - (R - HorizonInnerRadius) * 0.3f);
		}
		const float S = FMath::Clamp((C - E) / (C / R * HorizonInnerRadius - E), 0.f, 1.f);
		const float T = FMath::SmoothStep(0.f, 1.f, S);
		const float EdgeHeight = GetGroundHeight(P * (E / C));
		const float Bearing = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(P.Y), static_cast<float>(P.X)));
		const float North = 1.f - FMath::SmoothStep(7.f, 22.f, FMath::Abs(Bearing - 4.f));
		const float West = 1.f - FMath::SmoothStep(5.f, 15.f, FMath::Abs(Bearing + 90.f));
		const float Hills = (FMath::PerlinNoise2D(P / 26000.f + FVector2D(2.3f, 5.1f)) * 0.5f + 0.5f) * 5200.f
			+ FMath::PerlinNoise2D(P / 7000.f + FVector2D(9.2f, 1.4f)) * 1100.f;
		const float Lump = FMath::Sin(PI * S) * (1.f - 0.8f * FMath::Max(North, West));
		return FMath::Max(Greyspire, FMath::Lerp(EdgeHeight, HorizonInnerHeight, T) + Hills * Lump);
	}

	/**
	 * M_SG_Terrain weights on the rim (the Vale's own material, so there is no seam at the
	 * boundary): forest floor in stands with glades, bare rock on the steeper slopes, and wholly
	 * wooded towards the horizon's edge, where the horizon's own forest takes over.
	 */
	FColor RimTerrainWeights(const FVector2D& P)
	{
		const float Step = 600.f;
		const float SlopeX = GetRimHeight(P + FVector2D(Step, 0.f)) - GetRimHeight(P - FVector2D(Step, 0.f));
		const float SlopeY = GetRimHeight(P + FVector2D(0.f, Step)) - GetRimHeight(P - FVector2D(0.f, Step));
		const float Slope = FMath::Sqrt(SlopeX * SlopeX + SlopeY * SlopeY) / (2.f * Step);
		const float Fine = FMath::PerlinNoise2D(P * 0.0009f + FVector2D(4.1f, 0.7f));
		const float BareRock = Smooth(0.6f, 1.1f, Slope + Fine * 0.15f);
		const float Glades = FMath::PerlinNoise2D(P * 0.00011f + FVector2D(1.9f, 6.3f));
		const float Edge = Smooth(HorizonInnerRadius * 0.6f, HorizonInnerRadius * 0.95f, static_cast<float>(P.Size()));
		const float Forest = FMath::Max(Smooth(-0.45f, 0.05f, Glades + Fine * 0.2f), Edge) * (1.f - BareRock * 0.7f);
		return FColor(0, 0, ToByte(BareRock), ToByte(Forest));
	}

	/**
	 * How far (degrees) a point outside the Vale lies from the bearing of Corvane Keep's spur, seen
	 * from Millhaven; south of the town it counts as far off. With the generated horizon the keep
	 * stands low on the skyline, so the forest leaves a ride open along that line.
	 */
	float KeepSightOffset(const FVector2D& P)
	{
		if (P.X <= 0.f)
		{
			return 180.f;
		}
		const float Keep = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(CorvaneSpurSummit.Y), static_cast<float>(CorvaneSpurSummit.X)));
		const float Bearing = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(P.Y), static_cast<float>(P.X)));
		return FMath::Abs(FMath::FindDeltaAngleDegrees(Bearing, Keep));
	}

	/** Vertex colour = layer weights for M_SG_Terrain: base autumn grass, R mud, G cobbles, B scorched earth, A forest floor. */
	FColor TerrainWeights(const FVector2D& P, const FShadowGodsSliceArtLayout& Layout)
	{
		const float Broad = FMath::PerlinNoise2D(P * 0.0011f);
		const float Fine = FMath::PerlinNoise2D(P * 0.0047f + FVector2D(31.7f, 7.1f));

		// Greyspire: Galeport's summit paved, bare rock down the cliffs and the crag, scree and
		// forest floor on the gentler skirts.
		const float Greyspire = GetGreyspireHeight(P);
		if (Greyspire > GetValeGroundHeight(P) + 5.f)
		{
			const FVector2D Local = GaleportLocal(P);
			const float Edge = GaleportEdgeRadius(FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Local.Y), static_cast<float>(Local.X))));
			if (Local.Size() < Edge - GaleportRimInset + 40.f && Greyspire < GaleportHeight + 30.f)
			{
				return FColor(ToByte(0.25f * Smooth(0.2f, 0.7f, Fine + Broad * 0.5f)), 255, 0, 0);
			}
			const float Step = 250.f;
			const float SlopeX = GetGroundHeight(P + FVector2D(Step, 0.f)) - GetGroundHeight(P - FVector2D(Step, 0.f));
			const float SlopeY = GetGroundHeight(P + FVector2D(0.f, Step)) - GetGroundHeight(P - FVector2D(0.f, Step));
			const float Slope = FMath::Sqrt(SlopeX * SlopeX + SlopeY * SlopeY) / (2.f * Step);
			const float Bare = FMath::Max(Smooth(0.35f, 0.9f, Slope + Fine * 0.15f), Smooth(GaleportHeight * 0.55f, GaleportHeight * 0.8f, Greyspire));
			const float Floor = (1.f - Bare) * Smooth(-0.2f, 0.4f, Broad + Fine * 0.3f);
			return FColor(ToByte((1.f - Bare) * 0.25f), 0, ToByte(Bare), ToByte(Floor * 0.8f));
		}
		const float Radius = static_cast<float>(P.Size());
		const float Height = GetGroundHeight(P);
		const float Rim = RimDistance(P);

		// Dirt roads out of the gates; trodden ground round the town wall and in the farmyards.
		const float Road = FMath::Min(DistanceToSegment(P, RoadWestEnd, RoadEastEnd), DistanceToSegment(P, RoadSouthEnd, RoadNorthEnd));
		float MudWeight = 1.f - Smooth(RoadHalfWidth * 0.55f, RoadHalfWidth * 1.5f, Road + Fine * 90.f);
		MudWeight = FMath::Max(MudWeight, 0.55f * Smooth(0.15f, 0.6f, Broad) * (1.f - Smooth(CityWallRadius + 800.f, CityWallRadius + 2600.f, Radius)));
		for (const FShadowGodsSliceArtLayout::FBuilding& Building : Layout.Buildings)
		{
			if (Building.Style == FShadowGodsSliceArtLayout::EBuildingStyle::Farm)
			{
				MudWeight = FMath::Max(MudWeight, 0.7f * (1.f - Smooth(900.f, 1900.f, static_cast<float>(FVector2D::Distance(P, FVector2D(Building.Location))) + Fine * 300.f)));
			}
		}
		// Fields: ploughed strips between strips of stubble, hedged round.
		float Stubble = 0.f;
		for (const FShadowGodsSliceArtLayout::FPlacement& Field : Layout.Fields)
		{
			const FVector2D Local = (P - FVector2D(Field.Location)).GetRotated(-Field.Rotation.Yaw);
			const float Edge = FMath::Max(FMath::Abs(static_cast<float>(Local.X)) - Field.Height, FMath::Abs(static_cast<float>(Local.Y)) - Field.Size);
			const float Inside = 1.f - Smooth(-150.f, 0.f, Edge);
			if (Inside > 0.f)
			{
				const float Strip = FMath::Frac(static_cast<float>(Local.Y) / 760.f);
				const bool bPloughed = Strip < 0.5f;
				MudWeight = FMath::Max(MudWeight, Inside * (bPloughed ? 0.88f : 0.18f));
				Stubble = FMath::Max(Stubble, Inside * (bPloughed ? 0.f : 0.35f));
			}
		}

		// Cobbles: everything inside the town wall (the houses stand on it), and the paved approaches to the gates.
		float CobbleWeight = 1.f - Smooth(CityWallApothem - 260.f, CityWallApothem + 60.f, Radius + Fine * 60.f);
		CobbleWeight = FMath::Max(CobbleWeight, (1.f - Smooth(RoadHalfWidth * 0.9f, RoadHalfWidth * 1.5f, Road + Fine * 40.f)) * (1.f - Smooth(CityWallRadius + 1500.f, CityWallRadius + 2400.f, Radius)));
		// Puddled mud in the lanes, here and there.
		MudWeight = FMath::Max(MudWeight * (1.f - CobbleWeight * 0.85f), CobbleWeight * 0.4f * Smooth(0.3f, 0.6f, Fine + Broad * 0.4f));

		// Scorched: the Sunken Field, the barrow's ground, the cult's tower; bare ash and rock on the heights beyond the Vale.
		const FVector2D FieldUnit = (P - SunkenFieldCenter) / SunkenFieldRadii;
		float Scorched = 1.f - Smooth(0.75f, 1.15f, static_cast<float>(FieldUnit.Size()) + Broad * 0.18f);
		if (P.X < BarrowNorthX + 1500.f)
		{
			Scorched = FMath::Max(Scorched, 0.65f * Smooth(-0.1f, 0.4f, Broad + Fine * 0.3f) * (1.f - Smooth(BarrowHalfWidth + 2500.f, BarrowHalfWidth + 5000.f, FMath::Abs(static_cast<float>(P.Y)))));
		}
		const float Tower = static_cast<float>(FVector2D::Distance(P, FVector2D(TowerPlatformCenter.X, TowerPlatformCenter.Y)));
		Scorched = FMath::Max(Scorched, 0.7f * (1.f - Smooth(800.f, 1300.f, Tower + Broad * 200.f)));
		Scorched = FMath::Max(Scorched, Smooth(16000.f, 30000.f, Height + Broad * 5000.f));
		if (Rim > GroundHalfExtent)
		{
			// Bare rock on the mountains' steep flanks.
			const float Step = 500.f;
			const float SlopeX = GetGroundHeight(P + FVector2D(Step, 0.f)) - GetGroundHeight(P - FVector2D(Step, 0.f));
			const float SlopeY = GetGroundHeight(P + FVector2D(0.f, Step)) - GetGroundHeight(P - FVector2D(0.f, Step));
			const float Slope = FMath::Sqrt(SlopeX * SlopeX + SlopeY * SlopeY) / (2.f * Step);
			Scorched = FMath::Max(Scorched, Smooth(0.3f, 0.75f, Slope + Fine * 0.1f));
		}
		Scorched = FMath::Max(Scorched, Stubble);

		// Forest floor: Thornhollow, the Vale's wooded sides, the lower mountain slopes.
		float Forest = Smooth(ForestStartY - 600.f, ForestStartY + 400.f, static_cast<float>(P.Y) + Broad * 250.f) * (1.f - Smooth(ForestHalfWidth - 300.f, ForestHalfWidth + 400.f, FMath::Abs(static_cast<float>(P.X)) + Fine * 150.f));
		Forest = FMath::Max(Forest, Smooth(GroundHalfExtent * 0.78f, GroundHalfExtent * 0.98f, Rim + Broad * 1500.f) * (1.f - Scorched));
		// Open country isn't one colour: patches of bracken and darker earth, a little mud in the hollows.
		const float Open = 1.f - GetLevelGround(P);
		const float Patches = FMath::PerlinNoise2D(P * 0.00045f + FVector2D(4.4f, 9.9f));
		Forest = FMath::Max(Forest, Open * 0.6f * Smooth(0.05f, 0.45f, Patches + Fine * 0.25f));
		MudWeight = FMath::Max(MudWeight, Open * 0.35f * Smooth(0.25f, 0.6f, -Patches + Fine * 0.3f));
		Forest *= 1.f - MudWeight * 0.85f;
		Forest *= 1.f - CobbleWeight;
		Scorched *= 1.f - MudWeight * 0.6f;
		return FColor(ToByte(MudWeight), ToByte(CobbleWeight), ToByte(Scorched), ToByte(Forest));
	}
}

using namespace ShadowGodsSliceArtLand;

void FShadowGodsSliceArt::BuildTerrain()
{
	const FShadowGodsSliceArtLayout& LayoutRef = Layout;
	auto Weights = [&LayoutRef](const FVector2D& P) { return TerrainWeights(P, LayoutRef); };

	// The Vale: chunks of 60 m (each culls on its own), finer in the town where the streets' edges show.
	const float E = GroundHalfExtent;
	const float Chunk = 6000.f;
	for (float X0 = -E; X0 < E - 1.f; X0 += Chunk)
	{
		for (float Y0 = -E; Y0 < E - 1.f; Y0 += Chunk)
		{
			const bool bTown = FMath::Max(FMath::Abs(X0 + Chunk * 0.5f), FMath::Abs(Y0 + Chunk * 0.5f)) < 9000.f;
			// Greyspire's cliffs and the rim of its summit need finer cells than rolling fields.
			const float FromGreyspire = static_cast<float>(FVector2D::Distance(FVector2D(X0, Y0) + FVector2D(Chunk * 0.5f), GreyspireCenter));
			const bool bRim = FMath::Abs(FromGreyspire - GaleportPlateauRadius) < Chunk * 0.75f + 600.f;
			const bool bMountain = FromGreyspire < GreyspireFootRadius + Chunk * 0.75f;
			const int32 Cells = bRim ? 90 : (bTown || bMountain ? 60 : 30);
			FShadowGodsMeshBuilder Builder(11);
			Builder.AddGrid(Terrain, FVector2D(X0, Y0), FVector2D(X0 + Chunk, Y0 + Chunk), Cells, Cells, [](const FVector2D& Point) { return GetGroundHeight(Point); }, Weights);
			Spawn(Builder, TEXT("Terrain"), false, !bTown);
		}
	}

	if (bHorizon)
	{
		// The rim from the Vale's sides to the generated horizon's inner edge, in the Vale's own
		// material (no seam at the boundary), wooded where it meets the horizon's forest.
		const float Outer = HorizonInnerRadius + 15000.f;
		const FBox2D Hole(FVector2D(-E), FVector2D(E));
		FShadowGodsMeshBuilder Builder(12);
		Builder.AddGrid(Terrain, FVector2D(-Outer), FVector2D(Outer), 275, 275, [](const FVector2D& Point) { return GetRimHeight(Point); },
			[](const FVector2D& Point) { return RimTerrainWeights(Point); }, &Hole);
		LightBySunOnly(Spawn(Builder, TEXT("Rim"), false, true));
		BuildHorizon();
		return;
	}

	// Beyond the boundary: the Vale's sides and foothills, then the mountains, each ring coarser.
	// A ring leaves out the cells a finer ring covers and sinks its vertices there, so no seam
	// between rings ever shows the sky.
	{
		const float Outer = 81000.f;
		const FBox2D Hole(FVector2D(-E), FVector2D(E));
		FShadowGodsMeshBuilder Builder(12);
		Builder.AddGrid(Terrain, FVector2D(-Outer), FVector2D(Outer), 270, 270, [E](const FVector2D& Point)
		{
			const bool bInside = FMath::Abs(Point.X) < E - 1.f && FMath::Abs(Point.Y) < E - 1.f;
			return GetGroundHeight(Point) - (bInside ? 300.f : 0.f);
		}, Weights, &Hole);
		LightBySunOnly(Spawn(Builder, TEXT("Foothills"), false, true));
	}
	{
		const float Inner = 81000.f;
		const float Outer = 270000.f;
		const FBox2D Hole(FVector2D(-Inner), FVector2D(Inner));
		FShadowGodsMeshBuilder Builder(13);
		Builder.AddGrid(Terrain, FVector2D(-Outer), FVector2D(Outer), 240, 240, [Inner](const FVector2D& Point)
		{
			const bool bInside = FMath::Abs(Point.X) < Inner - 1.f && FMath::Abs(Point.Y) < Inner - 1.f;
			return GetGroundHeight(Point) - (bInside ? 1500.f : 0.f);
		}, Weights, &Hole);
		LightBySunOnly(Spawn(Builder, TEXT("Mountains"), false, false));
	}
}

void FShadowGodsSliceArt::BuildHorizon()
{
	// SGDE's panorama: one Nanite mesh per band sector, in world space (placed at the origin), lit
	// by the sun alone like the far landscape it replaces. The near bands cast shadows.
	const TCHAR* const Bands[] = { TEXT("Foothills"), TEXT("FrontRange"), TEXT("HighRange"), TEXT("Skyline") };
	int32 Count = 0;
	int32 Band = 0;
	for (const TCHAR* BandName : Bands)
	{
		for (int32 Sector = 0; Sector < 64; ++Sector)
		{
			const FString Name = FString::Printf(TEXT("SM_Horizon_Vale_%s_%02d"), BandName, Sector);
			UStaticMesh* Mesh = Art.GetStaticMesh(FString::Printf(TEXT("%s/Meshes/Landscape/%s.%s"), UShadowGodsArtSubsystem::MountRoot, *Name, *Name));
			if (!Mesh)
			{
				break;
			}
			LightBySunOnly(SpawnStaticMesh(Mesh, TEXT("Horizon"), FVector::ZeroVector, Band < 2));
			++Count;
		}
		++Band;
	}
	// The Greyspire's sister stacks, standing on the rim: their meshes sit at z = 0, lift them onto it.
	for (int32 Stack = 0; Stack < 16; ++Stack)
	{
		const FString Name = FString::Printf(TEXT("SM_Horizon_Vale_GreyspireSisters_%02d"), Stack);
		UStaticMesh* Mesh = Art.GetStaticMesh(FString::Printf(TEXT("%s/Meshes/Landscape/%s.%s"), UShadowGodsArtSubsystem::MountRoot, *Name, *Name));
		if (!Mesh)
		{
			break;
		}
		const FVector Center = Mesh->GetBoundingBox().GetCenter();
		LightBySunOnly(SpawnStaticMesh(Mesh, TEXT("GreyspireSister"), FVector(0.f, 0.f, GetRimHeight(FVector2D(Center.X, Center.Y)) - 200.f), true));
		++Count;
	}
	UE_LOG(LogShadowGods, Display, TEXT("Art: generated horizon found; %d meshes replace the far rings."), Count);
}

float FShadowGodsSliceArt::GetArtGroundHeight(const FVector2D& Point) const
{
	return bHorizon ? GetRimHeight(Point) : GetGroundHeight(Point);
}

void FShadowGodsSliceArt::AddPine(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Height, float Radius)
{
	Builder.AddCylinder(Bark, Base - FVector(0.f, 0.f, 40.f), Radius * 0.09f + 6.f, 4.f, Height * 0.45f + 40.f, 5, false, false);
	for (int32 Tier = 0; Tier < 3; ++Tier)
	{
		const float Alpha = Tier / 3.f;
		const FVector TierBase = Base + FVector(0.f, 0.f, Height * (0.18f + 0.27f * Alpha));
		Builder.AddCone(TEXT("Foliage_Dark:Dark"), TierBase, TierBase + FVector(0.f, 0.f, Height * (0.55f - 0.1f * Alpha)), Radius * (1.f - 0.25f * Alpha), 7);
	}
}

void FShadowGodsSliceArt::BuildBoundary()
{
	// The Vale's sides at the boundary: rock outcrops straddling it, and a dark pine forest
	// climbing the slopes beyond it into the foothills (cheap trees, batched by area). Inside the
	// boundary the slope keeps its copses (with collision, from the blockout); nothing here can be
	// reached, so none of it needs collision.
	const float E = GroundHalfExtent;
	FRandomStream Random(300);

	// Rock outcrops along the boundary line; a rockfall closes the western road's pass.
	{
		FShadowGodsMeshBuilder Builder(301);
		for (int32 Side = 0; Side < 4; ++Side)
		{
			for (float Along = -E; Along < E; Along += Random.FRandRange(900.f, 1700.f))
			{
				const float Depth = Random.FRandRange(-150.f, 700.f);
				const FVector2D Spot = Side == 0 ? FVector2D(E + Depth, Along) : Side == 1 ? FVector2D(-E - Depth, Along) : Side == 2 ? FVector2D(Along, E + Depth) : FVector2D(Along, -E - Depth);
				const FVector Size(Random.FRandRange(300.f, 650.f), Random.FRandRange(300.f, 650.f), Random.FRandRange(260.f, 720.f));
				Builder.AddBlob(TEXT("Stone_Rock:Dark"), FVector(Spot, GetArtGroundHeight(Spot) + Size.Z * 0.15f), Size, 2, 0.42f, 2.2f, -0.5f, true);
			}
		}
		for (int32 Boulder = 0; Boulder < 7; ++Boulder)
		{
			const FVector2D Spot(Random.FRandRange(-650.f, 650.f), -E - Random.FRandRange(-100.f, 900.f));
			const FVector Size(Random.FRandRange(220.f, 420.f), Random.FRandRange(220.f, 420.f), Random.FRandRange(180.f, 360.f));
			Builder.AddBlob(TEXT("Stone_Rock:Dark"), FVector(Spot, GetArtGroundHeight(Spot) + Size.Z * 0.3f), Size, 2, 0.38f, 2.4f, -0.5f, true);
		}
		LightBySunOnly(Spawn(Builder, TEXT("Outcrops")));
	}

	// The pine forest beyond, in stands: thick along the boundary, patchier up the foothills,
	// with clearings between.
	TMap<FIntPoint, FShadowGodsMeshBuilder> Batches;
	for (int32 Stand = 0; Stand < 1800; ++Stand)
	{
		const int32 Side = Stand % 4;
		const float Along = Random.FRandRange(-E - 30000.f, E + 30000.f);
		const float Depth = 400.f + FMath::Pow(Random.FRand(), 1.9f) * 32000.f;
		const FVector2D Center = Side == 0 ? FVector2D(E + Depth, Along) : Side == 1 ? FVector2D(-E - Depth, Along) : Side == 2 ? FVector2D(Along, E + Depth) : FVector2D(Along, -E - Depth);
		const float Scale = 1.f + Depth / 26000.f;
		const float Spread = Random.FRandRange(900.f, 2400.f) * Scale;
		const int32 Count = Random.RandRange(7, 16);
		for (int32 Tree = 0; Tree < Count; ++Tree)
		{
			const FVector2D Spot = Center + FVector2D(Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f)) * Spread;
			if (RimDistance(Spot) < E + 150.f || (Spot.Y < -E && FMath::Abs(Spot.X) < 900.f && Spot.Y > -E - 4000.f))
			{
				continue; // inside, or on the western road's pass
			}
			const float Ground = GetArtGroundHeight(Spot);
			if (Ground > 21000.f)
			{
				continue; // the bare heights
			}
			const float Sight = bHorizon ? KeepSightOffset(Spot) : 180.f;
			if (Sight < 5.f)
			{
				continue; // the ride left open towards Corvane Keep
			}
			const FIntPoint Cell(FMath::FloorToInt(Spot.X / 15000.f), FMath::FloorToInt(Spot.Y / 15000.f));
			FShadowGodsMeshBuilder* Batch = Batches.Find(Cell);
			if (!Batch)
			{
				Batch = &Batches.Add(Cell, FShadowGodsMeshBuilder(400 + Stand));
			}
			const float Lower = Sight < 9.f ? 0.6f : 1.f;
			AddPine(*Batch, FVector(Spot, Ground - 30.f), Random.FRandRange(900.f, 1800.f) * Scale * Lower, Random.FRandRange(230.f, 360.f) * Scale);
		}
	}
	if (bHorizon)
	{
		// With the generated horizon the rim runs on to the horizon's wooded foothills 1.5 km out:
		// wood it too, in larger stands of bigger trees where its ground is forest floor (glades
		// stay open), clear of the western road and of the ride towards Corvane Keep.
		for (int32 Stand = 0; Stand < 1100; ++Stand)
		{
			const float Angle = Random.FRandRange(-PI, PI);
			const float Distance = FMath::Lerp(E + 30000.f, HorizonInnerRadius + 4000.f, FMath::Sqrt(Random.FRand()));
			const FVector2D Center = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Distance;
			const float Scale = FMath::Lerp(1.6f, 2.4f, FMath::Clamp((Distance - E) / (HorizonInnerRadius - E), 0.f, 1.f));
			const float Spread = Random.FRandRange(1800.f, 3600.f) * Scale;
			const int32 Count = Random.RandRange(8, 16);
			for (int32 Tree = 0; Tree < Count; ++Tree)
			{
				const FVector2D Spot = Center + FVector2D(Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f)) * Spread;
				const float Height = Random.FRandRange(900.f, 1800.f) * Scale;
				const float Radius = Random.FRandRange(230.f, 360.f) * Scale;
				const float Bearing = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Spot.Y), static_cast<float>(Spot.X)));
				if (RimDistance(Spot) < E + 30000.f || KeepSightOffset(Spot) < 5.f || FMath::Abs(Bearing + 90.f) < 4.f
					|| RimTerrainWeights(Spot).A < 150)
				{
					continue; // the near band (above), the ride, the western road, a glade or bare rock
				}
				const FIntPoint Cell(FMath::FloorToInt(Spot.X / 15000.f), FMath::FloorToInt(Spot.Y / 15000.f));
				FShadowGodsMeshBuilder* Batch = Batches.Find(Cell);
				if (!Batch)
				{
					Batch = &Batches.Add(Cell, FShadowGodsMeshBuilder(2400 + Stand));
				}
				AddPine(*Batch, FVector(Spot, GetRimHeight(Spot) - 40.f), Height * (KeepSightOffset(Spot) < 9.f ? 0.6f : 1.f), Radius);
			}
		}
	}
	for (const TPair<FIntPoint, FShadowGodsMeshBuilder>& Batch : Batches)
	{
		LightBySunOnly(Spawn(Batch.Value, TEXT("FarPines"), false, false));
	}

	// Scrub across the open country inside the Vale: bracken and gorse, the odd stone, thicker in
	// the hollows (walk-through; nothing here is big enough to need collision).
	FShadowGodsMeshBuilder Scrub(350);
	for (int32 Bush = 0; Bush < 1400; ++Bush)
	{
		const FVector2D Spot(Random.FRandRange(-E + 400.f, E - 400.f), Random.FRandRange(-E + 400.f, E - 400.f));
		if (GetLevelGround(Spot) > 0.25f || (Spot.Y > ForestStartY - 500.f && FMath::Abs(Spot.X) < ForestHalfWidth))
		{
			continue;
		}
		bool bClear = true;
		for (const FShadowGodsSliceArtLayout::FPlacement& Field : Layout.Fields)
		{
			const FVector2D Local = (Spot - FVector2D(Field.Location)).GetRotated(-Field.Rotation.Yaw);
			bClear &= FMath::Abs(Local.X) > Field.Height + 200.f || FMath::Abs(Local.Y) > Field.Size + 200.f;
		}
		if (!bClear)
		{
			continue;
		}
		const FVector Base(Spot, GetGroundHeight(Spot));
		if (Bush % 7 == 0)
		{
			const float Size = Random.FRandRange(25.f, 55.f);
			Scrub.AddBlob(TEXT("Stone_Rock:Moss"), Base + FVector(0.f, 0.f, Size * 0.15f), FVector(Size * 1.3f, Size, Size * 0.7f), 1, 0.3f, 2.f, -0.5f);
		}
		else
		{
			const float Size = Random.FRandRange(60.f, 130.f);
			const FName Leafage = Bush % 3 == 0 ? Needles : (Bush % 3 == 1 ? FName(TEXT("Foliage_Autumn:Dark")) : Leaves);
			Scrub.AddBlob(Leafage, Base + FVector(0.f, 0.f, Size * 0.25f), FVector(Size * 1.3f, Size * 1.2f, Size * 0.65f), 1, 0.45f, 3.f, -0.4f);
		}
	}
	Spawn(Scrub, TEXT("Scrub"), false, true, FVector::ZeroVector, 20000.f);
}

void FShadowGodsSliceArt::AddCorvaneKeep(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Spread, bool bButte)
{
	// King Eric's seat, seen across the mountains: curtain walls stepping up a rock spur, a crowd
	// of towers round a great keep, lit windows and a beacon. Built large and simple: it is only
	// ever a silhouette. On its own butte (the blockout horizon) it is a compact massing a
	// kilometre and a half out. On the generated horizon's spur, about 5.7 km out, the plan spreads
	// (a complex about 350 m across), the keep is about 55 m with its roof to about 95 m, towers
	// 30-45 m, and the lowest wall drops deep as a retaining wall round the summit; BuildSky draws
	// all of it up half as tall again.
	using namespace ShadowGodsCastleArt;
	FRandomStream& Random = Builder.GetRandom();
	const float Stout = FMath::Sqrt(Spread);  // towers and windows a little stouter, to read far off
	if (bButte)
	{
		// A jagged butte, its foot deep in the mountain so it never shows an underside.
		Builder.AddCylinder(TEXT("Stone_Rock:Dark"), Base - FVector(0.f, 0.f, 24000.f), 20000.f, 7400.f, 24600.f, 16, false, true, 1400.f, 9);
	}
	const FVector Top = Base + FVector(0.f, 0.f, bButte ? 2600.f : 0.f);
	// Terraced walls.
	for (int32 Ring = 0; Ring < 3; ++Ring)
	{
		const float Half = (5200.f - Ring * 1500.f) * Spread;
		const float Z = Ring * 1600.f;
		const float Foundation = (!bButte && Ring == 0) ? 7000.f : 0.f;
		Builder.AddBox(Stone, Top + FVector(0.f, 0.f, Z - 1200.f - Foundation * 0.5f), FVector(Half, Half * 1.15f, 1800.f + Foundation * 0.5f));
		for (int32 SX = -1; SX <= 1; SX += 2)
		{
			for (int32 SY = -1; SY <= 1; SY += 2)
			{
				const FVector Corner = Top + FVector(SX * Half, SY * Half * 1.15f, Z - 2000.f - Foundation);
				const float Tall = 3600.f + Ring * 400.f + Foundation;
				Builder.AddCylinder(Stone, Corner, 520.f * Stout, 480.f * Stout, Tall, 10, false, true);
				Builder.AddCone(Slate, Corner + FVector(0.f, 0.f, Tall), Corner + FVector(0.f, 0.f, Tall + 2600.f + Ring * 200.f), 600.f * Stout, 10);
				// A lit window on the side facing the Vale (south, -X).
				Builder.AddBox(CandleGlow, Corner + FVector(-500.f * Stout, 0.f, Tall - 800.f), FVector(20.f, 90.f, 160.f) * Stout);
			}
		}
	}
	// The great keep and its spires.
	const FVector Keep = Top + FVector(0.f, 0.f, 3400.f);
	const float KeepHalfHeight = bButte ? 3500.f : 2750.f;
	const FVector KeepHalf(1500.f * Stout, 1900.f * Stout, KeepHalfHeight);
	Builder.AddBox(Stone, Keep + FVector(0.f, 0.f, KeepHalfHeight), KeepHalf);
	Builder.AddCone(Slate, Keep + FVector(0.f, 0.f, KeepHalfHeight * 2.f), Keep + FVector(0.f, 0.f, KeepHalfHeight * 2.f + (bButte ? 4500.f : 4000.f)), 1700.f * Stout, 4);
	for (int32 Spire = 0; Spire < 5; ++Spire)
	{
		const FVector Spot = Keep + FVector(Random.FRandRange(-2600.f, 2600.f), Random.FRandRange(-2600.f, 2600.f), 0.f) * Spread;
		const float Height = bButte ? Random.FRandRange(6000.f, 10500.f) : Random.FRandRange(3000.f, 4500.f);
		Builder.AddCylinder(Stone, Spot, 420.f * Stout, 380.f * Stout, Height, 8, false, true);
		Builder.AddCone(Slate, Spot + FVector(0.f, 0.f, Height), Spot + FVector(0.f, 0.f, Height + (bButte ? 3600.f : 2400.f)), 480.f * Stout, 8);
		for (int32 Window = 0; Window < 3; ++Window)
		{
			Builder.AddBox(CandleGlow, Spot + FVector(-400.f * Stout, 0.f, Height * (0.45f + Window * 0.15f)), FVector(30.f, 80.f, 150.f) * Stout);
		}
	}
	for (int32 Window = 0; Window < 14; ++Window)
	{
		Builder.AddBox(CandleGlow, Keep + FVector(-KeepHalf.X - 20.f, Random.FRandRange(-0.85f, 0.85f) * KeepHalf.Y, Random.FRandRange(0.2f, 0.85f) * KeepHalfHeight * 2.f), FVector(30.f, 90.f, 170.f) * Stout);
	}
	// The beacon on the keep, answering Duskwatch's old signal fires.
	Builder.AddBlob(TEXT("Glow_Ember"), Keep + FVector(0.f, 0.f, KeepHalfHeight * 2.f + (bButte ? 4700.f : 4200.f)), FVector(500.f * Stout), 1, 0.3f, 2.f);
}

void FShadowGodsSliceArt::BuildSky()
{
	// The eclipse: a black disc and its burning corona. The sky dome draws it at infinity, behind the
	// clouds (AShadowGodsSkyDirector); this mesh is the fallback for a plugin without M_SG_SkyDome.
	if (!Art.GetMaterial(TEXT("M_SG_SkyDome")))
	{
		FShadowGodsMeshBuilder Eclipse(6000);
		Eclipse.AddBlob(Unlit, EclipseCenter, FVector(EclipseRadius), 3, 0.f, 1.f);
		const FVector ToViewer = (-EclipseCenter).GetSafeNormal();
		const FVector Right = FVector::CrossProduct(ToViewer, FVector::UpVector).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(Right, ToViewer);
		for (const TPair<float, float>& Ring : { TPair<float, float>(EclipseRadius * 1.04f, 400.f), TPair<float, float>(EclipseRadius * 1.16f, 150.f) })
		{
			TArray<FVector> Points;
			TArray<float> Radii;
			for (int32 Step = 0; Step <= 64; ++Step)
			{
				const float Angle = 2.f * PI * Step / 64;
				Points.Add(EclipseCenter + ToViewer * 2200.f + (Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle)) * Ring.Key);
				Radii.Add(Ring.Value * (1.f + 0.35f * FMath::Sin(Angle * 5.f + 1.3f)));
			}
			Eclipse.AddTube(TEXT("Glow_Corona"), Points, Radii, 6, false);
		}
		Spawn(Eclipse, TEXT("Eclipse"), false, false);
	}

	// Corvane Keep on the northern mountains (GDD/continents/continent-01-valcrest.md): with the
	// generated horizon, at true scale on its spur's summit (the horizon's ground there sits lower by
	// the Earth's curvature); otherwise on its own butte on the blockout horizon.
	FShadowGodsMeshBuilder Keep(6200);
	if (bHorizon)
	{
		// Built about its own base, then stood on the summit and drawn up half as tall again (a
		// citadel's exaggeration), so it reads above the pass behind it from Millhaven and Galeport.
		const float Drop = static_cast<float>(FVector2D(CorvaneSpurSummit).SizeSquared()) / (2.f * HorizonEarthRadius);
		AddCorvaneKeep(Keep, FVector::ZeroVector, 3.f, false);
		LightBySunOnly(Spawn(Keep, TEXT("CorvaneKeep"), false, true, CorvaneSpurSummit - FVector(0.f, 0.f, Drop), 0.f, FVector(1.f, 1.f, 1.5f)));
	}
	else
	{
		AddCorvaneKeep(Keep, FVector(CorvaneKeepCenter.X, CorvaneKeepCenter.Y, GetGroundHeight(CorvaneKeepCenter) + 6000.f));
		LightBySunOnly(Spawn(Keep, TEXT("CorvaneKeep"), false, false));
	}
}
