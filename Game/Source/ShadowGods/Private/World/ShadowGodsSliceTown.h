#pragma once

#include "CoreMinimal.h"
#include "World/ShadowGodsSliceLayout.h"

/**
 * Lays out Millhaven inside its wall: the streets (four main streets on the roads, the street round
 * the citadel's crag, a ring street, lanes), the square's landmarks (guildhall, tavern, chapel),
 * then rows of houses along every street frontage, fitted between the streets and each other.
 * Deterministic, so every machine plans the same town.
 */
namespace ShadowGodsSliceTown
{
	struct FStreet
	{
		TArray<FVector2D> Points;
		float HalfWidth = 300.f;
		bool bClosed = false;

		float DistanceTo(const FVector2D& Point) const;
		float Length() const;
		/** Position and direction at Distance along the street. */
		void Sample(float Distance, FVector2D& OutPoint, FVector2D& OutDirection) const;
	};

	/** The town's streets (the square and the street round the crag are open ground besides these). */
	const TArray<FStreet>& GetStreets();

	/** True inside the square before the citadel's stair, or on the street round the crag. */
	bool IsInTownCore(const FVector2D& Point, float Margin = 0.f);

	/**
	 * Plans the buildings (Layout.Buildings), lamp posts (Layout.Lamps), clutter (Layout.Clutter)
	 * and yard trees (Layout.TownTrees).
	 */
	void Plan(FShadowGodsSliceArtLayout& Layout);
}
