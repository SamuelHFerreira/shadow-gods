#pragma once

#include "CoreMinimal.h"
#include "NavigationSystem.h"
#include "ShadowGodsNavigationSystem.generated.h"

/**
 * Navigation system that can be given its navigable bounds at runtime. The world's sites are
 * built at runtime (UShadowGodsSliceWorldSubsystem), so there is no NavMeshBoundsVolume in the
 * level, and UNavigationSystemV1's "whole world navigable" flag is not configurable (and is
 * unbounded). Each site registers its own box instead (one per site: the sites lie far apart, and
 * one box round them all would cover hundreds of kilometres of empty sea); with RecastNavMesh's
 * runtime generation set to Dynamic, the navmesh is then generated for exactly those areas.
 *
 * Authored levels keep working normally: their NavMeshBoundsVolumes are gathered as usual.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsNavigationSystem : public UNavigationSystemV1
{
	GENERATED_BODY()

public:
	/** Adds (or replaces) the navigable box registered for SiteID and triggers generation. */
	void RegisterRuntimeBounds(FName SiteID, const FBox& Bounds);

	/** The box registered for SiteID (invalid if none). */
	FBox GetRuntimeBounds(FName SiteID) const { return RuntimeBounds.FindRef(SiteID); }

	virtual void GatherNavigationBounds() override;

private:
	TMap<FName, FBox> RuntimeBounds;
};
