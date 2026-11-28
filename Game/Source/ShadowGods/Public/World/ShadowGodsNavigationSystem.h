#pragma once

#include "CoreMinimal.h"
#include "NavigationSystem.h"
#include "ShadowGodsNavigationSystem.generated.h"

/**
 * Navigation system that can be given its navigable bounds at runtime. The vertical slice is
 * built at runtime (UShadowGodsSliceWorldSubsystem), so there is no NavMeshBoundsVolume in the
 * level, and UNavigationSystemV1's "whole world navigable" flag is not configurable (and is
 * unbounded). The slice registers its own box instead; with RecastNavMesh's runtime generation
 * set to Dynamic, the navmesh is then generated for exactly that area.
 *
 * Authored levels keep working normally: their NavMeshBoundsVolumes are gathered as usual.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsNavigationSystem : public UNavigationSystemV1
{
	GENERATED_BODY()

public:
	/** Adds (or replaces) the runtime-registered navigable box and triggers generation. */
	void RegisterRuntimeBounds(const FBox& Bounds);

	virtual void GatherNavigationBounds() override;

private:
	FBox RuntimeBounds = FBox(ForceInit);
};
