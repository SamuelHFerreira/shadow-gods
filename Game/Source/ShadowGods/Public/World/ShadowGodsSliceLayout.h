#pragma once

#include "CoreMinimal.h"

/**
 * The Emberfall Vale slice's layout, shared by the blockout (collision, navigation, gameplay) and
 * the art layer that dresses it. Coordinates in cm. +X is north, +Y is east; the citadel at the
 * heart of Millhaven, where the roads meet, is the origin. The layout follows
 * Game/Docs/vertical-slice-level-blockout.md: about 540 m across, the walled market town of
 * Millhaven in the middle, Player Start on the western road, Thornhollow Wood to the east,
 * Duskwatch Tower to the north, the Sunken Field and Ashgrave Barrow beneath it to the south.
 *
 * The ground is level wherever people walk - the town, the roads, the encounter grounds - and rolls
 * into low hills between them, rising into the Vale's wooded sides towards the boundary and on into
 * the mountains beyond it (GetGroundHeight). The blockout gives the hills collision; everything
 * placed off the level ground sits at GetGroundHeight.
 */
namespace ShadowGodsSliceLayout
{
	inline constexpr float GroundHalfExtent = 27000.f;
	/** Tall: the Vale's sides rise towards the boundary, so it must stand well above the ground there. */
	inline constexpr float BoundaryWallHeight = 6000.f;
	inline constexpr float BoundaryWallThickness = 200.f;

	// --- The roads: four out of the town's gates, on the axes ---------------------------------
	inline constexpr float RoadHalfWidth = 280.f;
	/** West, the road the player arrives by: it comes over the Vale's side from beyond the boundary. */
	inline const FVector2D RoadWestEnd(0.f, -GroundHalfExtent);
	/** East, through Thornhollow Wood to the Alpha's clearing. */
	inline const FVector2D RoadEastEnd(0.f, 20700.f);
	/** North, to the foot of Duskwatch's ramp. */
	inline const FVector2D RoadNorthEnd(16400.f, 0.f);
	/** South, across the Sunken Field to the barrow's door. */
	inline const FVector2D RoadSouthEnd(-16700.f, 0.f);

	// --- Millhaven's citadel ------------------------------------------------------------------
	// A sealed gothic keep inside a curtain wall, raised on a crag faced with masonry at the town's
	// heart. Its gate faces the western road the player arrives by; a grand stair runs down from the
	// terrace before the gate to the square. The crag, walls and towers are solid; the terrace and
	// the stair can be walked, nothing inside the walls can be reached.
	inline constexpr float CastleHalfSize = 1000.f;      // outer face of the curtain wall
	inline constexpr float CastleWallThickness = 140.f;
	inline constexpr float CastleWallHeight = 900.f;
	inline constexpr float CastleBatter = 45.f;          // the sloped skirt at the walls' foot
	inline constexpr float CastleTowerRadius = 240.f;    // corner towers, centred on the corners
	inline constexpr float CastleTowerHeight = 1400.f;
	inline constexpr float GateTowerOffset = 330.f;      // the gatehouse's two towers, either side of the gate
	inline constexpr float GateTowerRadius = 180.f;
	inline constexpr float GateTowerHeight = 1250.f;
	inline constexpr float GateHalfWidth = 150.f;
	/** The crag: its masonry-faced top is a terrace CastleRockHeight above the town. */
	inline constexpr float CastleRockHalfSize = 1550.f;
	inline constexpr float CastleRockHeight = 700.f;
	/** The grand stair, west from the terrace down to the square (about 30 degrees). */
	inline constexpr float StairHalfWidth = 360.f;
	inline constexpr float StairRun = 1220.f;
	inline constexpr float StairFootY = -CastleRockHalfSize - StairRun;
	/** The street round the crag (Chebyshev distance from the citadel); the town's first houses face it. */
	inline constexpr float CastleRingRadius = 1950.f;
	inline constexpr float CastleRingOuter = 2350.f;

