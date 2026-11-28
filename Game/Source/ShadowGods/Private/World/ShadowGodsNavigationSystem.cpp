#include "World/ShadowGodsNavigationSystem.h"
#include "Engine/World.h"
#include "ShadowGods.h"

namespace ShadowGodsNavigation
{
	// Any value distinct from the volume-based bounds' UniqueIDs (which are object unique IDs).
	static constexpr uint32 RuntimeBoundsID = 0x5AD60D5u;
}

void UShadowGodsNavigationSystem::RegisterRuntimeBounds(const FBox& Bounds)
{
	UWorld* World = GetWorld();
	if (!World || !Bounds.IsValid)
	{
		return;
	}

	const bool bHadBounds = RuntimeBounds.IsValid != 0;
	RuntimeBounds = Bounds;

	FNavigationBoundsUpdateRequest Request;
	Request.NavBounds.UniqueID = ShadowGodsNavigation::RuntimeBoundsID;
	Request.NavBounds.AreaBox = Bounds;
	Request.NavBounds.Level = World->PersistentLevel;
	Request.UpdateRequest = bHadBounds ? FNavigationBoundsUpdateRequest::Updated : FNavigationBoundsUpdateRequest::Added;
	AddNavigationBoundsUpdateRequest(Request);

	UE_LOG(LogShadowGods, Log, TEXT("Registered runtime navigation bounds %s."), *Bounds.ToString());
}

void UShadowGodsNavigationSystem::GatherNavigationBounds()
{
	Super::GatherNavigationBounds();

	if (RuntimeBounds.IsValid && GetWorld())
	{
		FNavigationBounds NavBounds;
		NavBounds.UniqueID = ShadowGodsNavigation::RuntimeBoundsID;
		NavBounds.AreaBox = RuntimeBounds;
		NavBounds.Level = GetWorld()->PersistentLevel;
		AddNavigationBounds(NavBounds);
	}
}
