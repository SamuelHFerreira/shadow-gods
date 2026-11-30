#pragma once

#include "CoreMinimal.h"
#include "World/ShadowGodsSliceLayout.h"

/**
 * Galeport, the sky-harbour on Greyspire's summit (Game/Docs/galeport.md): its frame, streets and
 * plan, shared by the blockout (collision, points of interest, fallback routes) and the art.
 *
 * Galeport's frame: X toward the Vale (south-east), Y to its right (south-west), Z above the
 * plateau. Polar(Angle, Radius) measures the angle in degrees from the front, positive to the
 * right. The plan is a square at the centre (the Wind Monument), six avenues out to a ring street,
 * six civic buildings round the square, and beyond the ring the harbour quarter: the ferry
 * landing and four piers, the lighthouse, the Aether Works and its vat yard, the shipyard, the
 * warehouses, the Wind Shrine under the crag, two overlooks, and houses filling the rest.
 */
namespace ShadowGodsGaleport
{
	inline constexpr float SquareRadius = 1700.f;
	inline constexpr float MonumentRadius = 280.f;
	inline constexpr float RingRadius = 4100.f;
	inline constexpr float StreetHalfWidth = 340.f;
	/** Doorstep paths and the crag stair: narrow, not streets. */
	inline constexpr float PathHalfWidth = 130.f;
	/** The crag stair's rise to the Crag Ledge. */
	inline constexpr float LedgeHeight = 450.f;

	// --- Frame ------------------------------------------------------------------------------------