	// --- The town wall: sixteen sides, round towers on the corners, a gatehouse on each road ----
	inline constexpr int32 CityWallSides = 16;
	inline constexpr float CityWallRadius = 7500.f;      // to the corners
	inline constexpr float CityWallThickness = 280.f;
	inline constexpr float CityWallHeight = 950.f;
	inline constexpr float CityTowerRadius = 270.f;
	inline constexpr float CityTowerHeight = 1300.f;
	inline constexpr float CityGateHalfWidth = 330.f;
	inline constexpr float CityGatehouseHalfWidth = 760.f;
	inline constexpr float CityGateTowerRadius = 330.f;
	inline constexpr float CityGateTowerHeight = 1600.f;
	/** Distance from the centre to the middle of each side (where the gates are). */
	inline const float CityWallApothem = CityWallRadius * FMath::Cos(PI / CityWallSides);
	/** Houses stay inside this radius, leaving a lane along the wall. */
	inline constexpr float CityLotRadius = 6780.f;
	/** The ring street between the inner and outer districts. */
	inline constexpr float CityRingRadius = 4700.f;
	inline constexpr float CityRingHalfWidth = 300.f;
	inline constexpr float CityMainStreetHalfWidth = 380.f;

	/** A corner of the town wall (Index wraps); the sides' midpoints are on the axes every fourth side. */
	inline FVector2D CityWallCorner(int32 Index)
	{
		const float Angle = (Index + 0.5f) * 2.f * PI / CityWallSides;
		return FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * CityWallRadius;
	}
	/** True for the four sides with a gate (their midpoints lie on the roads). */
	inline bool IsCityGateSide(int32 Side)
	{
		return ((Side + 1) % (CityWallSides / 4)) == 0;
	}

	// --- The square before the citadel's stair --------------------------------------------------
	inline const FVector2D GateSquareX(-CastleRingOuter, CastleRingOuter);
	inline const FVector2D GateSquareY(-5100.f, -CastleRingOuter);
	inline const FVector StallCenter(1750.f, -3350.f, 0.f);
	inline const FVector StallSize(160.f, 260.f, 100.f);
	inline const FVector FountainCenter(1400.f, -4250.f, 0.f);
	inline constexpr float FountainRadius = 330.f;
	inline const FVector WellCenter(5150.f, 1150.f, 0.f);
	inline constexpr float WellRadius = 80.f;
	inline constexpr float WellHeight = 100.f;
	inline const FVector ShrinePillarOffset(-120.f, -120.f, 0.f);

	// --- Houses ---------------------------------------------------------------------------------
	inline constexpr float HouseWallHeight = 350.f;      // ground storey, plinth included
	inline constexpr float HouseUpperStory = 260.f;
	inline constexpr float HouseJetty = 32.f;            // each upper storey overhangs the one below

	// --- Outside the walls: the mill on its hill, farmsteads --------------------------------------
	inline const FVector MillCenter(10200.f, -9000.f, 0.f);
	inline constexpr float MillRadius = 200.f;
	inline constexpr float MillHeight = 900.f;
	inline constexpr float MillHillHeight = 650.f;
	inline constexpr float MillHillRadius = 3000.f;

	// --- The Sunken Field and Thornhollow Wood ---------------------------------------------------
	inline const FVector2D SunkenFieldCenter(-12500.f, 0.f);
	inline const FVector2D SunkenFieldRadii(2500.f, 3200.f);
	inline constexpr float TreeTrunkRadius = 30.f;
	inline constexpr float ForestStartY = 12000.f;
	inline constexpr float ForestHalfWidth = 7500.f;

	// --- Duskwatch: a raised platform reached by a ramp from the south ---------------------------
	inline constexpr float TowerPlatformHeight = 400.f;
	inline const FVector TowerPlatformCenter(18000.f, 0.f, 0.f);
	inline constexpr float TowerPlatformHalfSize = 600.f;
	inline const float RampStartX = TowerPlatformCenter.X - TowerPlatformHalfSize - 700.f;
	inline constexpr float RampHalfWidth = 200.f;
	inline const FVector TowerOffset(300.f, 300.f, 0.f);
	inline constexpr float TowerRadius = 200.f;
	inline constexpr float TowerHeight = 1200.f;
	inline constexpr float ParapetHeight = 90.f;

