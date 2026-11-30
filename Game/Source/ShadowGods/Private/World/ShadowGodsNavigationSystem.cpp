#include "World/ShadowGodsNavigationSystem.h"
#include "Engine/World.h"
#include "ShadowGods.h"

namespace ShadowGodsNavigation
{
	// Any value distinct from the volume-based bounds' UniqueIDs (which are object unique IDs), one per site.
	uint32 RuntimeBoundsID(FName SiteID)
	{
		return HashCombine(0x5AD60D5u, GetTypeHash(SiteID));
	}
}

void UShadowGodsNavigationSystem::RegisterRuntimeBounds(FName SiteID, const FBox& Bounds)
{
	UWorld* World = GetWorld();
	if (!World || !Bounds.IsValid)
	{
		return;
	}

	const bool bHadBounds = RuntimeBounds.Contains(SiteID);
	RuntimeBounds.Add(SiteID, Bounds);

	FNavigationBoundsUpdateRequest Request;
	Request.NavBounds.UniqueID = ShadowGodsNavigation::RuntimeBoundsID(SiteID);
	Request.NavBounds.AreaBox = Bounds;
	Request.NavBounds.Level = World->PersistentLevel;
	Request.UpdateRequest = bHadBounds ? FNavigationBoundsUpdateRequest::Updated : FNavigationBoundsUpdateRequest::Added;
	AddNavigationBoundsUpdateRequest(Request);

	UE_LOG(LogShadowGods, Log, TEXT("Registered runtime navigation bounds for %s: %s."), *SiteID.ToString(), *Bounds.ToString());
}

void UShadowGodsNavigationSystem::GatherNavigationBounds()
{
	Super::GatherNavigationBounds();

	if (GetWorld())
	{
		for (const TPair<FName, FBox>& Site : RuntimeBounds)
		{
			FNavigationBounds NavBounds;
			NavBounds.UniqueID = ShadowGodsNavigation::RuntimeBoundsID(Site.Key);
			NavBounds.AreaBox = Site.Value;
			NavBounds.Level = GetWorld()->PersistentLevel;
			AddNavigationBounds(NavBounds);
		}
	}
}