	inline FVector2D Polar(float AngleDegrees, float Radius)
	{
		const float T = FMath::DegreesToRadians(AngleDegrees);
		return FVector2D(FMath::Cos(T) * Radius, FMath::Sin(T) * Radius);
	}
	inline FVector2D ToWorld2D(const FVector2D& Local)
	{
		return ShadowGodsSliceLayout::GreyspireCenter + Local.GetRotated(ShadowGodsSliceLayout::GaleportFrontYaw);
	}
	/** Height is above the plateau. */
	inline FVector ToWorld(const FVector2D& Local, float Height = 0.f)
	{
		return FVector(ToWorld2D(Local), ShadowGodsSliceLayout::GaleportHeight + Height);
	}
	inline FVector2D ToLocal(const FVector& World)
	{
		return ShadowGodsSliceLayout::GaleportLocal(FVector2D(World.X, World.Y));
	}
	inline float ToWorldYaw(float LocalYaw)
	{
		return static_cast<float>(FRotator::NormalizeAxis(LocalYaw + ShadowGodsSliceLayout::GaleportFrontYaw));
	}
	/** Degrees from the front of a local point. */
	inline float AngleOf(const FVector2D& Local)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Local.Y), static_cast<float>(Local.X)));
	}
	/** On the summit, its piers or balconies (see ShadowGodsSliceLayout::IsOnGaleportSummit). */
	inline bool IsOnGaleport(const FVector& World)
	{
		return ShadowGodsSliceLayout::IsOnGaleportSummit(World);
	}

	// --- The plan ---------------------------------------------------------------------------------

	enum class EDeck : uint8
	{
		/** A pier: a timber deck out over the drop, ships moored alongside. */
		Pier,
		/** An overlook: a short stone balcony with a rail. */
		Balcony,
		/** The shipyard's slipway: a gantry out over the drop, a hull on its cradle. */
		Slipway
	};

	/** A deck out from the cliff edge, along its angle. Root is on the summit, Tip out over the drop. */
	struct FDeck
	{
		FName Name;
		EDeck Kind = EDeck::Pier;
		float Angle = 0.f;
		float RootRadius = 0.f;
		float TipRadius = 0.f;
		float HalfWidth = 0.f;

		/** A point Along the deck from its root (cm), Lateral to its right; Height above the plateau. */
		FVector2D At(float Along, float Lateral) const
		{
			return Polar(Angle, RootRadius + Along) + Polar(Angle + 90.f, Lateral);
		}
		float Length() const { return TipRadius - RootRadius; }
	};

	/** An open yard (no houses): a plaza, a work yard, an encounter ground. */
	struct FYard
	{
		FName Name;
		FVector2D Center = FVector2D::ZeroVector;
		float Radius = 0.f;
	};

	/**
	 * A player's berth beside a pier (Game/Docs/galeport.md, "Berths"): a box over the drop, on one
	 * side of the deck, that a moored flagship is fitted into. Measured in the deck's frame (see
	 * GetDeckFrame): X along the deck from its root, Y to its right.
	 */
	struct FBerth
	{
		FName Deck;
		/** +1: the deck's right side (+Y), -1: its left. */
		float Side = 1.f;
		float AlongStart = 0.f;
		float AlongEnd = 0.f;
		/** Out from the deck's centre line to the box's near and far sides (positive). */
		float LateralNear = 0.f;
		float LateralFar = 0.f;
		/** A ship short enough noses up to this point (the mooring mast at the pier's end); a longer one runs out past it. */
		float BowAlong = 0.f;
		/** A ship's deck sits this far below the pier's (as the harbour's own moored ships do). */
		float DeckHeight = -60.f;
	};

	/**
	 * Berths hold the largest class at full size: the Albatross, 58 m long (64 m with her pennant)
	 * and 28 m across her outriggers (31 m across her stand-in's side fins).
	 */
	inline constexpr float BerthLength = 6400.f;
	inline constexpr float BerthWidth = 3200.f;

	/** A round landmark: the lighthouse, the shrine's rotunda, the Wind Monument, the copper stills. */
	struct FRound
	{
		FName Name;
		FVector2D Center = FVector2D::ZeroVector;
		float Radius = 0.f;
		/** Above the plateau (its collision's height). */
		float Height = 0.f;
	};

	struct FPlan
	{
		/** Street graph (local): nodes, and edges with their half-widths. */
		TArray<FVector2D> Nodes;
		struct FEdge
		{
			int32 A = 0;
			int32 B = 0;
			float HalfWidth = StreetHalfWidth;
		};
		TArray<FEdge> Edges;
		/** Named nodes (destinations at the ends of the spurs). */
		TMap<FName, int32> NamedNodes;

		/** Landmarks and houses (world space, Location.Z = the plateau). */
		TArray<FShadowGodsSliceArtLayout::FBuilding> Buildings;
		/** How many of Buildings are landmarks (the rest are houses). */
		int32 LandmarkCount = 0;
		TArray<FDeck> Decks;
		/** The players' berths, in the order players are given them (see ShadowGodsVessels::AssignBerths). */
		TArray<FBerth> Berths;
		TArray<FYard> Yards;
		TArray<FRound> Rounds;
		/** The crag stair (local): foot, head (LedgeHeight up), its half-width; the ledge's centre and half-size. */
		FVector2D StairFoot, StairHead;
		float StairHalfWidth = 170.f;
		FVector2D LedgeCenter;
		float LedgeHalfSize = 320.f;

		/** Points of interest (world space, 100 cm above the floor they stand on). */
		TMap<FName, FVector> Places;
		/** Where the NPCs stand (world), and the yaw they face (world). */
		TMap<FName, FTransform> NpcSpots;

		const FDeck* FindDeck(FName Name) const;
		const FYard* FindYard(FName Name) const;
		const FRound* FindRound(FName Name) const;
	};

	/** The plan, built once (deterministic: every machine has the same city). */
	const FPlan& GetPlan();

	/** A deck's frame in the world: origin at its root on the plateau, X out along the deck, Y to its right. */
	FTransform GetDeckFrame(const FDeck& Deck);

	/**
	 * Where a ship moors in Berth, in the deck's frame: ShipBounds is her mesh's box (bow along +X,
	 * deck edge amidships at the origin - the harbour's ship space). She lies alongside, her widest
	 * part at the berth's near side, her bow at BowAlong if she is short enough or her stern at the
	 * berth's start if not; shrunk (never grown) only if she would overflow the berth.
	 */
	FTransform PlaceInBerth(const FBerth& Berth, const FBox& ShipBounds);

	/** True where a deck leaves the rim at this local point: the balustrade has a gap there. */
	bool IsRimOpening(const FVector2D& Local, float Margin = 20.f);

	/**
	 * Waypoints from From to Goal (both on Galeport) along its streets - for agents without a
	 * navmesh. Ends at Goal. World space; heights follow the floor (the crag stair rises).
	 */
	void GetRoute(const FVector& From, const FVector& Goal, TArray<FVector>& OutRoute);

	/** The floor's height above the plateau at a local point (the crag stair and ledge; 0 elsewhere). */
	float FloorHeightAt(const FVector2D& Local);

	/**
	 * True when an agent can walk straight from A to B (local): on the summit or along one deck, clear
	 * by Margin of every building, round landmark and the tavern yard's wall, and off the crag stair.
	 */
	bool IsClearLine(const FVector2D& A, const FVector2D& B, float Margin = 60.f);
}