	// --- Ashgrave Barrow -------------------------------------------------------------------------
	// A walled, roofless burial complex. North wall (with the entrance) at BarrowNorthX, an inner
	// wall with a doorway at BarrowInnerX, the burial hall beyond it; a side chamber off the
	// antechamber between BarrowSideChamberX.
	inline constexpr float BarrowNorthX = -17000.f;
	inline constexpr float BarrowInnerX = BarrowNorthX - 1200.f;
	inline constexpr float BarrowSouthX = BarrowNorthX - 2800.f;
	inline constexpr float BarrowHalfWidth = 1400.f;
	inline constexpr float BarrowSideWallY = 500.f;
	inline const FVector2D BarrowSideChamberX(BarrowNorthX - 400.f, BarrowNorthX - 850.f);
	inline constexpr float DoorHalfWidth = 260.f;
	inline constexpr float BarrowWallHeight = 450.f;
	inline const FVector SarcophagusCenter(BarrowNorthX - 2500.f, 0.f, 0.f);
	inline const FVector SarcophagusSize(220.f, 120.f, 100.f);

	// --- The sky ---------------------------------------------------------------------------------
	// The eclipse hangs high in the northern sky; Corvane Keep stands on the northern mountains.
	inline const FVector EclipseCenter(150000.f, -42000.f, 82000.f);
	inline constexpr float EclipseRadius = 6800.f;
	inline const FVector CorvaneKeepCenter(150000.f, 30000.f, 0.f);

	// --- The generated horizon --------------------------------------------------------------------
	// When the art plugin has SGDE's horizon (Game/Tools/shadow-god-design-engine/specs/
	// mountain_panorama_vale.json), its meshes - in world space, placed at the origin - replace the
	// blockout's far rings, and Corvane Keep stands on the panorama's spur. These values must match
	// that spec: the inner edge (inner.radius_km; inner.height_asl_m - base_asl_m) and the spur's
	// summit anchor (extras.anchors in the build's manifest, CorvaneSpur).
	inline constexpr float HorizonInnerRadius = 150000.f;
	inline constexpr float HorizonInnerHeight = 8000.f;
	inline const FVector CorvaneSpurSummit(572812.f, 50115.f, 48000.f);
	/** The spur summit's level platform, which the keep's walls must stay on. */
	inline constexpr float CorvaneSpurSummitRadius = 30000.f;
	/** The horizon follows the Earth's curvature: ground sinks by d^2 / 2R with distance d. */
	inline constexpr float HorizonEarthRadius = 637100000.f;

	// --- Greyspire and Galeport --------------------------------------------------------------------
	/** The mountain in the Vale's north-west corner; the sky-harbour Galeport stands on its summit. */
	inline const FVector2D GreyspireCenter(17500.f, -16500.f);
	/** The summit plateau's level above the Vale floor and its mean radius (the edge wanders a little). */
	inline constexpr float GaleportHeight = 9500.f;
	inline constexpr float GaleportPlateauRadius = 7000.f;
	/** Where the cliffs have eased into the Vale floor. */
	inline constexpr float GreyspireFootRadius = 12000.f;
	/** Galeport faces the Vale: its local +X points this way (world yaw, degrees). */
	inline constexpr float GaleportFrontYaw = 135.f;
	/** The summit crag behind the city (Galeport's local frame) - the spire that names the mountain. */
	inline const FVector2D GreyspireCragLocal(-7900.f, 0.f);
	inline constexpr float GreyspireCragRadius = 2100.f;
	inline constexpr float GreyspireCragHeight = 6500.f;
	/** The walkable summit ends at a balustrade this far inside the cliff edge (the rim beyond is rock). */
	inline constexpr float GaleportRimInset = 350.f;
	/** The ferry's mooring mast in the Vale, north-west of Millhaven's north gate. */
	inline const FVector2D FerryMastCenter(9300.f, -2900.f);

	// --- Mooring masts in the Vale ----------------------------------------------------------------
	// An iron lattice tower; its front - the stair, the booth, the keeper and the landing - faces the
	// way travellers come. Besides the ferry's, two for ships of one's own (no ferry): west of
	// Duskwatch's platform, on the level ground round the tower, and past the Sunken Field toward
	// Ashgrave Barrow. Each stands off the walking routes; the fallback routes go round them.
	inline const FVector2D DuskwatchMastCenter(18000.f, -3000.f);
	inline const FVector2D AshgraveMastCenter(-15600.f, -3000.f);
	/** The mast's collision (a cylinder up to its head). */
	inline constexpr float MooringMastRadius = 250.f;
	inline constexpr float MooringMastHeight = 3000.f;

