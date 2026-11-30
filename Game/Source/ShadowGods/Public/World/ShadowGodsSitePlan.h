#pragma once

#include "CoreMinimal.h"
#include "World/ShadowGodsContinentSite.h"

/**
 * A site's walkable plan, in site space, for agents that steer without a navmesh (a network client's
 * bot, the fallback routes): where one can walk, what stands in the way, and a graph of named
 * nodes to route through. Heights are standing heights (the floor plus 100 cm, like the points of
 * interest), so ledges and terraces at different heights are told apart.
 *
 *  - Edges are corridors (streets, stairs, ledges, bridges): walkable within HalfWidth of the line
 *    between two nodes, at the height that runs between theirs.
 *  - Areas are open rectangles (squares, decks, the open island): walkable anywhere in them.
 *  - Blockers stand in the way inside them (buildings' footprints, walls, monuments), with a margin
 *    for an agent's body.
 *
 * GetRoute is Dijkstra over the edges, entered and left along clear lines, then pulled taut: a
 * waypoint is skipped whenever the line past it is clear. Capitals (FShadowGodsSite_<C>) build one
 * in code from their geometry; ShadowGods.World.<C>.RoutesClearTheCapital sweeps every leg.
 */
struct SHADOWGODS_API FShadowGodsSitePlan
{
	struct FEdge
	{
		int32 A = INDEX_NONE;
		int32 B = INDEX_NONE;
		float HalfWidth = 200.f;
	};

	struct FArea
	{
		FVector Center = FVector::ZeroVector;
		FVector2D HalfSize = FVector2D::ZeroVector;
		float Yaw = 0.f;
	};

	struct FBlocker
	{
		FVector2D Center = FVector2D::ZeroVector;
		/** A box's half size; for a round blocker, X is its radius and Y is 0. */
		FVector2D HalfSize = FVector2D::ZeroVector;
		float Yaw = 0.f;
		/** Standing heights it blocks (a wall on the lower terrace leaves the upper one clear). */
		float MinZ = -1.0e6f;
		float MaxZ = 1.0e6f;
	};

	/** How far a standing height may differ from a corridor's or an area's (steps, gentle slopes). */
	static constexpr float HeightTolerance = 250.f;
	/** Kept from every blocker: an agent's capsule and a little room. */
	static constexpr float BodyMargin = 70.f;
	/** Clear lines are checked every so often along their length... */
	static constexpr float SampleStep = 40.f;
	/** ...except this close to their ends. */
	static constexpr float EndSlack = 60.f;

	TArray<FVector> Nodes;
	TArray<FEdge> Edges;
	TArray<FArea> Areas;
	TArray<FBlocker> Blockers;
	TMap<FName, int32> NamedNodes;
	/** Points of interest (site space). */
	TMap<FName, FVector> Places;
	/** Roster and encounter anchors (site space): standing spot and facing. */
	TMap<FName, FTransform> Spots;
	TArray<FShadowGodsTransfer> Transfers;

	int32 AddNode(const FVector& Location, FName Name = NAME_None);
	void AddEdge(int32 A, int32 B, float HalfWidth);
	void AddArea(const FVector& Center, const FVector2D& HalfSize, float Yaw = 0.f);
	void AddBoxBlocker(const FVector2D& Center, const FVector2D& HalfSize, float Yaw = 0.f, float MinZ = -1.0e6f, float MaxZ = 1.0e6f);
	void AddRoundBlocker(const FVector2D& Center, float Radius, float MinZ = -1.0e6f, float MaxZ = 1.0e6f);
	int32 FindNode(FName Name) const
	{
		const int32* Found = NamedNodes.Find(Name);
		return Found ? *Found : INDEX_NONE;
	}

	/** On a corridor or in an area, and clear of every blocker. */
	bool IsWalkable(const FVector& Point) const;
	/** The straight line From -> To stays walkable all along. */
	bool IsClearLine(const FVector& From, const FVector& To) const;
	/** Waypoints (site space) from From to Goal; always ends at Goal. */
	void GetRoute(const FVector& From, const FVector& Goal, TArray<FVector>& OutRoute) const;

private:
	bool IsOnFloor(const FVector& Point) const;
	bool IsBlocked(const FVector& Point) const;
};
