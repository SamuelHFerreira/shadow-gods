#pragma once

#include "CoreMinimal.h"

/**
 * The Emberfall Vale slice's layout, shared by the blockout (collision, navigation, gameplay) and
 * the art layer that dresses it. Coordinates in cm. +X is north, +Y is east; the citadel at the
 * heart of Millhaven, where the roads meet, is the origin. The layout follows
 * Game/Docs/vertical-slice-level-blockout.md, compressed to ~180 m across so the slice plays in
 * minutes: Player Start (west) - Millhaven - Thornhollow Wood (east), Duskwatch Tower to the
 * north, the Sunken Field and Ashgrave Barrow beneath it to the south.
 */
namespace ShadowGodsSliceLayout
{
	inline constexpr float GroundHalfExtent = 9000.f;
	inline constexpr float BoundaryWallHeight = 600.f;
	inline constexpr float BoundaryWallThickness = 200.f;

	// Roads (visual only): half-width and their centre lines.
	inline constexpr float RoadHalfWidth = 200.f;
	inline const FVector2D RoadEastStart(0.f, -1700.f);
	inline const FVector2D RoadEastEnd(0.f, 5100.f);
	inline const FVector2D RoadNorthEnd(4700.f, 0.f);
	inline const FVector2D RoadSouthEnd(-5200.f, 0.f);

	// Millhaven's citadel: a sealed gothic keep inside a curtain wall at the town's heart, where the
	// roads meet. Its gate faces the western road the player arrives by; the square lies before it.
	// The walls and towers are solid (blockout collision); nothing inside is reachable.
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
	/** Ring of streets around the walls (the bot's fallback route goes round on it). */
	inline constexpr float CastleRingRadius = 1750.f;

	// The town around it.
	inline constexpr float HouseLength = 560.f;
	inline constexpr float HouseWidth = 460.f;
	inline constexpr float HouseWallHeight = 350.f;
	inline constexpr float HouseUpperStory = 240.f;
	inline const FVector MillCenter(1600.f, -2300.f, 0.f);
	inline constexpr float MillRadius = 200.f;
	inline constexpr float MillHeight = 900.f;
	inline const FVector StallCenter(700.f, -1580.f, 0.f);
	inline const FVector StallSize(160.f, 260.f, 100.f);
	inline const FVector WellCenter(1350.f, 650.f, 0.f);
	inline constexpr float WellRadius = 80.f;
	inline constexpr float WellHeight = 100.f;
	inline const FVector ShrinePillarOffset(-120.f, -120.f, 0.f);
	/** The square before the citadel's gate (X range, Y range). */
	inline const FVector2D GateSquareX(-1350.f, 1350.f);
	inline const FVector2D GateSquareY(-2100.f, -CastleHalfSize);
	inline constexpr float TownRadius = 3300.f;
	/** The Sunken Field begins south of this line, so the town stops short of it. */
	inline constexpr float TownSouthEdgeX = -1900.f;
	/** The arch over the western road where the town begins. */
	inline constexpr float TownArchY = -3250.f;
	inline constexpr float TownArchHalfSpan = 420.f;

	// The Sunken Field and Thornhollow Wood.
	inline const FVector2D SunkenFieldCenter(-3200.f, 0.f);
	inline constexpr float TreeTrunkRadius = 30.f;

	// Duskwatch: a raised platform reached by a ramp from the south.
	inline constexpr float TowerPlatformHeight = 400.f;
	inline const FVector TowerPlatformCenter(6000.f, 0.f, 0.f);
	inline constexpr float TowerPlatformHalfSize = 600.f;
	inline constexpr float RampStartX = 4700.f;
	inline constexpr float RampHalfWidth = 200.f;
	inline const FVector TowerOffset(300.f, 300.f, 0.f);
	inline constexpr float TowerRadius = 200.f;
	inline constexpr float TowerHeight = 1200.f;
	inline constexpr float ParapetHeight = 90.f;

	// Ashgrave Barrow: a walled, roofless burial complex. North wall (with the entrance) at
	// BarrowNorthX, an inner wall with a doorway at BarrowInnerX, the burial hall beyond it.
	inline constexpr float BarrowNorthX = -5200.f;
	inline constexpr float BarrowInnerX = -6400.f;
	inline constexpr float BarrowSouthX = -8000.f;
	inline constexpr float BarrowHalfWidth = 1400.f;
	inline constexpr float BarrowSideWallY = 500.f;
	inline constexpr float DoorHalfWidth = 260.f;
	inline constexpr float BarrowWallHeight = 450.f;
	inline const FVector SarcophagusCenter(-7700.f, 0.f, 0.f);
	inline const FVector SarcophagusSize(220.f, 120.f, 100.f);

	// The eclipse hangs high in the northern sky.
	inline const FVector EclipseCenter(60000.f, -15000.f, 30000.f);
	inline constexpr float EclipseRadius = 2750.f;

	/** The slice's regions, for ambience and footstep surfaces. */
	enum class EArea : uint8
	{
		Open,
		Village,
		Forest,
		Barrow,
		Tower
	};

	inline EArea GetAreaAt(const FVector& Location)
	{
		if (Location.X < BarrowNorthX && FMath::Abs(Location.Y) < BarrowHalfWidth)
		{
			return EArea::Barrow;
		}
		if (FVector::Dist2D(Location, TowerPlatformCenter) < TowerPlatformHalfSize + 300.f)
		{
			return EArea::Tower;
		}
		if (Location.Y > 3700.f && FMath::Abs(Location.X) < 2800.f)
		{
			return EArea::Forest;
		}
		if (FVector2D(Location.X, Location.Y).Size() < TownRadius && Location.X > TownSouthEdgeX)
		{
			return EArea::Village;
		}
		return EArea::Open;
	}

	/** The square before the citadel's gate. */
	inline bool IsInGateSquare(const FVector& Location)
	{
		return Location.X > GateSquareX.X && Location.X < GateSquareX.Y && Location.Y > GateSquareY.X && Location.Y < GateSquareY.Y;
	}

	/** Stone underfoot: the barrow, the tower, and Millhaven's streets, square and the ring round the citadel. */
	inline bool IsStoneUnderfoot(const FVector& Location)
	{
		const EArea Area = GetAreaAt(Location);
		if (Area == EArea::Barrow || Area == EArea::Tower)
		{
			return true;
		}
		const bool bRing = FMath::Max(FMath::Abs(Location.X), FMath::Abs(Location.Y)) < CastleRingRadius - 100.f;
		return Area == EArea::Village && (FMath::Abs(Location.X) < RoadHalfWidth + 60.f || FMath::Abs(Location.Y) < RoadHalfWidth + 60.f || bRing || IsInGateSquare(Location));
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

	TArray<FWall> Walls;
	/** Footprint centre on the ground, yaw, wall height (one or two storeys). */
	TArray<FPlacement> Houses;
	/** Slab centre on the ground, yaw. */
	TArray<FPlacement> Graves;
	/** Column base on the ground, tilt, height. */
	TArray<FPlacement> Pillars;
	/** Trunk base, trunk height, canopy radius. */
	TArray<FPlacement> Trees;
	/** Mound centre (below ground) and radius. */
	TArray<FPlacement> Mounds;
};