	struct FMooringMast
	{
		FVector2D Center = FVector2D::ZeroVector;
		/** Unit vector the front faces. */
		FVector2D Front = FVector2D(1.f, 0.f);

		/** Where the keeper (ferry master or dockhand) stands, facing Front. */
		FVector2D KeeperSpot() const { return Center + Front * 650.f; }
		/** Where travellers step off, beside the keeper. */
		FVector2D LandingSpot() const { return Center + Front * 850.f + FVector2D(-Front.Y, Front.X) * 260.f; }
		float FrontYaw() const { return FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Front.Y), static_cast<float>(Front.X))); }
	};

	/** The ferry's mast faces Millhaven; Duskwatch's the foot of the tower's ramp; Ashgrave's the barrow's door. */
	inline FMooringMast GetFerryMast() { return { FerryMastCenter, (-FerryMastCenter).GetSafeNormal() }; }
	inline FMooringMast GetDuskwatchMast() { return { DuskwatchMastCenter, (FVector2D(RampStartX - 200.f, 0.f) - DuskwatchMastCenter).GetSafeNormal() }; }
	inline FMooringMast GetAshgraveMast() { return { AshgraveMastCenter, (FVector2D(BarrowNorthX + 300.f, 0.f) - AshgraveMastCenter).GetSafeNormal() }; }
	inline TArray<FMooringMast> GetMooringMasts() { return { GetFerryMast(), GetDuskwatchMast(), GetAshgraveMast() }; }

	/** World XY to Galeport's frame: X toward the Vale (south-east), Y to its right. */
	inline FVector2D GaleportLocal(const FVector2D& World)
	{
		return (World - GreyspireCenter).GetRotated(-GaleportFrontYaw);
	}

	/** The plateau's cliff-edge radius at a local angle (degrees from the front, positive to the right). */
	inline float GaleportEdgeRadius(float AngleDegrees)
	{
		const float T = FMath::DegreesToRadians(AngleDegrees);
		float Radius = GaleportPlateauRadius * (1.f + 0.022f * FMath::Sin(3.f * T + 1.1f) + 0.013f * FMath::Sin(7.f * T + 2.3f));
		// The bastion under the lighthouse bulges out over the drop.
		const float FromBastion = static_cast<float>(FMath::Abs(FRotator::NormalizeAxis(AngleDegrees + 40.f)));
		Radius += 420.f * FMath::Square(FMath::Max(0.f, 1.f - FromBastion / 9.f));
		return Radius;
	}

	/**
	 * Where Greyspire's cliffs have eased into the Vale at a local angle: wandering a little, and
	 * pulled in on the side facing the Vale, so the mill and the farms below keep their ground.
	 */
	inline float GreyspireFootAt(float AngleDegrees)
	{
		const float A = FMath::DegreesToRadians(AngleDegrees);
		const float FrontPull = 0.25f * FMath::Square(FMath::Max(FMath::Cos(A), 0.f));
		return GreyspireFootRadius * (1.f + 0.07f * FMath::Sin(2.f * A + 0.4f) + 0.05f * FMath::Sin(5.f * A + 1.7f)) * (1.f - FrontPull);
	}

	/**
	 * Greyspire's height at Point: the level summit, sheer cliffs below its edge - ribbed with
	 * buttresses and gullies - easing into scree and foothills, and the crag rising behind the
	 * city. 0 off the mountain.
	 */
	inline float GetGreyspireHeight(const FVector2D& Point)
	{
		const FVector2D Local = GaleportLocal(Point);
		const float Distance = static_cast<float>(Local.Size());
		if (Distance > GreyspireFootRadius * 1.15f)
		{
			return 0.f;
		}
		const float Angle = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Local.Y), static_cast<float>(Local.X)));
		const float A = FMath::DegreesToRadians(Angle);
		const float Edge = GaleportEdgeRadius(Angle);
		float Height = GaleportHeight;
		if (Distance > Edge)
		{
			const float Foot = GreyspireFootAt(Angle);
			const float T = FMath::Clamp((Distance - Edge) / FMath::Max(Foot - Edge, 1.f), 0.f, 1.f);
			const float Ribs = FMath::PerlinNoise2D(FVector2D(A * 7.f, T * 2.2f) + FVector2D(4.1f, 0.7f));
			const float Lumps = FMath::PerlinNoise2D(Point / 2600.f + FVector2D(9.2f, 3.3f));
			const float Middle = 4.f * T * (1.f - T);
			Height = GaleportHeight * FMath::Pow(1.f - T, 2.2f) + Middle * (Ribs * 1300.f + Lumps * 700.f);
			Height = FMath::Max(Height, 0.f);
		}
		// The crag: a spire whose foot sinks with the cliffs behind the city.
		const float FromCrag = static_cast<float>(FVector2D::Distance(Local, GreyspireCragLocal));
		if (FromCrag < GreyspireCragRadius)
		{
			const float Craggy = 0.85f + 0.3f * (FMath::PerlinNoise2D(Local / 650.f + FVector2D(2.2f, 5.1f)) * 0.5f + 0.5f);
			const float Surface = GaleportHeight + GreyspireCragHeight * FMath::Pow(1.f - FMath::SmoothStep(0.f, GreyspireCragRadius, FromCrag), 1.4f) * Craggy
				- GaleportHeight * FMath::SmoothStep(GreyspireCragRadius * 0.35f, GreyspireCragRadius, FromCrag);
			if (Distance > Edge)
			{
				Height = FMath::Max(Height, Surface);
			}
			else
			{
				// On the summit only near the back edge: the shrine's ground stays level.
				Height += FMath::Max(0.f, Surface - GaleportHeight) * FMath::SmoothStep(Edge - 1000.f, Edge - GaleportRimInset, Distance);
			}
		}
		return Height;
	}

	// --- Ground ----------------------------------------------------------------------------------

	inline float DistanceToSegment(const FVector2D& Point, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / FMath::Max(AB.SizeSquared(), 1.0), 0.0, 1.0);
		return static_cast<float>(FVector2D::Distance(Point, A + AB * T));
	}

	/** A rounded-square distance from the centre: the Vale's sides follow the boundary's shape. */
	inline float RimDistance(const FVector2D& Point)
	{
		const double X = FMath::Abs(Point.X) / GroundHalfExtent;
		const double Y = FMath::Abs(Point.Y) / GroundHalfExtent;
		return static_cast<float>(FMath::Pow(X * X * X * X + Y * Y * Y * Y, 0.25) * GroundHalfExtent);
	}

	/** 1 where the ground is kept level (the town, the roads, the encounter grounds), 0 in open country. */
	inline float GetLevelGround(const FVector2D& Point)
	{
		float Level = 0.f;
		auto Keep = [&Level](float Distance, float Inner, float Outer)
		{
			Level = FMath::Max(Level, 1.f - FMath::SmoothStep(Inner, Outer, Distance));
		};
		Keep(static_cast<float>(Point.Size()), 9800.f, 12400.f);
		// The roads: west-east and south-north, through the town.
		Keep(DistanceToSegment(Point, RoadWestEnd, RoadEastEnd), RoadHalfWidth + 700.f, RoadHalfWidth + 4200.f);
		Keep(DistanceToSegment(Point, RoadSouthEnd, RoadNorthEnd), RoadHalfWidth + 700.f, RoadHalfWidth + 4200.f);
		// The encounter grounds.
		const FVector2D Field = (Point - SunkenFieldCenter) / SunkenFieldRadii;
		Keep(static_cast<float>(Field.Size()) * 1000.f, 1250.f, 2100.f);
		const FVector2D BarrowMiddle((BarrowNorthX + BarrowSouthX) * 0.5f, 0.f);
		const FVector2D BarrowHalf((BarrowNorthX - BarrowSouthX) * 0.5f, BarrowHalfWidth);
		const FVector2D Outside = (Point - BarrowMiddle).GetAbs() - BarrowHalf;
		Keep(static_cast<float>(FVector2D(FMath::Max(Outside.X, 0.0), FMath::Max(Outside.Y, 0.0)).Size()), 1300.f, 5000.f);
		Keep(static_cast<float>(FVector2D::Distance(Point, FVector2D(TowerPlatformCenter.X, TowerPlatformCenter.Y))), 2300.f, 6000.f);
		Keep(static_cast<float>(FVector2D::Distance(Point, FVector2D(RoadEastEnd))), 1700.f, 5000.f);
		return Level;
	}

	/** The mill's hill, outside the town wall. */
	inline float GetMillHill(const FVector2D& Point)
	{
		const float Distance = static_cast<float>(FVector2D::Distance(Point, FVector2D(MillCenter.X, MillCenter.Y)));
		return MillHillHeight * (1.f - FMath::SmoothStep(400.f, MillHillRadius, Distance));
	}

	/**
	 * The Vale's ground height (cm) at Point: 0 on the level ground; low rolling hills in open country,
	 * the Vale's sides rising towards the boundary, and beyond it foothills and mountains (the
	 * horizon, never walked). Deterministic, so every machine builds the same collision.
	 */
	inline float GetValeGroundHeight(const FVector2D& Point)
	{
		const float Open = 1.f - GetLevelGround(Point);
		if (Open <= 0.f)
		{
			return 0.f;
		}
		const float Broad = FMath::PerlinNoise2D(Point / 9500.f + FVector2D(3.1f, 7.7f)) * 0.5f + 0.5f;
		const float Fine = FMath::PerlinNoise2D(Point / 3700.f + FVector2D(11.3f, 1.9f)) * 0.5f + 0.5f;
		float Height = Broad * 1050.f + Fine * 280.f + GetMillHill(Point);

		// The Vale's sides: rising towards the boundary, then on into the foothills and the mountains
		// beyond it. The western road comes in over a saddle, and a valley opens northwards to
		// Corvane Keep, so the sides dip round both.
		const float Rim = RimDistance(Point);
		const float West = (1.f - FMath::SmoothStep(1500.f, 11000.f, FMath::Abs(static_cast<float>(Point.X)))) * FMath::SmoothStep(8000.f, 20000.f, static_cast<float>(-Point.Y));
		const float North = (1.f - FMath::SmoothStep(4000.f, 30000.f, FMath::Abs(static_cast<float>(Point.Y) - 6000.f))) * FMath::SmoothStep(20000.f, 40000.f, static_cast<float>(Point.X));
		const float Saddle = 1.f - FMath::Max(0.8f * West, 0.55f * North);
		Height += FMath::SmoothStep(GroundHalfExtent * 0.6f, GroundHalfExtent, Rim) * 1300.f * Saddle;
		if (Rim > GroundHalfExtent)
		{
			const float Beyond = Rim - GroundHalfExtent;
			const float Rolling = FMath::PerlinNoise2D(Point / 21000.f + FVector2D(5.3f, 2.2f)) * 0.5f + 0.5f;
			const float Ridges = 1.f - FMath::Abs(FMath::PerlinNoise2D(Point / 34000.f + FVector2D(8.1f, 4.4f)));
			const float Detail = 1.f - FMath::Abs(FMath::PerlinNoise2D(Point / 9000.f + FVector2D(2.7f, 6.6f)));
			const float Swell = FMath::PerlinNoise2D(Point / 61000.f + FVector2D(1.7f, 9.4f)) * 0.5f + 0.5f;
			const float Foothills = Beyond * 0.12f + FMath::SmoothStep(0.f, 50000.f, Beyond) * (Rolling * 7000.f + Broad * 2500.f);
			const float Mountains = FMath::SmoothStep(45000.f, 150000.f, Beyond) * (Swell * 0.7f + 0.3f) * (Ridges * Ridges * Ridges * 42000.f + Detail * Ridges * 9000.f + 5000.f);
			Height += Foothills * FMath::Max(Saddle, 0.35f) + Mountains;
		}
		return Height * Open;
	}

	/** The ground's height: the Vale's (see GetValeGroundHeight), or Greyspire's where the mountain stands higher. */
	inline float GetGroundHeight(const FVector2D& Point)
	{
		return FMath::Max(GetValeGroundHeight(Point), GetGreyspireHeight(Point));
	}

	/** Like GetGroundHeight, at a 3D location's XY. */
	inline float GetGroundHeight(const FVector& Location)
	{
		return GetGroundHeight(FVector2D(Location.X, Location.Y));
	}

	/** The slice's regions, for ambience and footstep surfaces. */
	enum class EArea : uint8
	{
		Open,
		Village,
		Forest,
		Barrow,
		Tower
	};

	/** On Galeport's summit, its piers and balconies (the city's ambience and stone underfoot). */
	inline bool IsOnGaleportSummit(const FVector& Location)
	{
		return Location.Z > GaleportHeight - 1500.f
			&& GaleportLocal(FVector2D(Location.X, Location.Y)).Size() < GaleportPlateauRadius + 3600.f;
	}

	inline EArea GetAreaAt(const FVector& Location)
	{
		if (IsOnGaleportSummit(Location))
		{
			return EArea::Village;
		}
		if (Location.X < BarrowNorthX && Location.X > BarrowSouthX - 200.f && FMath::Abs(Location.Y) < BarrowHalfWidth)
		{
			return EArea::Barrow;
		}
		if (FVector::Dist2D(Location, TowerPlatformCenter) < TowerPlatformHalfSize + 300.f)
		{
			return EArea::Tower;
		}
		if (Location.Y > ForestStartY - 300.f && FMath::Abs(Location.X) < ForestHalfWidth)
		{
			return EArea::Forest;
		}
		if (FVector2D(Location.X, Location.Y).Size() < CityWallRadius + 300.f)
		{
			return EArea::Village;
		}
		return EArea::Open;
	}

	/** The square before the citadel's stair. */
	inline bool IsInGateSquare(const FVector& Location)
	{
		return Location.X > GateSquareX.X && Location.X < GateSquareX.Y && Location.Y > GateSquareY.X && Location.Y < GateSquareY.Y;
	}

	/** Stone underfoot: the barrow, the tower, the citadel's crag and stair, and Millhaven's paved streets inside the wall. */
	inline bool IsStoneUnderfoot(const FVector& Location)
	{
		const EArea Area = GetAreaAt(Location);
		const bool bOnCrag = Location.Z > 300.f && FMath::Max(FMath::Abs(Location.X), FMath::Abs(Location.Y)) < CastleRingOuter + 600.f;
		if (Area == EArea::Barrow || Area == EArea::Tower || bOnCrag || IsOnGaleportSummit(Location))
		{
			return true;
		}
		return FVector2D(Location.X, Location.Y).Size() < CityWallApothem + 200.f;
	}

	// Blockout colours. Albedo kept well below 0.5: the low sun plus auto-exposure blew brighter
	// values out to white.
	inline const FLinearColor GroundColor(0.16f, 0.085f, 0.035f);
	inline const FLinearColor PathColor(0.24f, 0.18f, 0.11f);
	inline const FLinearColor StoneColor(0.26f, 0.26f, 0.27f);
	inline const FLinearColor DarkStoneColor(0.13f, 0.135f, 0.14f);
	inline const FLinearColor BarrowFloorColor(0.09f, 0.09f, 0.1f);
	inline const FLinearColor WallColor(0.32f, 0.26f, 0.19f);
	inline const FLinearColor RoofColor(0.38f, 0.12f, 0.06f);
	inline const FLinearColor TrunkColor(0.22f, 0.13f, 0.07f);
	inline const FLinearColor CanopyColor(0.7f, 0.28f, 0.04f);
	inline const FLinearColor CanopyColorAlt(0.55f, 0.15f, 0.03f);
	inline const FLinearColor GraveColor(0.4f, 0.4f, 0.42f);
	inline const FLinearColor ShrineColor(0.95f, 0.85f, 0.45f);
}

/** What the blockout placed where, recorded for the art layer (FShadowGodsSliceArt). */
struct FShadowGodsSliceArtLayout
{
	enum class EWallKind : uint8
	{
		Boundary,
		Parapet,
		Barrow
	};

	struct FWall
	{
		FVector From;
		FVector To;
		float Height = 0.f;
		float Thickness = 0.f;
		EWallKind Kind = EWallKind::Boundary;
	};

	struct FPlacement
	{
		FVector Location = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		float Height = 0.f;
		float Size = 0.f;
	};

	enum class EBuildingStyle : uint8
	{
		/** Half-timbered over a masonry plinth, jettied upper storeys. */
		Timber,
		/** Timber above a stone ground floor with a shopfront. */
		Shop,
		/** Coursed stone with a stepped gable to the street. */
		Stone,
		/** A low thatched farmhouse. */
		Farm,
		/** A plank barn. */
		Barn,
		/** The square's guildhall: a stone arcade, a hall above, a bell turret. */
		Guildhall,
		/** The tavern by the square: three timber storeys, a hanging sign. */
		Tavern,
		/** The chapel: a stone nave and bell tower. */
		Chapel,
		/** Galeport: a tall harbour house of pale stone and plaster under a copper roof, round windows. */
		Harbor,
		/** Galeport's Wind Hall (the mayor's): a colonnaded hall under a copper dome and a wind tower. */
		WindHall,
		/** The Sailors' Guild: a stone hall with a lantern tower and signal masts. */
		Admiralty,
		/** The Gilded Gull: a harbour tavern of three storeys with a gallery. */
		GullTavern,
		/** The Customs House: an arcade of stone under a clock gable. */
		CustomsHouse,
		/** The Chandlery: a ship-chandler's shop, awnings and stacked stores. */
		Chandlery,
		/** The cartographer's house under a copper observatory dome. */
		Observatory,
		/** The Aether Works: a refinery hall, copper stills and stacks, glowing feed pipes. */
		AetherWorks,
		/** A small harbour office or cottage. */
		Office,
		/** A long timber warehouse with a loading hoist. */
		Warehouse
	};

	struct FBuilding
	{
		/** Footprint centre on the ground. */
		FVector Location = FVector::ZeroVector;
		/** Local X runs along the street (Width), local +Y faces the street (the front, Depth deep). */
		float Yaw = 0.f;
		float Width = 0.f;
		float Depth = 0.f;
		int32 Storeys = 1;
		EBuildingStyle Style = EBuildingStyle::Timber;
		/** The roof's ridge runs along the street (eaves to the front) rather than front to back. */
		bool bRidgeAlongStreet = true;
		int32 Seed = 0;

		/** Height of the walls (to the eaves). */
		float GetWallHeight() const;
	};

	TArray<FWall> Walls;
	TArray<FBuilding> Buildings;
	/** Slab centre on the ground, yaw. */
	TArray<FPlacement> Graves;
	/** Column base on the ground, tilt, height. */
	TArray<FPlacement> Pillars;
	/** Trunk base, trunk height, canopy radius. */
	TArray<FPlacement> Trees;
	/** Mound centre (below ground) and radius. */
	TArray<FPlacement> Mounds;
	/** Fields outside the walls: centre, yaw, half-length (Height) and half-width (Size). */
	TArray<FPlacement> Fields;
	/** Market stalls in the square: centre, yaw (the counter faces local -Y); Size picks the awning. */
	TArray<FPlacement> Stalls;
	/** Lamp posts: base, yaw of the arm (over the street). */
	TArray<FPlacement> Lamps;
	/** Barrels, crates and sacks against house fronts: base, yaw of the house front. */
	TArray<FPlacement> Clutter;
	/** Trees in the town's yards: base, trunk height, canopy radius. */
	TArray<FPlacement> TownTrees;
	/** Farmsteads' haystacks, carts and fences: base, yaw; Size is the kind (see the art). */
	TArray<FPlacement> FarmProps;
};

inline float FShadowGodsSliceArtLayout::FBuilding::GetWallHeight() const
{
	using namespace ShadowGodsSliceLayout;
	switch (Style)
	{
	case EBuildingStyle::Farm:
		return 300.f;
	case EBuildingStyle::Barn:
		return 420.f;
	case EBuildingStyle::Guildhall:
		return 1050.f;
	case EBuildingStyle::Chapel:
		return 1000.f;
	case EBuildingStyle::WindHall:
		return 1250.f;
	case EBuildingStyle::Admiralty:
		return 1100.f;
	case EBuildingStyle::CustomsHouse:
		return 950.f;
	case EBuildingStyle::Observatory:
		return 820.f;
	case EBuildingStyle::AetherWorks:
		return 1050.f;
	case EBuildingStyle::Warehouse:
		return 760.f;
	default:
		return HouseWallHeight + (Storeys - 1) * HouseUpperStory;
	}
}
