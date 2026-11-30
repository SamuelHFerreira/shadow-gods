#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "World/ShadowGodsSliceArt.h"
#include "World/ShadowGodsSliceTown.h"
#include "World/ShadowGodsGaleportLayout.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "AI/Enemies/ShadowGodsEnemy_Undead.h"
#include "AI/Enemies/ShadowGodsEnemy_Beastkin.h"
#include "AI/Enemies/ShadowGodsEnemy_CultistCaster.h"
#include "AI/Enemies/ShadowGodsEnemy_BarrowWarden.h"
#include "AI/Enemies/ShadowGodsEnemy_Galeport.h"
#include "Net/ShadowGodsNPCActor.h"
#include "Items/ShadowGodsVendorComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Engine/PlayerStartPIE.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "World/ShadowGodsNavigationSystem.h"
#include "World/ShadowGodsVoyageSubsystem.h"
#include "NavigationSystem.h"
#include "AI/NavigationSystemConfig.h"
#include "GameFramework/WorldSettings.h"
#include "ShadowGods.h"

const FName UShadowGodsSliceWorldSubsystem::POI_PlayerStart(TEXT("POI_PlayerStart"));
const FName UShadowGodsSliceWorldSubsystem::POI_Millhaven(TEXT("POI_Millhaven"));
const FName UShadowGodsSliceWorldSubsystem::POI_MillhavenShrine(TEXT("POI_MillhavenShrine"));
const FName UShadowGodsSliceWorldSubsystem::POI_Herald(TEXT("POI_Herald"));
const FName UShadowGodsSliceWorldSubsystem::POI_Trader(TEXT("POI_Trader"));
const FName UShadowGodsSliceWorldSubsystem::POI_SunkenField(TEXT("POI_SunkenField"));
const FName UShadowGodsSliceWorldSubsystem::POI_Thornhollow(TEXT("POI_Thornhollow"));
const FName UShadowGodsSliceWorldSubsystem::POI_ThornhollowClearing(TEXT("POI_ThornhollowClearing"));
const FName UShadowGodsSliceWorldSubsystem::POI_Duskwatch(TEXT("POI_Duskwatch"));
const FName UShadowGodsSliceWorldSubsystem::POI_DuskwatchTop(TEXT("POI_DuskwatchTop"));
const FName UShadowGodsSliceWorldSubsystem::POI_AshgraveEntrance(TEXT("POI_AshgraveEntrance"));
const FName UShadowGodsSliceWorldSubsystem::POI_AshgraveHall(TEXT("POI_AshgraveHall"));
const FName UShadowGodsSliceWorldSubsystem::POI_FerryVale(TEXT("POI_FerryVale"));
const FName UShadowGodsSliceWorldSubsystem::POI_GaleportFerry(TEXT("POI_GaleportFerry"));
const FName UShadowGodsSliceWorldSubsystem::POI_DuskwatchMast(TEXT("POI_DuskwatchMast"));
const FName UShadowGodsSliceWorldSubsystem::POI_AshgraveMast(TEXT("POI_AshgraveMast"));

namespace ShadowGodsSliceRoutes
{
	using namespace ShadowGodsSliceLayout;

	/** Does the leg Start -> End pass through the box (XY)? (Liang-Barsky clipping.) */
	bool SegmentHitsBox(const FVector2D& Start, const FVector2D& End, const FVector2D& Min, const FVector2D& Max)
	{
		const FVector2D Delta = End - Start;
		const double P[4] = { -Delta.X, Delta.X, -Delta.Y, Delta.Y };
		const double Q[4] = { Start.X - Min.X, Max.X - Start.X, Start.Y - Min.Y, Max.Y - Start.Y };
		double Enter = 0.0;
		double Leave = 1.0;
		for (int32 Edge = 0; Edge < 4; ++Edge)
		{
			if (FMath::IsNearlyZero(P[Edge]))
			{
				if (Q[Edge] < 0.0)
				{
					return false; // parallel to this edge and outside it
				}
				continue;
			}
			const double T = Q[Edge] / P[Edge];
			if (P[Edge] < 0.0)
			{
				Enter = FMath::Max(Enter, T);
			}
			else
			{
				Leave = FMath::Min(Leave, T);
			}
			if (Enter > Leave)
			{
				return false;
			}
		}
		return true;
	}

	/**
	 * Walks a ring of waypoints (in angular order) the shorter way, from the point nearest From's
	 * bearing to the one nearest To's - skipping the first if From is already past it, so an agent
	 * that replans on the way keeps going forward.
	 */
	void WalkRing(const FVector2D* Ring, int32 Count, const FVector& From, const FVector& To, TArray<FVector>& OutRoute)
	{
		auto Nearest = [Ring, Count](const FVector& Location)
		{
			const float Bearing = FMath::Atan2(Location.Y, Location.X);
			int32 Best = 0;
			float BestDifference = TNumericLimits<float>::Max();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const float Difference = FMath::Abs(FMath::FindDeltaAngleRadians(Bearing, static_cast<float>(FMath::Atan2(Ring[Index].Y, Ring[Index].X))));
				if (Difference < BestDifference)
				{
					BestDifference = Difference;
					Best = Index;
				}
			}
			return Best;
		};
		int32 First = Nearest(From);
		int32 Steps = (Nearest(To) - First + Count) % Count;
		if (Steps > Count / 2)
		{
			Steps -= Count;
		}
		const int32 Direction = Steps >= 0 ? 1 : -1;
		const float Past = FMath::FindDeltaAngleRadians(static_cast<float>(FMath::Atan2(Ring[First].Y, Ring[First].X)), static_cast<float>(FMath::Atan2(From.Y, From.X)));
		if (Steps != 0 && Past * Direction > 0.f)
		{
			First = ((First + Direction) % Count + Count) % Count;
			Steps -= Direction;
		}
		for (int32 Step = 0; Step <= FMath::Abs(Steps); ++Step)
		{
			OutRoute.Add(FVector(Ring[((First + Step * Direction) % Count + Count) % Count], 100.f));
		}
	}

	/** Does the leg cut through the citadel's crag or its stair? */
	bool HitsCrag(const FVector& From, const FVector& To)
	{
		const float Margin = 110.f;
		const FVector2D A(From), B(To);
		return SegmentHitsBox(A, B, FVector2D(-CastleRockHalfSize - Margin), FVector2D(CastleRockHalfSize + Margin))
			|| SegmentHitsBox(A, B, FVector2D(-StairHalfWidth - 60.f - Margin, StairFootY - Margin), FVector2D(StairHalfWidth + 60.f + Margin, -CastleRockHalfSize));
	}

	/** Legs that would cut through the citadel's crag or its stair go round on the street about it. */
	void AppendRouteAroundCastle(const FVector& From, const FVector& To, TArray<FVector>& OutRoute)
	{
		if (!HitsCrag(From, To))
		{
			return;
		}
		// On the axes and past the corners; on the west, either side of the stair's foot.
		const float R = CastleRingRadius;
		const FVector2D Ring[] = {
			FVector2D(R, 0.f), FVector2D(R, R), FVector2D(0.f, R), FVector2D(-R, R), FVector2D(-R, 0.f), FVector2D(-R, -R),
			FVector2D(-700.f, StairFootY - 180.f), FVector2D(700.f, StairFootY - 180.f), FVector2D(R, -R),
		};
		WalkRing(Ring, UE_ARRAY_COUNT(Ring), From, To, OutRoute);
	}

	bool IsInTown(const FVector& Location)
	{
		return FVector2D(Location).Size() < CityWallApothem;
	}

	/** From a point in the town to the square or the street round the crag, along its main street. */
	void WayToCore(const FVector& Location, TArray<FVector>& OutWay)
	{
		const FVector2D Point(Location);
		if (ShadowGodsSliceTown::IsInTownCore(Point, 100.f))
		{
			return;
		}
		if (FMath::Abs(Point.X) >= FMath::Abs(Point.Y))
		{
			OutWay.Add(FVector(Point.X, 0.f, 100.f));
			OutWay.Add(FVector(FMath::Sign(Point.X) * CastleRingRadius, 0.f, 100.f));
		}
		else if (Point.Y > 0.f)
		{
			OutWay.Add(FVector(0.f, Point.Y, 100.f));
			OutWay.Add(FVector(0.f, CastleRingRadius, 100.f));
		}
		else
		{
			OutWay.Add(FVector(0.f, Point.Y, 100.f));
			OutWay.Add(FVector(0.f, GateSquareY.X + 400.f, 100.f));
		}
	}

	/** Which main street a point off the town's core lies on: 0 north, 1 east, 2 south, 3 west. */
	int32 MainStreetOf(const FVector& Location)
	{
		if (FMath::Abs(Location.X) >= FMath::Abs(Location.Y))
		{
			return Location.X >= 0.f ? 0 : 2;
		}
		return Location.Y >= 0.f ? 1 : 3;
	}

	/** Inside the wall: out along a main street to the middle of town, round the crag, and in along the other. */
	void AppendTownRoute(const FVector& From, const FVector& To, TArray<FVector>& OutRoute)
	{
		// Along one main street: straight there.
		if (!ShadowGodsSliceTown::IsInTownCore(FVector2D(From), 100.f) && !ShadowGodsSliceTown::IsInTownCore(FVector2D(To), 100.f) && MainStreetOf(From) == MainStreetOf(To))
		{
			return;
		}
		TArray<FVector> Out, In;
		WayToCore(From, Out);
		WayToCore(To, In);
		FVector Previous = From;
		for (const FVector& Point : Out)
		{
			if (FVector::Dist2D(Point, Previous) > 50.f)
			{
				OutRoute.Add(Point);
				Previous = Point;
			}
		}
		AppendRouteAroundCastle(Previous, In.Num() > 0 ? In.Last() : To, OutRoute);
		for (int32 Index = In.Num() - 1; Index >= 0; --Index)
		{
			if (FVector::Dist2D(In[Index], To) > 50.f)
			{
				OutRoute.Add(In[Index]);
			}
		}
	}

	/** Outside the wall, a leg that would cross the town goes round it instead. */
	void AppendRouteAroundTown(const FVector& From, const FVector& To, TArray<FVector>& OutRoute)
	{
		const float Clear = CityWallRadius + CityGateTowerRadius + 250.f;
		if (DistanceToSegment(FVector2D::ZeroVector, FVector2D(From), FVector2D(To)) > Clear)
		{
			return;
		}
		const float Radius = CityWallRadius + 1150.f;
		FVector2D Ring[8];
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const float Angle = Index * PI * 0.25f;
			Ring[Index] = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
		}
		WalkRing(Ring, 8, From, To, OutRoute);
	}

	/** Waypoints between From and To (exclusive): through a gate when the leg enters or leaves the town. */
	void AppendLeg(const FVector& From, const FVector& To, TArray<FVector>& OutRoute)
	{
		const bool bFromIn = IsInTown(From);
		const bool bToIn = IsInTown(To);
		if (bFromIn && bToIn)
		{
			AppendTownRoute(From, To, OutRoute);
			return;
		}
		if (!bFromIn && !bToIn)
		{
			AppendRouteAroundTown(From, To, OutRoute);
			return;
		}
		const FVector2D Gates[] = { FVector2D(1.f, 0.f), FVector2D(0.f, 1.f), FVector2D(-1.f, 0.f), FVector2D(0.f, -1.f) };
		const FVector& InPoint = bFromIn ? From : To;
		const FVector& OutPoint = bFromIn ? To : From;
		FVector2D Best = Gates[0];
		double BestTrip = TNumericLimits<double>::Max();
		for (const FVector2D& Gate : Gates)
		{
			const double Trip = FVector2D::Distance(FVector2D(InPoint), Gate * CityWallApothem) + FVector2D::Distance(Gate * CityWallApothem, FVector2D(OutPoint));
			if (Trip < BestTrip)
			{
				BestTrip = Trip;
				Best = Gate;
			}
		}
		const FVector Inner(Best * (CityWallApothem - 900.f), 100.f);
		const FVector Outer(Best * (CityWallApothem + 1000.f), 100.f);
		// An agent already between the two gate points heads on, not back to the first.
		const float GateLength = FVector::Dist2D(Inner, Outer);
		if (bFromIn)
		{
			if (FVector::Dist2D(From, Outer) >= GateLength)
			{
				AppendTownRoute(From, Inner, OutRoute);
				OutRoute.Add(Inner);
			}
			OutRoute.Add(Outer);
		}
		else
		{
			if (FVector::Dist2D(From, Inner) >= GateLength)
			{
				OutRoute.Add(Outer);
			}
			OutRoute.Add(Inner);
			AppendTownRoute(Inner, To, OutRoute);
		}
	}

	/** How far a leg keeps from a mooring mast's centre: its collision, a body and a little room. */
	constexpr float MastClearance = MooringMastRadius + 70.f;

	/** The mast the leg From -> To would walk into (neither end being beside it), if any. */
	const FMooringMast* FindMastInWay(const TArray<FMooringMast>& Masts, const FVector& From, const FVector& To)
	{
		for (const FMooringMast& Mast : Masts)
		{
			if (DistanceToSegment(Mast.Center, FVector2D(From), FVector2D(To)) < MastClearance
				&& FVector2D::Distance(FVector2D(From), Mast.Center) > MastClearance && FVector2D::Distance(FVector2D(To), Mast.Center) > MastClearance)
			{
				return &Mast;
			}
		}
		return nullptr;
	}

	/** Waypoints between From and To (exclusive) round a mast in the way: two, on the side the leg passes. */
	void AppendRouteAroundMasts(const TArray<FMooringMast>& Masts, const FVector& From, const FVector& To, TArray<FVector>& OutRoute)
	{
		const FMooringMast* Mast = FindMastInWay(Masts, From, To);
		if (!Mast)
		{
			return;
		}
		const FVector2D A(From), B(To);
		const FVector2D Along = (B - A).GetSafeNormal();
		const double T = FMath::Clamp(FVector2D::DotProduct(Mast->Center - A, B - A) / FMath::Max((B - A).SizeSquared(), 1.0), 0.0, 1.0);
		FVector2D Out = (A + (B - A) * T - Mast->Center).GetSafeNormal();
		if (Out.IsNearlyZero())
		{
			Out = FVector2D(-Along.Y, Along.X);
		}
		const float Reach = (MastClearance + 140.f) * 0.75f;
		for (const FVector2D& Corner : { Mast->Center + (Out - Along) * Reach, Mast->Center + (Out + Along) * Reach })
		{
			OutRoute.Add(FVector(Corner, GetGroundHeight(Corner) + 100.f));
		}
	}
}

bool UShadowGodsSliceWorldSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UShadowGodsSliceWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	using namespace ShadowGodsSliceLayout;
	PointsOfInterest.Add(POI_PlayerStart, FVector(0.f, -11500.f, 100.f));
	// Millhaven's square lies before the citadel's stair, at the end of the western main street.
	PointsOfInterest.Add(POI_Millhaven, FVector(0.f, -3900.f, 100.f));
	PointsOfInterest.Add(POI_MillhavenShrine, FVector(-1450.f, -4300.f, 100.f));
	PointsOfInterest.Add(POI_Herald, FVector(-760.f, -3350.f, 100.f));
	PointsOfInterest.Add(POI_Trader, StallCenter + FVector(0.f, -200.f, 100.f));
	PointsOfInterest.Add(POI_SunkenField, FVector(SunkenFieldCenter, 100.f));
	PointsOfInterest.Add(POI_Thornhollow, FVector(0.f, 14000.f, 100.f));
	PointsOfInterest.Add(POI_ThornhollowClearing, FVector(RoadEastEnd, 100.f));
	PointsOfInterest.Add(POI_Duskwatch, FVector(RampStartX - 300.f, 0.f, 100.f));
	PointsOfInterest.Add(POI_DuskwatchTop, TowerPlatformCenter + FVector(0.f, 0.f, TowerPlatformHeight + 100.f));
	PointsOfInterest.Add(POI_AshgraveEntrance, FVector(BarrowNorthX + 400.f, 0.f, 100.f));
	PointsOfInterest.Add(POI_AshgraveHall, FVector(BarrowNorthX - 2000.f, 0.f, 100.f));
	// The landings at the Vale's mooring masts; Galeport's points of interest come from its plan.
	for (const TPair<FName, FMooringMast>& Mast : { TPair<FName, FMooringMast>(POI_FerryVale, GetFerryMast()),
		TPair<FName, FMooringMast>(POI_DuskwatchMast, GetDuskwatchMast()), TPair<FName, FMooringMast>(POI_AshgraveMast, GetAshgraveMast()) })
	{
		const FVector2D Landing = Mast.Value.LandingSpot();
		PointsOfInterest.Add(Mast.Key, FVector(Landing, GetGroundHeight(Landing) + 100.f));
	}
	for (const TPair<FName, FVector>& Place : ShadowGodsGaleport::GetPlan().Places)
	{
		PointsOfInterest.Add(Place.Key, Place.Value);
	}

	ActorsInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(this, &UShadowGodsSliceWorldSubsystem::HandleActorsInitialized);

	// World subsystems initialize before UWorld::InitWorld creates the navigation system, so this
	// is the moment to make the world use UShadowGodsNavigationSystem (it behaves exactly like the
	// stock system, plus runtime bounds). Maps saved before the project setting existed still
	// reference the stock class in their WorldSettings.
	if (UWorld* World = GetWorld())
	{
		if (AWorldSettings* WorldSettings = World->GetWorldSettings(false, false))
		{
			// A fresh module config picks up the project's navigation system class and copies that
			// class's settings (bAllowClientSideNavigation -> create on clients); the one saved in
			// the map still carries the stock class's values.
			UNavigationSystemModuleConfig* NavigationConfig = NewObject<UNavigationSystemModuleConfig>(WorldSettings);
			if (NavigationConfig->NavigationSystemClass.ResolveClass() != UShadowGodsNavigationSystem::StaticClass())
			{
				NavigationConfig->NavigationSystemClass = FSoftClassPath(UShadowGodsNavigationSystem::StaticClass());
			}
			WorldSettings->SetNavigationSystemConfigOverride(NavigationConfig);
		}
	}
}

void UShadowGodsSliceWorldSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldInitializedActors.Remove(ActorsInitializedHandle);
	Super::Deinitialize();
}

void UShadowGodsSliceWorldSubsystem::HandleActorsInitialized(const FActorsInitializedParams& Params)
{
	if (Params.World == GetWorld())
	{
		EnsureBuilt();
	}
}

bool UShadowGodsSliceWorldSubsystem::ShouldBuildForWorld(const UWorld& World) const
{
	if (FParse::Param(FCommandLine::Get(), TEXT("NoShadowGodsSlice")))
	{
		return false;
	}

	// Automation tests build their own minimal worlds (see Private/Tests).
	if (World.GetName().StartsWith(TEXT("ShadowGodsUnitTest")))
	{
		return false;
	}

	// An authored level (anything with a PlayerStart) owns its own layout. The editor's temporary
	// start for Play-In-Editor "spawn at current camera location" (APlayerStartPIE) doesn't count.
	for (TActorIterator<APlayerStart> It(const_cast<UWorld*>(&World)); It; ++It)
	{
		if (!It->IsA<APlayerStartPIE>())
		{
			UE_LOG(LogShadowGods, Log, TEXT("Slice builder: map '%s' has its own PlayerStart (%s); not building the runtime slice."), *World.GetMapName(), *It->GetName());
			return false;
		}
	}
	return true;
}

bool UShadowGodsSliceWorldSubsystem::GetPointOfInterest(FName PointID, FVector& OutLocation) const
{
	if (const FVector* Found = PointsOfInterest.Find(PointID))
	{
		OutLocation = *Found;
		return true;
	}
	return false;
}

void UShadowGodsSliceWorldSubsystem::GetRoute(const FVector& From, FName Goal, TArray<FVector>& OutRoute) const
{
	OutRoute.Reset();
	FVector GoalLocation;
	if (GetPointOfInterest(Goal, GoalLocation))
	{
		GetRouteToLocation(From, GoalLocation, OutRoute);
	}
}

void UShadowGodsSliceWorldSubsystem::GetRouteToLocation(const FVector& From, const FVector& GoalLocation, TArray<FVector>& OutRoute) const
{
	using namespace ShadowGodsSliceLayout;
	OutRoute.Reset();

	// Galeport, up on Greyspire, has its own streets; the ferry joins it to the Vale. A route between
	// the two runs to the ferry master's landing, then on from the other landing (the agent takes
	// the ferry there).
	const bool bFromSummit = ShadowGodsGaleport::IsOnGaleport(From);
	const bool bGoalSummit = ShadowGodsGaleport::IsOnGaleport(GoalLocation);
	if (bFromSummit || bGoalSummit)
	{
		const FVector ValeLanding = PointsOfInterest.FindRef(POI_FerryVale);
		const FVector SummitLanding = PointsOfInterest.FindRef(POI_GaleportFerry);
		TArray<FVector> Rest;
		if (bFromSummit && bGoalSummit)
		{
			ShadowGodsGaleport::GetRoute(From, GoalLocation, OutRoute);
		}
		else if (bFromSummit)
		{
			ShadowGodsGaleport::GetRoute(From, SummitLanding, OutRoute);
			OutRoute.Add(ValeLanding);
			GetRouteToLocation(ValeLanding, GoalLocation, Rest);
			OutRoute.Append(Rest);
		}
		else
		{
			GetRouteToLocation(From, ValeLanding, OutRoute);
			OutRoute.Add(SummitLanding);
			ShadowGodsGaleport::GetRoute(SummitLanding, GoalLocation, Rest);
			OutRoute.Append(Rest);
		}
		return;
	}

	auto InsideBarrow = [](const FVector& Location)
	{
		return Location.X < BarrowNorthX && Location.X > BarrowSouthX && FMath::Abs(Location.Y) < BarrowHalfWidth;
	};
	auto OnTower = [](const FVector& Location)
	{
		return Location.Z > TowerPlatformHeight * 0.5f
			|| (FMath::Abs(Location.X - TowerPlatformCenter.X) < TowerPlatformHalfSize && FMath::Abs(Location.Y) < TowerPlatformHalfSize);
	};

	const FVector BarrowDoorOutside(BarrowNorthX + 300.f, 0.f, 100.f);
	const FVector BarrowDoorInside(BarrowNorthX - 300.f, 0.f, 100.f);
	const FVector InnerDoorNorth(BarrowInnerX + 250.f, 0.f, 100.f);
	const FVector InnerDoorSouth(BarrowInnerX - 250.f, 0.f, 100.f);
	// The side chamber off the antechamber, behind its wall, with its own doorway.
	auto InSideChamber = [&InsideBarrow](const FVector& Location)
	{
		return InsideBarrow(Location) && Location.X > BarrowInnerX && Location.Y > BarrowSideWallY;
	};
	const float SideDoorX = (BarrowSideChamberX.X + BarrowSideChamberX.Y) * 0.5f;
	const FVector SideDoorInside(SideDoorX, BarrowSideWallY + 250.f, 100.f);
	const FVector SideDoorOutside(SideDoorX, BarrowSideWallY - 250.f, 100.f);
	const FVector RampBottom(RampStartX - 200.f, 0.f, 100.f);
	const FVector RampTop(TowerPlatformCenter.X - TowerPlatformHalfSize + 150.f, 0.f, TowerPlatformHeight + 100.f);

	// Leaving the barrow or tower first, through their single openings (out of the side chamber first).
	if (InSideChamber(From) && !InSideChamber(GoalLocation))
	{
		OutRoute.Add(SideDoorInside);
		OutRoute.Add(SideDoorOutside);
	}
	if (InsideBarrow(From) && !InsideBarrow(GoalLocation))
	{
		if (From.X < BarrowInnerX)
		{
			OutRoute.Add(InnerDoorSouth);
			OutRoute.Add(InnerDoorNorth);
		}
		OutRoute.Add(BarrowDoorInside);
		OutRoute.Add(BarrowDoorOutside);
	}
	if (OnTower(From) && !OnTower(GoalLocation))
	{
		OutRoute.Add(RampTop);
		OutRoute.Add(RampBottom);
	}

	// Entering them.
	if (InsideBarrow(GoalLocation) && !InsideBarrow(From))
	{
		OutRoute.Add(BarrowDoorOutside);
		OutRoute.Add(BarrowDoorInside);
		if (GoalLocation.X < BarrowInnerX)
		{
			OutRoute.Add(InnerDoorNorth);
			OutRoute.Add(InnerDoorSouth);
		}
	}
	else if (InsideBarrow(GoalLocation) && InsideBarrow(From) && (From.X < BarrowInnerX) != (GoalLocation.X < BarrowInnerX))
	{
		OutRoute.Add(From.X < BarrowInnerX ? InnerDoorSouth : InnerDoorNorth);
		OutRoute.Add(From.X < BarrowInnerX ? InnerDoorNorth : InnerDoorSouth);
	}
	if (InSideChamber(GoalLocation) && !InSideChamber(From))
	{
		OutRoute.Add(SideDoorOutside);
		OutRoute.Add(SideDoorInside);
	}
	if (OnTower(GoalLocation) && !OnTower(From))
	{
		OutRoute.Add(RampBottom);
		OutRoute.Add(RampTop);
	}

	OutRoute.Add(GoalLocation);

	// Millhaven is walled: legs into or out of town go through the gate on the nearest road, legs
	// through the streets follow the main streets and go round the citadel's crag.
	TArray<FVector> Direct = MoveTemp(OutRoute);
	OutRoute.Reset();
	FVector Previous = From;
	for (const FVector& Point : Direct)
	{
		ShadowGodsSliceRoutes::AppendLeg(Previous, Point, OutRoute);
		OutRoute.Add(Point);
		Previous = Point;
	}

	// Legs across the square that would clip a stall, a cart, the fountain or the shrine go by its
	// open middle instead. Only those legs: the route stays the same, or shortens, when an agent
	// replans from wherever it has got to (a detour on every replan sent it back and forth).
	const FVector SquareMiddle(0.f, -3900.f, 100.f);
	auto Blocked = [this](const FVector& A, const FVector& B)
	{
		const FVector2D Start(A), End(B);
		for (const FShadowGodsSliceArtLayout::FPlacement& Stall : ArtLayout.Stalls)
		{
			const FVector2D Half(StallSize.X * 0.5f + 45.f, StallSize.Y * 0.5f + 45.f);
			const FVector2D Center(Stall.Location);
			if (ShadowGodsSliceRoutes::SegmentHitsBox(Start, End, Center - Half, Center + Half))
			{
				return true;
			}
		}
		for (const FShadowGodsSliceArtLayout::FPlacement& Prop : ArtLayout.FarmProps)
		{
			if (Prop.Size == 1.f && DistanceToSegment(FVector2D(Prop.Location), Start, End) < 240.f)
			{
				return true; // a cart
			}
		}
		const FVector Shrine = PointsOfInterest.FindRef(POI_MillhavenShrine) + ShrinePillarOffset;
		return DistanceToSegment(FVector2D(FountainCenter), Start, End) < FountainRadius + 80.f
			|| DistanceToSegment(FVector2D(Shrine), Start, End) < 110.f;
	};
	TArray<FVector> Legs = MoveTemp(OutRoute);
	OutRoute.Reset();
	Previous = From;
	for (const FVector& Point : Legs)
	{
		const bool bCore = ShadowGodsSliceTown::IsInTownCore(FVector2D(Previous), 100.f) && ShadowGodsSliceTown::IsInTownCore(FVector2D(Point), 100.f);
		if (bCore && FVector::Dist2D(Previous, SquareMiddle) > 50.f && FVector::Dist2D(Point, SquareMiddle) > 50.f && Blocked(Previous, Point))
		{
			ShadowGodsSliceRoutes::AppendRouteAroundCastle(Previous, SquareMiddle, OutRoute);
			OutRoute.Add(SquareMiddle);
			ShadowGodsSliceRoutes::AppendRouteAroundCastle(SquareMiddle, Point, OutRoute);
		}
		OutRoute.Add(Point);
		Previous = Point;
	}

	// Out in the Vale, legs that would walk into a mooring mast go round it.
	const TArray<FMooringMast> Masts = GetMooringMasts();
	Legs = MoveTemp(OutRoute);
	OutRoute.Reset();
	Previous = From;
	for (const FVector& Point : Legs)
	{
		ShadowGodsSliceRoutes::AppendRouteAroundMasts(Masts, Previous, Point, OutRoute);
		OutRoute.Add(Point);
		Previous = Point;
	}

	// An agent replanning on the way may already be past the first waypoints (a street's end, a
	// gate): drop those it has passed when the way on is clear, so it never turns back for them.
	// The tower's ramp is only climbed from its foot: beside it, the ramp's side is a wall.
	auto BesideRamp = [&RampTop](const FVector& Location, const FVector& Next)
	{
		return FVector::Dist2D(Next, RampTop) < 1.f && FMath::Abs(Location.Y) > RampHalfWidth - 40.f;
	};
	while (OutRoute.Num() > 1 && FVector::Dist2D(From, OutRoute[1]) < FVector::Dist2D(OutRoute[0], OutRoute[1])
		&& !ShadowGodsSliceRoutes::HitsCrag(From, OutRoute[1]) && !Blocked(From, OutRoute[1]) && !BesideRamp(From, OutRoute[1])
		&& !ShadowGodsSliceRoutes::FindMastInWay(Masts, From, OutRoute[1]))
	{
		OutRoute.RemoveAt(0);
	}
}

void UShadowGodsSliceWorldSubsystem::EnsureBuilt()
{
	UWorld* World = GetWorld();
	if (bBuilt || !World)
	{
		return;
	}
	bBuilt = true;

	if (!ShouldBuildForWorld(*World))
	{
		return;
	}
	bSliceActive = true;

	CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	ConeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	BaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!CubeMesh || !CylinderMesh || !SphereMesh || !ConeMesh)
	{
		UE_LOG(LogShadowGods, Error, TEXT("Slice builder: engine basic shapes are missing; cannot build the vertical slice."));
		return;
	}

	UE_LOG(LogShadowGods, Log, TEXT("Building the Emberfall Vale vertical slice at runtime (map '%s' has no PlayerStart)."), *World->GetMapName());

	// Purely cosmetic blocks (roofs, canopies, the keep) are only worth spawning when nothing
	// dresses the blockout: not on a dedicated server, nor when the art layer replaces the look.
	const UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(this);
	bBlockoutLook = World->GetNetMode() != NM_DedicatedServer && !(Art && Art->IsAvailable());

	const double StartSeconds = FPlatformTime::Seconds();
	BuildGeometry();
	UE_LOG(LogShadowGods, Log, TEXT("Slice builder: blockout built (%d blocks) in %.2f s."), BlockoutActors.Num(), FPlatformTime::Seconds() - StartSeconds);

	// The navmesh covers the walled playable area (see UShadowGodsNavigationSystem).
	if (UShadowGodsNavigationSystem* Navigation = Cast<UShadowGodsNavigationSystem>(FNavigationSystem::GetCurrent<UNavigationSystemV1>(World)))
	{
		const float Extent = ShadowGodsSliceLayout::GroundHalfExtent;
		// Up to Greyspire's summit (Galeport) and its crag.
		Navigation->RegisterRuntimeBounds(FBox(FVector(-Extent, -Extent, -200.f), FVector(Extent, Extent, ShadowGodsSliceLayout::GaleportHeight + 3000.f)));
	}
	else if (World->GetNetMode() != NM_Client)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("Slice builder: the navigation system is not UShadowGodsNavigationSystem - AI will steer without a navmesh."));
	}
	else
	{
		UE_LOG(LogShadowGods, Log, TEXT("Slice builder: no client navigation system (class allows client navigation: %d, current: %s)."),
			GetDefault<UShadowGodsNavigationSystem>()->ShouldAllowClientSideNavigation() ? 1 : 0,
			*GetNameSafe(FNavigationSystem::GetCurrent<UNavigationSystemBase>(World)));
	}

	if (World->GetNetMode() != NM_DedicatedServer)
	{
		BuildLighting();
		BuildArt();
	}
	if (World->GetNetMode() != NM_Client)
	{
		SpawnGameplayActors();
	}
}

void UShadowGodsSliceWorldSubsystem::BuildArt()
{
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(this);
	if (!Art || !Art->IsAvailable())
	{
		return;
	}

	const double StartSeconds = FPlatformTime::Seconds();
	FShadowGodsSliceArt Builder(*GetWorld(), *Art, ArtLayout, PointsOfInterest);
	const int32 Triangles = Builder.Build();

	// The blockout stays for collision and navigation; only its look is replaced.
	for (const TWeakObjectPtr<AActor>& Block : BlockoutActors)
	{
		if (AActor* Actor = Block.Get())
		{
			Actor->ForEachComponent<UPrimitiveComponent>(false, [](UPrimitiveComponent* Component) { Component->SetVisibility(false); });
		}
	}
	UE_LOG(LogShadowGods, Display, TEXT("Art: dressed the slice (%d triangles) in %.2f s."), Triangles, FPlatformTime::Seconds() - StartSeconds);
}

UMaterialInstanceDynamic* UShadowGodsSliceWorldSubsystem::GetColorMaterial(const FLinearColor& Color)
{
	if (!BaseMaterial || GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}

	const uint32 Key = Color.ToFColor(true).ToPackedARGB();
	if (TObjectPtr<UMaterialInstanceDynamic>* Found = MaterialCache.Find(Key))
	{
		return *Found;
	}

	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	Material->SetVectorParameterValue(TEXT("Color"), Color);
	MaterialCache.Add(Key, Material);
	return Material;
}

AStaticMeshActor* UShadowGodsSliceWorldSubsystem::SpawnBlock(UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color, bool bCollision)
{
	// Deferred so mesh, scale and collision are set before the component registers: the blocks
	// stay Static. Movable bases made the server send player positions relative to the floor
	// actor, which each machine spawns on its own - clients couldn't resolve it and ignored every
	// movement correction (found by the multiplayer autoplay test).
	const FTransform Transform(Rotation, Location, Scale);
	AStaticMeshActor* Actor = GetWorld()->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Actor)
	{
		return nullptr;
	}

	UStaticMeshComponent* Component = Actor->GetStaticMeshComponent();
	Component->SetMobility(EComponentMobility::Static);
	Component->SetStaticMesh(Mesh);
	if (UMaterialInstanceDynamic* Material = GetColorMaterial(Color))
	{
		Component->SetMaterial(0, Material);
	}
	if (!bCollision)
	{
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
	}
	Actor->SetFlags(RF_Transient);
	Actor->FinishSpawning(Transform);
	BlockoutActors.Add(Actor);
	return Actor;
}

AStaticMeshActor* UShadowGodsSliceWorldSubsystem::SpawnCosmetic(UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color)
{
	return bBlockoutLook ? SpawnBlock(Mesh, Location, Rotation, Scale, Color, false) : nullptr;
}

AStaticMeshActor* UShadowGodsSliceWorldSubsystem::SpawnBox(const FVector& Center, const FVector& Size, const FLinearColor& Color, float Yaw)
{
	// The engine cube is 100 cm with its pivot at the centre.
	return SpawnBlock(CubeMesh, Center, FRotator(0.f, Yaw, 0.f), Size / 100.f, Color);
}

void UShadowGodsSliceWorldSubsystem::SpawnWallSegment(const FVector& From, const FVector& To, float Height, float Thickness, const FLinearColor& Color, uint8 Kind)
{
	const FVector Delta = To - From;
	const float Length = Delta.Size2D();
	if (Length < 1.f)
	{
		return;
	}
	ArtLayout.Walls.Add({ From, To, Height, Thickness, static_cast<FShadowGodsSliceArtLayout::EWallKind>(Kind) });
	const FVector Center = (From + To) * 0.5f + FVector(0.f, 0.f, Height * 0.5f);
	SpawnBox(Center, FVector(Length, Thickness, Height), Color, Delta.Rotation().Yaw);
}

void UShadowGodsSliceWorldSubsystem::SpawnRamp(const FVector2D& Foot, const FVector2D& Head, float HalfWidth, float Rise, float Lift, const FLinearColor& Color, float BaseZ)
{
	// A solid wedge, not a thin slab: with a slab, characters could walk underneath its upper end
	// and get wedged (found by autoplay). The box is thick enough that its underside sits below the
	// ground everywhere; only its top face is exposed. Lift raises the top face (balustrades).
	const FVector2D Delta = Head - Foot;
	const float Run = static_cast<float>(Delta.Size());
	const FVector2D Along = Delta / FMath::Max(Run, 1.f);
	const float Length = FMath::Sqrt(Run * Run + Rise * Rise);
	const float Pitch = FMath::Atan2(Rise, Run);
	const float Thickness = 600.f;
	const FVector SurfaceCenter(FVector2D((Foot + Head) * 0.5f), BaseZ + Rise * 0.5f);
	const FVector SurfaceNormal(-FMath::Sin(Pitch) * Along.X, -FMath::Sin(Pitch) * Along.Y, FMath::Cos(Pitch));
	SpawnBlock(CubeMesh, SurfaceCenter + SurfaceNormal * (Lift - Thickness * 0.5f), FRotator(FMath::RadiansToDegrees(Pitch), FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)), 0.f),
		FVector(Length / 100.f + 0.4f, HalfWidth * 2.f / 100.f, Thickness / 100.f), Color);
}

void UShadowGodsSliceWorldSubsystem::BuildTerrainCollision()
{
	using namespace ShadowGodsSliceLayout;

	// The hills: collision (and, with the blockout look, a visible ground) in chunks, so each
	// navmesh tile only gathers the few triangles near it. Level chunks are left to the ground slab.
	const float Chunk = 6000.f;
	const float Cell = 300.f;
	const int32 Cells = FMath::RoundToInt(Chunk / Cell);
	UMaterialInterface* Ground = GetColorMaterial(GroundColor);
	int32 Chunks = 0;
	for (float X0 = -GroundHalfExtent; X0 < GroundHalfExtent - 1.f; X0 += Chunk)
	{
		for (float Y0 = -GroundHalfExtent; Y0 < GroundHalfExtent - 1.f; Y0 += Chunk)
		{
			float Highest = 0.f;
			for (int32 IX = 0; IX <= Cells; ++IX)
			{
				for (int32 IY = 0; IY <= Cells; ++IY)
				{
					Highest = FMath::Max(Highest, GetGroundHeight(FVector2D(X0 + IX * Cell, Y0 + IY * Cell)));
				}
			}
			if (Highest < 1.f)
			{
				continue;
			}

			FShadowGodsMeshBuilder Builder;
			Builder.AddGrid(TEXT("Ground"), FVector2D(X0, Y0), FVector2D(X0 + Chunk, Y0 + Chunk), Cells, Cells,
				[](const FVector2D& Point) { return GetGroundHeight(Point); }, [](const FVector2D&) { return FColor::White; });

			FActorSpawnParameters Params;
			Params.ObjectFlags |= RF_Transient;
			AActor* Actor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
			if (!Actor)
			{
				continue;
			}
			UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Actor, TEXT("Hills"));
			// Static, like every other floor (see SpawnBlock).
			Mesh->SetMobility(EComponentMobility::Static);
			Mesh->bUseComplexAsSimpleCollision = true;
			Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Mesh->SetCastShadow(false);
			Mesh->SetVisibility(bBlockoutLook);
			Actor->SetRootComponent(Mesh);
			Builder.Commit(Mesh, [Ground](FName) { return Ground; }, true);
			Mesh->RegisterComponent();
			BlockoutActors.Add(Actor);
			++Chunks;
		}
	}
	UE_LOG(LogShadowGods, Log, TEXT("Slice builder: %d hill chunks with collision."), Chunks);
}

void UShadowGodsSliceWorldSubsystem::BuildGeometry()
{
	using namespace ShadowGodsSliceLayout;

	// --- Ground, hills and the edge of the world -----------------------------------------------
	SpawnBox(FVector(0.f, 0.f, -50.f), FVector(GroundHalfExtent * 2.f, GroundHalfExtent * 2.f, 100.f), GroundColor);
	BuildTerrainCollision();
	const float E = GroundHalfExtent;
	const uint8 Boundary = static_cast<uint8>(FShadowGodsSliceArtLayout::EWallKind::Boundary);
	SpawnWallSegment(FVector(-E, -E, 0.f), FVector(E, -E, 0.f), BoundaryWallHeight, BoundaryWallThickness, DarkStoneColor, Boundary);
	SpawnWallSegment(FVector(E, -E, 0.f), FVector(E, E, 0.f), BoundaryWallHeight, BoundaryWallThickness, DarkStoneColor, Boundary);
	SpawnWallSegment(FVector(E, E, 0.f), FVector(-E, E, 0.f), BoundaryWallHeight, BoundaryWallThickness, DarkStoneColor, Boundary);
	SpawnWallSegment(FVector(-E, E, 0.f), FVector(-E, -E, 0.f), BoundaryWallHeight, BoundaryWallThickness, DarkStoneColor, Boundary);

	// Dirt roads (visual only) out of the town's gates.
	SpawnCosmetic(CubeMesh, FVector(0.f, (RoadWestEnd.Y - CityWallApothem) * 0.5f, 1.f), FRotator::ZeroRotator, FVector(RoadHalfWidth / 50.f, (-CityWallApothem - RoadWestEnd.Y) / 100.f, 0.02f), PathColor);
	SpawnCosmetic(CubeMesh, FVector(0.f, (RoadEastEnd.Y + CityWallApothem) * 0.5f, 1.f), FRotator::ZeroRotator, FVector(RoadHalfWidth / 50.f, (RoadEastEnd.Y - CityWallApothem) / 100.f, 0.02f), PathColor);
	SpawnCosmetic(CubeMesh, FVector((RoadNorthEnd.X + CityWallApothem) * 0.5f, 0.f, 1.f), FRotator::ZeroRotator, FVector((RoadNorthEnd.X - CityWallApothem) / 100.f, RoadHalfWidth / 50.f, 0.02f), PathColor);
	SpawnCosmetic(CubeMesh, FVector((RoadSouthEnd.X - CityWallApothem) * 0.5f, 0.f, 1.f), FRotator::ZeroRotator, FVector((-CityWallApothem - RoadSouthEnd.X) / 100.f, RoadHalfWidth / 50.f, 0.02f), PathColor);

	BuildCitadel();
	BuildTown();
	BuildOutskirts();
	BuildGaleport();

	// --- The Sunken Field: graves and broken pillars ----------------------------------------
	FRandomStream FieldRandom(1201);
	for (int32 Index = 0; Index < 70; ++Index)
	{
		const FVector2D Unit = FVector2D(FieldRandom.FRandRange(-1.f, 1.f), FieldRandom.FRandRange(-1.f, 1.f));
		if (Unit.SizeSquared() > 1.f)
		{
			continue;
		}
		const FVector Spot(SunkenFieldCenter + Unit * SunkenFieldRadii, 0.f);
		if (FMath::Abs(Spot.Y) < 380.f)
		{
			continue; // keep the road clear
		}
		if (Index % 5 == 0)
		{
			const float Height = FieldRandom.FRandRange(150.f, 380.f);
			if (const AStaticMeshActor* Pillar = SpawnBlock(CylinderMesh, Spot + FVector(0.f, 0.f, Height * 0.5f), FRotator(FieldRandom.FRandRange(-8.f, 8.f), 0.f, FieldRandom.FRandRange(-8.f, 8.f)), FVector(0.9f, 0.9f, Height / 100.f), StoneColor))
			{
				ArtLayout.Pillars.Add({ Spot, Pillar->GetActorRotation(), Height, 45.f });
			}
		}
		else
		{
			if (const AStaticMeshActor* Grave = SpawnBox(Spot + FVector(0.f, 0.f, 45.f), FVector(40.f, 110.f, 90.f), GraveColor, FieldRandom.FRandRange(-25.f, 25.f)))
			{
				ArtLayout.Graves.Add({ Spot, Grave->GetActorRotation(), 90.f, 0.f });
			}
		}
	}

	// --- Trees: Thornhollow Wood, with a path to the Alpha's clearing; copses in open country ---
	FRandomStream WoodRandom(4242);
	const FVector2D Clearing(RoadEastEnd);
	auto Plant = [this](const FVector2D& Spot, float TrunkHeight, float CanopySize, int32 Index)
	{
		const float Ground = GetGroundHeight(Spot);
		SpawnBlock(CylinderMesh, FVector(Spot, Ground + TrunkHeight * 0.5f - 60.f), FRotator::ZeroRotator, FVector(0.6f, 0.6f, (TrunkHeight + 120.f) / 100.f), TrunkColor);
		SpawnCosmetic(SphereMesh, FVector(Spot, Ground + TrunkHeight + CanopySize * 30.f), FRotator::ZeroRotator, FVector(CanopySize), (Index % 3 == 0) ? CanopyColorAlt : CanopyColor);
		ArtLayout.Trees.Add({ FVector(Spot, Ground), FRotator::ZeroRotator, TrunkHeight, CanopySize * 50.f });
	};
	for (int32 Index = 0; Index < 620; ++Index)
	{
		const FVector2D Spot(WoodRandom.FRandRange(-ForestHalfWidth, ForestHalfWidth), WoodRandom.FRandRange(ForestStartY, GroundHalfExtent - 250.f));
		const float TrunkHeight = WoodRandom.FRandRange(450.f, 800.f);
		const float CanopySize = WoodRandom.FRandRange(2.6f, 4.0f);
		const bool bOnPath = FMath::Abs(Spot.X) < 520.f;
		const bool bInClearing = FVector2D::Distance(Spot, Clearing) < 1000.f;
		// The wood thins out towards its western edge and its sides.
		const bool bThinned = (Spot.Y < ForestStartY + 1800.f || FMath::Abs(Spot.X) > ForestHalfWidth - 1200.f) && WoodRandom.FRand() < 0.45f;
		if (!bOnPath && !bInClearing && !bThinned)
		{
			Plant(Spot, TrunkHeight, CanopySize, Index);
		}
	}
	for (int32 Copse = 0; Copse < 48; ++Copse)
	{
		const FVector2D Center(WoodRandom.FRandRange(-GroundHalfExtent + 1500.f, GroundHalfExtent - 1500.f), WoodRandom.FRandRange(-GroundHalfExtent + 1500.f, ForestStartY - 1000.f));
		const int32 Count = WoodRandom.RandRange(3, 8);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector2D Spot = Center + FVector2D(WoodRandom.FRandRange(-900.f, 900.f), WoodRandom.FRandRange(-900.f, 900.f));
			const float TrunkHeight = WoodRandom.FRandRange(420.f, 720.f);
			const float CanopySize = WoodRandom.FRandRange(2.4f, 3.6f);
			if (IsOpenCountry(Spot, 500.f))
			{
				Plant(Spot, TrunkHeight, CanopySize, Copse * 10 + Index);
			}
		}
	}

	// --- Duskwatch Tower: platform, ramp, broken tower -------------------------------------
	SpawnBox(TowerPlatformCenter + FVector(0.f, 0.f, TowerPlatformHeight * 0.5f), FVector(TowerPlatformHalfSize * 2.f, TowerPlatformHalfSize * 2.f, TowerPlatformHeight), StoneColor);
	SpawnRamp(FVector2D(RampStartX, 0.f), FVector2D(TowerPlatformCenter.X - TowerPlatformHalfSize, 0.f), RampHalfWidth, TowerPlatformHeight, 0.f, DarkStoneColor);
	SpawnBlock(CylinderMesh, TowerPlatformCenter + FVector(300.f, 300.f, TowerPlatformHeight + 600.f), FRotator::ZeroRotator, FVector(4.f, 4.f, 12.f), DarkStoneColor);
	// Parapets (low, so casters stay visible) on three sides.
	const float P = TowerPlatformHalfSize;
	const FVector PC = TowerPlatformCenter + FVector(0.f, 0.f, TowerPlatformHeight);
	const uint8 Parapet = static_cast<uint8>(FShadowGodsSliceArtLayout::EWallKind::Parapet);
	SpawnWallSegment(PC + FVector(P, -P, 0.f), PC + FVector(P, P, 0.f), ParapetHeight, 40.f, DarkStoneColor, Parapet);
	SpawnWallSegment(PC + FVector(-P, P, 0.f), PC + FVector(P, P, 0.f), ParapetHeight, 40.f, DarkStoneColor, Parapet);
	SpawnWallSegment(PC + FVector(-P, -P, 0.f), PC + FVector(P, -P, 0.f), ParapetHeight, 40.f, DarkStoneColor, Parapet);

	// --- Ashgrave Barrow: walled rooms with single doorways ---------------------------------
	const float W = BarrowHalfWidth;
	const float H = BarrowWallHeight;
	const float D = DoorHalfWidth;
	const uint8 Barrow = static_cast<uint8>(FShadowGodsSliceArtLayout::EWallKind::Barrow);
	// North wall with the entrance.
	SpawnWallSegment(FVector(BarrowNorthX, -W, 0.f), FVector(BarrowNorthX, -D, 0.f), H, 80.f, DarkStoneColor, Barrow);
	SpawnWallSegment(FVector(BarrowNorthX, D, 0.f), FVector(BarrowNorthX, W, 0.f), H, 80.f, DarkStoneColor, Barrow);
	// Outer walls.
	SpawnWallSegment(FVector(BarrowNorthX, -W, 0.f), FVector(BarrowSouthX, -W, 0.f), H, 80.f, DarkStoneColor, Barrow);
	SpawnWallSegment(FVector(BarrowNorthX, W, 0.f), FVector(BarrowSouthX, W, 0.f), H, 80.f, DarkStoneColor, Barrow);
	SpawnWallSegment(FVector(BarrowSouthX, -W, 0.f), FVector(BarrowSouthX, W, 0.f), H, 80.f, DarkStoneColor, Barrow);
	// Inner wall with the doorway into the burial hall.
	SpawnWallSegment(FVector(BarrowInnerX, -W, 0.f), FVector(BarrowInnerX, -D, 0.f), H, 80.f, DarkStoneColor, Barrow);
	SpawnWallSegment(FVector(BarrowInnerX, D, 0.f), FVector(BarrowInnerX, W, 0.f), H, 80.f, DarkStoneColor, Barrow);
	// Side chamber off the antechamber, with its own doorway.
	SpawnWallSegment(FVector(BarrowNorthX, BarrowSideWallY, 0.f), FVector(BarrowSideChamberX.X, BarrowSideWallY, 0.f), H, 60.f, DarkStoneColor, Barrow);
	SpawnWallSegment(FVector(BarrowSideChamberX.Y, BarrowSideWallY, 0.f), FVector(BarrowInnerX, BarrowSideWallY, 0.f), H, 60.f, DarkStoneColor, Barrow);
	// Floor slab and a sarcophagus in the hall.
	SpawnCosmetic(CubeMesh, FVector((BarrowNorthX + BarrowSouthX) * 0.5f, 0.f, 1.f), FRotator::ZeroRotator, FVector((BarrowNorthX - BarrowSouthX) / 100.f, W * 2.f / 100.f, 0.02f), BarrowFloorColor);
	SpawnBox(SarcophagusCenter + FVector(0.f, 0.f, 50.f), SarcophagusSize, GraveColor);
	// Burial mounds outside (the barrow lies beneath the Sunken Field).
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector Mound(BarrowNorthX - 1000.f - Index * 400.f, (Index % 2 == 0 ? -1 : 1) * (W + 500.f + Index * 150.f), -150.f);
		SpawnBlock(SphereMesh, Mound, FRotator::ZeroRotator, FVector(8.f, 8.f, 4.f), GroundColor);
		ArtLayout.Mounds.Add({ Mound, FRotator::ZeroRotator, 200.f, 400.f });
	}
}

bool UShadowGodsSliceWorldSubsystem::IsOpenCountry(const FVector2D& Spot, float Margin) const
{
	using namespace ShadowGodsSliceLayout;
	if (GetLevelGround(Spot) > 0.05f || RimDistance(Spot) > GroundHalfExtent - 400.f || FVector2D::Distance(Spot, FVector2D(MillCenter.X, MillCenter.Y)) < 1400.f + Margin)
	{
		return false;
	}
	// Not on Greyspire's slopes (its own dressing covers them), nor round a mooring mast.
	if (GetGreyspireHeight(Spot) > GetValeGroundHeight(Spot) + 120.f)
	{
		return false;
	}
	for (const FMooringMast& Mast : GetMooringMasts())
	{
		if (FVector2D::Distance(Spot, Mast.Center) < 1500.f + Margin)
		{
			return false;
		}
	}
	for (const FShadowGodsSliceArtLayout::FPlacement& Field : ArtLayout.Fields)
	{
		const FVector2D Local = (Spot - FVector2D(Field.Location)).GetRotated(-Field.Rotation.Yaw);
		if (FMath::Abs(Local.X) < Field.Height + Margin && FMath::Abs(Local.Y) < Field.Size + Margin)
		{
			return false;
		}
	}
	for (const FShadowGodsSliceArtLayout::FBuilding& Building : ArtLayout.Buildings)
	{
		if (FVector2D::Distance(FVector2D(Building.Location), Spot) < FMath::Max(Building.Width, Building.Depth) * 0.75f + Margin)
		{
			return false;
		}
	}
	return true;
}

void UShadowGodsSliceWorldSubsystem::BuildCitadel()
{
	using namespace ShadowGodsSliceLayout;

	// The crag: solid, its top the terrace the citadel stands on.
	const float Lift = CastleRockHeight;
	SpawnBox(FVector(0.f, 0.f, Lift * 0.5f), FVector(CastleRockHalfSize * 2.f, CastleRockHalfSize * 2.f, Lift), DarkStoneColor);
	// A parapet round the terrace's edge, open at the head of the stair.
	const float Edge = CastleRockHalfSize - 25.f;
	const float ParapetZ = Lift + 55.f;
	SpawnBox(FVector(Edge, 0.f, ParapetZ), FVector(50.f, Edge * 2.f, 110.f), StoneColor);
	SpawnBox(FVector(-Edge, 0.f, ParapetZ), FVector(50.f, Edge * 2.f, 110.f), StoneColor);
	SpawnBox(FVector(0.f, Edge, ParapetZ), FVector(Edge * 2.f, 50.f, 110.f), StoneColor);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float Inner = StairHalfWidth + 60.f;
		SpawnBox(FVector(Side * (Inner + Edge) * 0.5f, -Edge, ParapetZ), FVector(Edge - Inner, 50.f, 110.f), StoneColor);
	}
	// The grand stair: a ramp under the steps, balustrades either side.
	SpawnRamp(FVector2D(0.f, StairFootY), FVector2D(0.f, -CastleRockHalfSize), StairHalfWidth, Lift, 0.f, StoneColor);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float X = Side * (StairHalfWidth + 30.f);
		SpawnRamp(FVector2D(X, StairFootY), FVector2D(X, -CastleRockHalfSize), 30.f, Lift, 110.f, StoneColor);
	}
	// Braziers on plinths either side of the stair's foot.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		SpawnBox(FVector(Side * 650.f, StairFootY + 120.f, 60.f), FVector(150.f, 150.f, 120.f), StoneColor);
	}

	// The curtain wall and its towers (solid), the keep above them (out of reach, no collision).
	const float Outer = CastleHalfSize + CastleBatter;
	SpawnBox(FVector(0.f, 0.f, Lift + CastleWallHeight * 0.5f), FVector(Outer * 2.f, Outer * 2.f, CastleWallHeight), DarkStoneColor);
	const float CornerRadius = CastleTowerRadius + CastleBatter;
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			SpawnBlock(CylinderMesh, FVector(SX * CastleHalfSize, SY * CastleHalfSize, Lift + CastleTowerHeight * 0.5f), FRotator::ZeroRotator,
				FVector(CornerRadius / 50.f, CornerRadius / 50.f, CastleTowerHeight / 100.f), DarkStoneColor);
		}
		SpawnBlock(CylinderMesh, FVector(SX * GateTowerOffset, -CastleHalfSize, Lift + GateTowerHeight * 0.5f), FRotator::ZeroRotator,
			FVector((GateTowerRadius + 25.f) / 50.f, (GateTowerRadius + 25.f) / 50.f, GateTowerHeight / 100.f), DarkStoneColor);
	}
	SpawnCosmetic(CubeMesh, FVector(0.f, 0.f, Lift + 1300.f), FRotator::ZeroRotator, FVector(8.f, 13.f, 26.f), DarkStoneColor);
	SpawnCosmetic(ConeMesh, FVector(0.f, 100.f, Lift + 4100.f), FRotator::ZeroRotator, FVector(5.f, 5.f, 30.f), RoofColor);
}

void UShadowGodsSliceWorldSubsystem::BuildTown()
{
	using namespace ShadowGodsSliceLayout;

	// --- The town wall: sixteen sides, a tower on each corner, a gatehouse on each road ----------
	for (int32 Side = 0; Side < CityWallSides; ++Side)
	{
		const FVector2D A = CityWallCorner(Side);
		const FVector2D B = CityWallCorner(Side + 1);
		const FVector2D Along = (B - A).GetSafeNormal();
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X));
		auto Wall = [this, Yaw](const FVector2D& From, const FVector2D& To)
		{
			SpawnBox(FVector((From + To) * 0.5f, CityWallHeight * 0.5f), FVector(FVector2D::Distance(From, To), CityWallThickness, CityWallHeight), DarkStoneColor, Yaw);
		};
		if (IsCityGateSide(Side))
		{
			const FVector2D Middle = (A + B) * 0.5f;
			const FVector2D Out = Middle.GetSafeNormal();
			Wall(A, Middle - Along * CityGatehouseHalfWidth);
			Wall(Middle + Along * CityGatehouseHalfWidth, B);
			// The gatehouse: solid either side of the passage, the arch overhead out of reach.
			const float BlockHalf = (CityGatehouseHalfWidth - CityGateHalfWidth) * 0.5f;
			for (int32 Flank = -1; Flank <= 1; Flank += 2)
			{
				const FVector2D Center = Middle + Along * (Flank * (CityGateHalfWidth + BlockHalf)) + Out * 50.f;
				SpawnBox(FVector(Center, 650.f), FVector(BlockHalf * 2.f, 600.f, 1300.f), DarkStoneColor, Yaw);
				const FVector2D Tower = Middle + Along * (Flank * (CityGatehouseHalfWidth - 60.f)) + Out * 330.f;
				SpawnBlock(CylinderMesh, FVector(Tower, CityGateTowerHeight * 0.5f), FRotator::ZeroRotator,
					FVector(CityGateTowerRadius / 50.f, CityGateTowerRadius / 50.f, CityGateTowerHeight / 100.f), DarkStoneColor);
			}
		}
		else
		{
			Wall(A, B);
		}
		SpawnBlock(CylinderMesh, FVector(A, CityTowerHeight * 0.5f), FRotator::ZeroRotator, FVector(CityTowerRadius / 50.f, CityTowerRadius / 50.f, CityTowerHeight / 100.f), DarkStoneColor);
	}

	// --- The houses, along every street (see ShadowGodsSliceTown) ----------------------------------
	ShadowGodsSliceTown::Plan(ArtLayout);
	for (const FShadowGodsSliceArtLayout::FBuilding& Building : ArtLayout.Buildings)
	{
		const float WallHeight = Building.GetWallHeight();
		SpawnBox(Building.Location + FVector(0.f, 0.f, WallHeight * 0.5f), FVector(Building.Width, Building.Depth, WallHeight), WallColor, Building.Yaw);
		SpawnCosmetic(ConeMesh, Building.Location + FVector(0.f, 0.f, WallHeight + 110.f), FRotator(0.f, Building.Yaw + 45.f, 0.f),
			FVector(Building.Width / 110.f, Building.Depth / 110.f, 2.2f), RoofColor);
	}
	for (const FShadowGodsSliceArtLayout::FPlacement& Tree : ArtLayout.TownTrees)
	{
		SpawnBlock(CylinderMesh, Tree.Location + FVector(0.f, 0.f, Tree.Height * 0.5f), FRotator::ZeroRotator, FVector(0.5f, 0.5f, Tree.Height / 100.f), TrunkColor);
		SpawnCosmetic(SphereMesh, Tree.Location + FVector(0.f, 0.f, Tree.Height + Tree.Size * 0.6f), FRotator::ZeroRotator, FVector(Tree.Size / 50.f), CanopyColor);
	}

	// --- The square: the trader's stall and three more, the fountain, the shrine, a well ----------
	ArtLayout.Stalls.Add({ StallCenter, FRotator::ZeroRotator, 0.f, 0.f });
	ArtLayout.Stalls.Add({ FVector(2000.f, -4780.f, 0.f), FRotator(0.f, 10.f, 0.f), 0.f, 1.f });
	ArtLayout.Stalls.Add({ FVector(-1950.f, -3250.f, 0.f), FRotator(0.f, -6.f, 0.f), 0.f, 2.f });
	ArtLayout.Stalls.Add({ FVector(-2000.f, -4850.f, 0.f), FRotator(0.f, 4.f, 0.f), 0.f, 3.f });
	for (const FShadowGodsSliceArtLayout::FPlacement& Stall : ArtLayout.Stalls)
	{
		SpawnBox(Stall.Location + FVector(0.f, 0.f, 50.f), FVector(StallSize.X, StallSize.Y, StallSize.Z), TrunkColor, Stall.Rotation.Yaw);
	}
	// Two carts by the stalls.
	ArtLayout.FarmProps.Add({ FVector(-2050.f, -4150.f, 0.f), FRotator(0.f, 80.f, 0.f), 0.f, 1.f });
	ArtLayout.FarmProps.Add({ FVector(2080.f, -2700.f, 0.f), FRotator(0.f, -100.f, 0.f), 0.f, 1.f });
	SpawnBlock(CylinderMesh, FountainCenter + FVector(0.f, 0.f, 45.f), FRotator::ZeroRotator, FVector(FountainRadius / 50.f, FountainRadius / 50.f, 0.9f), StoneColor);
	SpawnBlock(CylinderMesh, FountainCenter + FVector(0.f, 0.f, 200.f), FRotator::ZeroRotator, FVector(1.2f, 1.2f, 4.f), StoneColor);
	SpawnBlock(CylinderMesh, WellCenter + FVector(0.f, 0.f, 50.f), FRotator::ZeroRotator, FVector(1.6f, 1.6f, 1.f), StoneColor);
	const FVector Shrine = PointsOfInterest.FindChecked(POI_MillhavenShrine);
	SpawnBlock(CylinderMesh, FVector(Shrine.X - 120.f, Shrine.Y - 120.f, 150.f), FRotator::ZeroRotator, FVector(0.7f, 0.7f, 3.f), ShrineColor);
}

void UShadowGodsSliceWorldSubsystem::BuildOutskirts()
{
	using namespace ShadowGodsSliceLayout;
	using EStyle = FShadowGodsSliceArtLayout::EBuildingStyle;

	// --- The mill on its hill ------------------------------------------------------------------
	const float MillGround = GetGroundHeight(MillCenter);
	SpawnBlock(CylinderMesh, FVector(MillCenter.X, MillCenter.Y, MillGround + MillHeight * 0.5f - 50.f), FRotator::ZeroRotator, FVector(4.f, 4.f, (MillHeight + 100.f) / 100.f), WallColor);
	SpawnCosmetic(CubeMesh, FVector(MillCenter.X, MillCenter.Y, MillGround + 800.f), FRotator(0.f, 30.f, 0.f), FVector(60.f, 900.f, 60.f) / 100.f, TrunkColor);

	// --- Farmsteads: a farmhouse, a barn, haystacks, a cart; their fields around them --------------
	// Placed clear of the straight lines between the points of interest (the routes of agents
	// without a navmesh) and of the ring round the town wall.
	struct FFarm { FVector2D Center; float Yaw; };
	const FFarm Farms[] = {
		{ FVector2D(8200.f, -7600.f), 28.f },
		{ FVector2D(6000.f, 10500.f), -35.f },
		{ FVector2D(-9800.f, 9500.f), 110.f },
		{ FVector2D(-7000.f, -8500.f), 62.f },
	};
	FRandomStream FarmRandom(8080);
	int32 FarmIndex = 0;
	for (const FFarm& Farm : Farms)
	{
		const FTransform Frame(FRotator(0.f, Farm.Yaw, 0.f), FVector(Farm.Center, 0.f));
		auto AddBuilding = [&](const FVector& Local, float LocalYaw, float Width, float Depth, EStyle Style)
		{
			FShadowGodsSliceArtLayout::FBuilding& Building = ArtLayout.Buildings.AddDefaulted_GetRef();
			const FVector Center = Frame.TransformPosition(Local);
			Building.Location = FVector(Center.X, Center.Y, 0.f);
			// Floor level with the highest corner: the plinth reaches down the slope below it.
			float Highest = 0.f;
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const FVector Offset = FRotator(0.f, Farm.Yaw + LocalYaw, 0.f).RotateVector(FVector((Corner % 2 ? 0.5f : -0.5f) * Width, (Corner / 2 ? 0.5f : -0.5f) * Depth, 0.f));
				Highest = FMath::Max(Highest, GetGroundHeight(Building.Location + Offset));
			}
			Building.Location.Z = Highest;
			Building.Yaw = Farm.Yaw + LocalYaw;
			Building.Width = Width;
			Building.Depth = Depth;
			Building.Storeys = 1;
			Building.Style = Style;
			Building.bRidgeAlongStreet = true;
			Building.Seed = 9100 + FarmIndex * 31 + ArtLayout.Buildings.Num();
			const float WallHeight = Building.GetWallHeight();
			SpawnBox(Building.Location + FVector(0.f, 0.f, WallHeight * 0.5f - 100.f), FVector(Width, Depth, WallHeight + 200.f), WallColor, Building.Yaw);
		};
		AddBuilding(FVector(0.f, 0.f, 0.f), 0.f, 900.f, 620.f, EStyle::Farm);
		AddBuilding(FVector(-250.f, 1350.f, 0.f), 90.f, 1150.f, 760.f, EStyle::Barn);
		// Haystacks, a cart, fences (art only, kinds 0..2) and a woodpile.
		for (int32 Stack = 0; Stack < 3; ++Stack)
		{
			const FVector Spot = Frame.TransformPosition(FVector(900.f + Stack * 260.f, 900.f + FarmRandom.FRandRange(-120.f, 120.f), 0.f));
			ArtLayout.FarmProps.Add({ FVector(Spot.X, Spot.Y, GetGroundHeight(Spot)), FRotator(0.f, FarmRandom.FRandRange(0.f, 360.f), 0.f), 0.f, 0.f });
		}
		{
			const FVector Spot = Frame.TransformPosition(FVector(650.f, -650.f, 0.f));
			ArtLayout.FarmProps.Add({ FVector(Spot.X, Spot.Y, GetGroundHeight(Spot)), FRotator(0.f, Farm.Yaw + 70.f, 0.f), 0.f, 1.f });
		}
		{
			// A paddock fence round the yard: Height = half length, along the frame's X.
			const FVector Spot = Frame.TransformPosition(FVector(300.f, 700.f, 0.f));
			ArtLayout.FarmProps.Add({ FVector(Spot.X, Spot.Y, GetGroundHeight(Spot)), FRotator(0.f, Farm.Yaw, 0.f), 1700.f, 2.f });
		}

		// Two or three fields beside the farmstead, running down the slopes.
		const int32 FieldCount = 2 + FarmIndex % 2;
		for (int32 Field = 0; Field < FieldCount; ++Field)
		{
			const float Angle = FMath::DegreesToRadians(Farm.Yaw + 180.f + (Field - (FieldCount - 1) * 0.5f) * 70.f);
			const FVector2D Direction(FMath::Cos(Angle), FMath::Sin(Angle));
			const float HalfLength = FarmRandom.FRandRange(1300.f, 2100.f);
			const float HalfWidth = FarmRandom.FRandRange(700.f, 1100.f);
			const FVector2D Center = Farm.Center + Direction * (HalfLength + 1300.f);
			const float FieldYaw = FMath::RadiansToDegrees(Angle) + FarmRandom.FRandRange(-8.f, 8.f);
			// Fields keep off the roads and the town.
			const bool bClearOfRoads = FMath::Abs(Center.X) > HalfLength + 1200.f && FMath::Abs(Center.Y) > HalfLength + 1200.f;
			if (bClearOfRoads && Center.Size() > CityWallRadius + 3000.f)
			{
				ArtLayout.Fields.Add({ FVector(Center, 0.f), FRotator(0.f, FieldYaw, 0.f), HalfLength, HalfWidth });
			}
		}
		++FarmIndex;
	}

	for (const FShadowGodsSliceArtLayout::FPlacement& Prop : ArtLayout.FarmProps)
	{
		if (Prop.Size == 1.f)
		{
			SpawnBox(Prop.Location + FVector(0.f, 0.f, 70.f), FVector(300.f, 160.f, 140.f), TrunkColor, Prop.Rotation.Yaw);
		}
	}

	// The gallows by the western road, outside the gate, and a wayside shrine further out (kinds 3, 4).
	ArtLayout.FarmProps.Add({ FVector(1150.f, -9300.f, 0.f), FRotator(0.f, 15.f, 0.f), 0.f, 3.f });
	ArtLayout.FarmProps.Add({ FVector(-700.f, -15800.f, 0.f), FRotator(0.f, 90.f, 0.f), 0.f, 4.f });
	SpawnBox(FVector(1150.f, -9300.f, 180.f), FVector(60.f, 60.f, 360.f), TrunkColor, 15.f);
	SpawnBox(FVector(-700.f, -15800.f, 120.f), FVector(120.f, 120.f, 240.f), StoneColor);
}

void UShadowGodsSliceWorldSubsystem::BuildGaleport()
{
	using namespace ShadowGodsSliceLayout;
	using namespace ShadowGodsGaleport;
	const FPlan& Plan = GetPlan();
	const float Floor = GaleportHeight;
	const float RailHeight = 360.f;

	// --- The rim: a balustrade (and an unclimbable wall above it) round the summit's edge, -------
	// open where a deck leaves; where the crag rises behind the shrine, as high as the rock.
	constexpr int32 RimSides = 150;
	for (int32 Side = 0; Side < RimSides; ++Side)
	{
		const float A0 = -180.f + 360.f * Side / RimSides;
		const float A1 = -180.f + 360.f * (Side + 1) / RimSides;
		const FVector2D P0 = Polar(A0, GaleportEdgeRadius(A0) - GaleportRimInset);
		const FVector2D P1 = Polar(A1, GaleportEdgeRadius(A1) - GaleportRimInset);
		const FVector2D Middle = (P0 + P1) * 0.5f;
		if (IsRimOpening(Middle, 30.f))
		{
			continue;
		}
		float Ground = Floor;
		for (const FVector2D& Sample : { P0, Middle, P1 })
		{
			Ground = FMath::Max(Ground, GetGroundHeight(ToWorld2D(Sample)));
		}
		const float Top = Ground + RailHeight;
		const FVector2D A = ToWorld2D(P0), B = ToWorld2D(P1);
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X));
		SpawnBox(FVector((A + B) * 0.5f, (Floor - 100.f + Top) * 0.5f), FVector(FVector2D::Distance(A, B) + 12.f, 60.f, Top - Floor + 100.f), StoneColor, Yaw);
	}

	// --- Decks out over the drop: the slab, rails both sides and across the end, and short wing -------
	// walls along the rim either side of the root so no gap opens between the rail and the rim.
	for (const FDeck& Deck : Plan.Decks)
	{
		const float Yaw = ToWorldYaw(Deck.Angle);
		const FVector2D Middle = Deck.At(Deck.Length() * 0.5f, 0.f);
		SpawnBox(ToWorld(Middle, -60.f), FVector(Deck.Length(), Deck.HalfWidth * 2.f, 120.f), StoneColor, Yaw);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			SpawnBox(ToWorld(Deck.At(Deck.Length() * 0.5f + 60.f, Side * (Deck.HalfWidth + 12.f)), RailHeight * 0.5f - 40.f), FVector(Deck.Length() - 120.f, 24.f, RailHeight + 80.f), StoneColor, Yaw);
			SpawnBox(ToWorld(Deck.At(120.f, Side * (Deck.HalfWidth + 230.f)), RailHeight * 0.5f - 40.f), FVector(70.f, 440.f, RailHeight + 80.f), StoneColor, Yaw);
		}
		SpawnBox(ToWorld(Deck.At(Deck.Length() - 12.f, 0.f), RailHeight * 0.5f - 40.f), FVector(24.f, Deck.HalfWidth * 2.f + 48.f, RailHeight + 80.f), StoneColor, Yaw);
	}

	// --- Buildings: the landmarks, then the houses ---------------------------------------------------
	for (const FShadowGodsSliceArtLayout::FBuilding& Building : Plan.Buildings)
	{
		const float WallHeight = Building.GetWallHeight();
		SpawnBox(Building.Location + FVector(0.f, 0.f, WallHeight * 0.5f - 100.f), FVector(Building.Width, Building.Depth, WallHeight + 200.f), WallColor, Building.Yaw);
		SpawnCosmetic(ConeMesh, Building.Location + FVector(0.f, 0.f, WallHeight + 110.f), FRotator(0.f, Building.Yaw + 45.f, 0.f),
			FVector(Building.Width / 110.f, Building.Depth / 110.f, 2.2f), RoofColor);
	}

	// --- Round landmarks: the Wind Monument, the lighthouse, the shrine's rotunda, the copper stills ---
	for (const FRound& Round : Plan.Rounds)
	{
		SpawnBlock(CylinderMesh, ToWorld(Round.Center, Round.Height * 0.5f - 50.f), FRotator::ZeroRotator, FVector(Round.Radius / 50.f, Round.Radius / 50.f, (Round.Height + 100.f) / 100.f), StoneColor);
	}

	// --- The Gilded Gull's yard: a walled ring open to the street --------------------------------------
	if (const FYard* Yard = Plan.FindYard(TEXT("TavernYard")))
	{
		// The gate faces the city's centre, 40 degrees wide.
		const float Gate = AngleOf(-Yard->Center);
		constexpr int32 Segments = 16;
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			const float A0 = Gate + 20.f + 320.f * Segment / Segments;
			const float A1 = Gate + 20.f + 320.f * (Segment + 1) / Segments;
			const FVector2D P0 = ToWorld2D(Yard->Center + Polar(A0, Yard->Radius + 40.f));
			const FVector2D P1 = ToWorld2D(Yard->Center + Polar(A1, Yard->Radius + 40.f));
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(P1.Y - P0.Y, P1.X - P0.X));
			SpawnBox(FVector((P0 + P1) * 0.5f, Floor + 110.f), FVector(FVector2D::Distance(P0, P1) + 10.f, 50.f, 260.f), StoneColor, Yaw);
		}
	}

	// --- The crag stair and its ledge -----------------------------------------------------------------
	SpawnRamp(ToWorld2D(Plan.StairFoot), ToWorld2D(Plan.StairHead), Plan.StairHalfWidth, LedgeHeight, 0.f, StoneColor, Floor);
	const float StairYaw = ToWorldYaw(AngleOf(Plan.StairHead - Plan.StairFoot));
	SpawnBox(ToWorld(Plan.LedgeCenter, (LedgeHeight - 400.f) * 0.5f), FVector(Plan.LedgeHalfSize * 2.f, Plan.LedgeHalfSize * 2.f, LedgeHeight + 400.f), StoneColor, StairYaw);

	// --- The mooring masts in the Vale: the ferry's, and two for ships of one's own ------------------
	for (const FMooringMast& Mast : GetMooringMasts())
	{
		const float MastGround = GetGroundHeight(Mast.Center);
		SpawnBlock(CylinderMesh, FVector(Mast.Center, MastGround + MooringMastHeight * 0.5f - 50.f), FRotator::ZeroRotator,
			FVector(MooringMastRadius / 50.f, MooringMastRadius / 50.f, MooringMastHeight / 100.f), DarkStoneColor);
	}

	UE_LOG(LogShadowGods, Log, TEXT("Slice builder: Galeport built (%d buildings, %d decks)."), Plan.Buildings.Num(), Plan.Decks.Num());
}

void UShadowGodsSliceWorldSubsystem::BuildLighting()
{
	using namespace ShadowGodsSliceLayout;
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;

	// The dressed level (ShadowGodsArt) gets a darker dusk: lower sun, colder fill, volumetric fog,
	// clouds.
	const UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(this);
	const bool bMood = Art && Art->IsAvailable();

	// A low autumn sun: the eclipse is coming, so the light is warm but long-shadowed.
	if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0.f, 0.f, 3000.f), bMood ? FRotator(-9.f, 22.f, 0.f) : FRotator(-38.f, 35.f, 0.f), Params))
	{
		UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Sun->GetLightComponent());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensity(bMood ? 4.f : 7.f);
		Light->SetLightColor(bMood ? FLinearColor(1.f, 0.5f, 0.27f) : FLinearColor(1.f, 0.82f, 0.62f));
		Light->bEnableLightShaftBloom = bMood;
		Light->SetVolumetricScatteringIntensity(bMood ? 1.4f : 1.f);
		Light->SetAtmosphereSunLight(true);
		// The sun, not the fill light, drives forward shading / fog (avoids the engine's on-screen warning).
		Light->SetForwardShadingPriority(1);
		Light->SetDynamicShadowDistanceMovableLight(30000.f);
		Light->SetDynamicShadowCascades(4);
		Light->bCastCloudShadows = bMood;
		// The sun also lights the far landscape, which is kept out of the fill lights' channel.
		Light->SetLightingChannels(true, true, false);
	}

	if (AActor* Sky = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params))
	{
		USkyAtmosphereComponent* Atmosphere = NewObject<USkyAtmosphereComponent>(Sky, TEXT("SkyAtmosphere"));
		Sky->SetRootComponent(Atmosphere);
		if (bMood)
		{
			// Ash-laden dusk: more haze, a dimmer blue; distant ridges fade into it.
			Atmosphere->SetMieScatteringScale(0.03f);
			Atmosphere->SetMieAnisotropy(0.85f);
			Atmosphere->SetRayleighScattering(FLinearColor(0.0331f, 0.0697f, 0.1649f) * 0.55f);
			Atmosphere->SetAerialPespectiveViewDistanceScale(0.7f);
		}
		Atmosphere->RegisterComponent();
	}

	if (bMood)
	{
		// Clouds over the Vale, lit from below by the low sun (the engine's simple cloud material).
		if (UMaterialInterface* CloudMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
		{
			if (AActor* Clouds = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params))
			{
				UVolumetricCloudComponent* Cloud = NewObject<UVolumetricCloudComponent>(Clouds, TEXT("Clouds"));
				Clouds->SetRootComponent(Cloud);
				Cloud->SetMaterial(CloudMaterial);
				Cloud->SetLayerBottomAltitude(2.2f);
				Cloud->SetLayerHeight(6.f);
				Cloud->RegisterComponent();
			}
		}
		else
		{
			UE_LOG(LogShadowGods, Warning, TEXT("Slice builder: the engine's volumetric cloud material is missing; no clouds."));
		}
	}

	if (ASkyLight* SkyLight = World->SpawnActorDeferred<ASkyLight>(ASkyLight::StaticClass(), FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		USkyLightComponent* Light = SkyLight->GetLightComponent();
		Light->SetMobility(EComponentMobility::Movable);
		Light->bRealTimeCapture = true;
		Light->bLowerHemisphereIsBlack = false;
		Light->SetLowerHemisphereColor(bMood ? FLinearColor(0.06f, 0.045f, 0.04f) : FLinearColor(0.12f, 0.08f, 0.05f));
		Light->SetIntensity(bMood ? 0.95f : 1.5f);
		SkyLight->FinishSpawning(FTransform::Identity);
		Light->RecaptureSky();
	}

	// Shadow-less cool fill from the opposite side: without it every shadowed face rendered pure
	// black in playtest screenshots (the runtime sky capture contributes little ambient).
	if (ADirectionalLight* Fill = World->SpawnActor<ADirectionalLight>(FVector(0.f, 0.f, 3000.f), FRotator(-30.f, 215.f, 0.f), Params))
	{
		UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Fill->GetLightComponent());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensity(bMood ? 0.9f : 2.2f);
		Light->SetLightColor(bMood ? FLinearColor(0.45f, 0.55f, 0.9f) : FLinearColor(0.6f, 0.68f, 0.9f));
		Light->SetCastShadows(false);
		Light->SetAtmosphereSunLight(false);
	}
	// A weaker second fill for the faces turned from both (north-west walls were black).
	if (bMood)
	{
		if (ADirectionalLight* Fill = World->SpawnActor<ADirectionalLight>(FVector(0.f, 0.f, 3000.f), FRotator(-25.f, 120.f, 0.f), Params))
		{
			UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Fill->GetLightComponent());
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetIntensity(0.45f);
			Light->SetLightColor(FLinearColor(0.6f, 0.58f, 0.7f));
			Light->SetCastShadows(false);
			Light->SetAtmosphereSunLight(false);
		}
	}

	// The coming eclipse hangs over the Vale (GDD/continents/continent-01-valcrest.md): a dark disc
	// high in the northern sky, ringed by a pale corona.
	SpawnCosmetic(SphereMesh, EclipseCenter, FRotator::ZeroRotator, FVector(EclipseRadius / 50.f), FLinearColor(0.01f, 0.01f, 0.012f));
	SpawnCosmetic(SphereMesh, EclipseCenter + FVector(900.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(EclipseRadius * 1.09f / 50.f), FLinearColor(0.9f, 0.75f, 0.5f));

	// Slight exposure compensation: the blockout reads better a little darker and moodier.
	if (APostProcessVolume* PostProcess = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, Params))
	{
		PostProcess->bUnbound = true;
		FPostProcessSettings& Settings = PostProcess->Settings;
		Settings.bOverride_AutoExposureBias = true;
		Settings.AutoExposureBias = bMood ? -0.85f : -0.3f;
		Settings.bOverride_VignetteIntensity = true;
		Settings.VignetteIntensity = bMood ? 0.65f : 0.5f;
		if (bMood)
		{
			// Muted, contrasty, cool shadows and warm highlights - the reference art's grade.
			Settings.bOverride_ColorSaturation = true;
			Settings.ColorSaturation = FVector4(0.82f, 0.82f, 0.82f, 1.f);
			Settings.bOverride_ColorContrast = true;
			Settings.ColorContrast = FVector4(1.12f, 1.12f, 1.12f, 1.f);
			Settings.bOverride_ColorGainShadows = true;
			Settings.ColorGainShadows = FVector4(0.9f, 0.95f, 1.08f, 1.f);
			Settings.bOverride_ColorGainHighlights = true;
			Settings.ColorGainHighlights = FVector4(1.06f, 1.f, 0.92f, 1.f);
			Settings.bOverride_BloomIntensity = true;
			Settings.BloomIntensity = 0.9f;
			Settings.bOverride_FilmGrainIntensity = true;
			Settings.FilmGrainIntensity = 0.12f;
		}
	}

	if (AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0.f, 0.f, -200.f), FRotator::ZeroRotator, Params))
	{
		UExponentialHeightFogComponent* FogComponent = Fog->GetComponent();
		FogComponent->SetFogDensity(bMood ? 0.009f : 0.006f);
		FogComponent->SetFogInscatteringColor(bMood ? FLinearColor(0.13f, 0.1f, 0.13f) : FLinearColor(0.45f, 0.32f, 0.25f));
		if (bMood)
		{
			// A thin haze over the Vale that thickens into the distance (the ridges and mountains
			// fade into it), a low mist in its hollows, and the sun's glow through the haze.
			FogComponent->SetFogHeightFalloff(0.16f);
			FogComponent->SetStartDistance(2000.f);
			FogComponent->SetFogMaxOpacity(0.94f);
			FExponentialHeightFogData Mist;
			Mist.FogDensity = 0.006f;
			Mist.FogHeightFalloff = 0.9f;
			Mist.FogHeightOffset = 0.f;
			FogComponent->SetSecondFogData(Mist);
			FogComponent->SetDirectionalInscatteringExponent(6.f);
			FogComponent->SetDirectionalInscatteringStartDistance(4000.f);
			FogComponent->SetDirectionalInscatteringColor(FLinearColor(0.9f, 0.42f, 0.18f) * 0.6f);
			FogComponent->SetVolumetricFog(true);
			FogComponent->SetVolumetricFogDistance(9000.f);
			FogComponent->SetVolumetricFogScatteringDistribution(0.55f);
			FogComponent->SetVolumetricFogExtinctionScale(1.2f);
			FogComponent->SetVolumetricFogAlbedo(FColor(200, 185, 180));
		}
	}

	auto SpawnPointLight = [World, &Params](const FVector& Location, const FLinearColor& Color, float Intensity, float Radius)
	{
		if (APointLight* Point = World->SpawnActor<APointLight>(Location, FRotator::ZeroRotator, Params))
		{
			UPointLightComponent* Light = Cast<UPointLightComponent>(Point->GetLightComponent());
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetLightColor(Color);
			Light->SetIntensity(Intensity);
			Light->SetAttenuationRadius(Radius);
		}
	};

	const FVector Shrine = PointsOfInterest.FindChecked(POI_MillhavenShrine);
	SpawnPointLight(Shrine + FVector(-120.f, -120.f, 250.f), FLinearColor(1.f, 0.85f, 0.5f), 8000.f, 900.f);
	SpawnPointLight(FVector(BarrowNorthX - 600.f, 0.f, 380.f), FLinearColor(0.5f, 0.65f, 1.f), 6000.f, 1400.f);
	SpawnPointLight(FVector(BarrowNorthX - 2100.f, 0.f, 380.f), FLinearColor(0.4f, 0.55f, 1.f), 8000.f, 1600.f);
	SpawnPointLight(TowerPlatformCenter + FVector(0.f, 0.f, 700.f), FLinearColor(0.75f, 0.35f, 1.f), 9000.f, 1500.f);
}

void UShadowGodsSliceWorldSubsystem::SpawnGameplayActors()
{
	using namespace ShadowGodsSliceLayout;
	UWorld* World = GetWorld();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	// Player start on the western road, facing the town wall's gate and the citadel beyond it.
	World->SpawnActor<APlayerStart>(PointsOfInterest.FindChecked(POI_PlayerStart), FRotator(0.f, 90.f, 0.f), Params);

	auto SpawnNpc = [World](const FVector& Location, float Yaw, TFunctionRef<void(AShadowGodsNPCActor&)> Configure)
	{
		const FTransform Transform(FRotator(0.f, Yaw, 0.f), Location);
		AShadowGodsNPCActor* Npc = World->SpawnActorDeferred<AShadowGodsNPCActor>(AShadowGodsNPCActor::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (Npc)
		{
			Configure(*Npc);
			Npc->FinishSpawning(Transform);
		}
	};

	SpawnNpc(PointsOfInterest.FindChecked(POI_Herald), 270.f, [](AShadowGodsNPCActor& Npc)
	{
		Npc.DisplayName = TEXT("Eric's Herald");
		Npc.NpcControlPlaneId = TEXT("npc_eric_herald");
		Npc.QuestNpcID = TEXT("npc_eric_herald");
		Npc.NpcRole = EShadowGodsNpcRole::Storyteller;
		Npc.BodyColor = FLinearColor(0.75f, 0.1f, 0.1f);
		Npc.FallbackLines = {
			TEXT("The king's peace holds - for now. Watch the sky, stranger."),
			TEXT("Corvane Keep is not far, but the road there is earned, not walked."),
		};
	});

	SpawnNpc(PointsOfInterest.FindChecked(POI_Trader), 270.f, [](AShadowGodsNPCActor& Npc)
	{
		Npc.DisplayName = TEXT("Millhaven Trader");
		Npc.NpcControlPlaneId = TEXT("npc_millhaven_trader");
		Npc.QuestNpcID = TEXT("npc_millhaven_trader");
		Npc.NpcRole = EShadowGodsNpcRole::Vendor;
		Npc.BodyColor = FLinearColor(0.2f, 0.55f, 0.25f);
		Npc.GetVendor()->ShopID = TEXT("Shop_Vale_General");
		Npc.FallbackLines = {
			TEXT("Potions, steel, a little hope. Coin first."),
			TEXT("The dead walk the Sunken Field again. Business is good, and I hate it."),
		};
	});

	SpawnNpc(PointsOfInterest.FindChecked(POI_MillhavenShrine), 0.f, [](AShadowGodsNPCActor& Npc)
	{
		Npc.DisplayName = TEXT("Shrine of the Vale");
		Npc.QuestNpcID = TEXT("npc_millhaven_shrine");
		Npc.NpcRole = EShadowGodsNpcRole::Shrine;
		Npc.RespawnPointID = POI_MillhavenShrine;
		Npc.BodyColor = ShadowGodsSliceLayout::ShrineColor;
		Npc.FallbackLines = { TEXT("Warmth gathers in the old stone. Your wounds close.") };
	});

	// Enemies: (class, location, facing, encounter). Each group keeps its old arrangement round
	// its point of interest.
	struct FEnemySpawn
	{
		UClass* Class;
		FVector Location;
		float Yaw;
		FName Encounter;
	};
	const FName SunkenField(TEXT("Encounter_SunkenField"));
	const FName Thornhollow(TEXT("Encounter_Thornhollow"));
	const FName Duskwatch(TEXT("Encounter_Duskwatch"));
	const FName Ashgrave(TEXT("Encounter_AshgraveBarrow"));
	const float Top = TowerPlatformHeight + 100.f;
	const FVector Field(SunkenFieldCenter, 100.f);
	const FVector Wood = PointsOfInterest.FindChecked(POI_Thornhollow);
	const FVector Lair = PointsOfInterest.FindChecked(POI_ThornhollowClearing);
	const FEnemySpawn Enemies[] = {
		{ AShadowGodsEnemy_Undead::StaticClass(), Field + FVector(300.f, 900.f, 0.f), 0.f, SunkenField },
		{ AShadowGodsEnemy_Undead::StaticClass(), Field + FVector(-300.f, -700.f, 0.f), 0.f, SunkenField },
		{ AShadowGodsEnemy_Undead::StaticClass(), Field + FVector(-700.f, 500.f, 0.f), 0.f, SunkenField },

		{ AShadowGodsEnemy_Undead::StaticClass(), Wood + FVector(250.f, -400.f, 0.f), 270.f, Thornhollow },
		{ AShadowGodsEnemy_Undead::StaticClass(), Wood + FVector(-300.f, 600.f, 0.f), 270.f, Thornhollow },
		{ AShadowGodsEnemy_Beastkin::StaticClass(), Lair + FVector(0.f, 300.f, 0.f), 270.f, Thornhollow },

		{ AShadowGodsEnemy_CultistCaster::StaticClass(), FVector(TowerPlatformCenter.X + 200.f, -300.f, Top), 180.f, Duskwatch },
		{ AShadowGodsEnemy_CultistCaster::StaticClass(), FVector(TowerPlatformCenter.X + 250.f, 350.f, Top), 180.f, Duskwatch },

		{ AShadowGodsEnemy_Undead::StaticClass(), FVector(BarrowNorthX - 600.f, -700.f, 100.f), 0.f, Ashgrave },
		{ AShadowGodsEnemy_Undead::StaticClass(), FVector(BarrowNorthX - 850.f, 150.f, 100.f), 0.f, Ashgrave },
		{ AShadowGodsEnemy_CultistCaster::StaticClass(), FVector(BarrowNorthX - 700.f, 1000.f, 100.f), 180.f, Ashgrave },
		{ AShadowGodsEnemy_BarrowWarden::StaticClass(), FVector(BarrowNorthX - 2150.f, 0.f, 120.f), 0.f, Ashgrave },
	};

	for (const FEnemySpawn& Spawn : Enemies)
	{
		const FTransform Transform(FRotator(0.f, Spawn.Yaw, 0.f), Spawn.Location);
		AShadowGodsEnemyCharacterBase* Enemy = World->SpawnActorDeferred<AShadowGodsEnemyCharacterBase>(Spawn.Class, Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (Enemy)
		{
			Enemy->EncounterID = Spawn.Encounter;
			Enemy->FinishSpawning(Transform);
		}
	}

	SpawnGaleportActors();
}

void UShadowGodsSliceWorldSubsystem::SpawnGaleportActors()
{
	using namespace ShadowGodsSliceLayout;
	using namespace ShadowGodsGaleport;
	UWorld* World = GetWorld();
	const FPlan& Plan = GetPlan();

	struct FPerson
	{
		const TCHAR* QuestNpcID;
		const TCHAR* DisplayName;
		EShadowGodsNpcRole Role;
		const TCHAR* Look;
		const TCHAR* ControlPlaneId;
		TArray<FString> Lines;
		/** Vendors: the shop they keep. */
		const TCHAR* ShopID = nullptr;
	};
	auto Spawn = [World](const FTransform& Spot, const FPerson& Person, TFunctionRef<void(AShadowGodsNPCActor&)> Extra)
	{
		AShadowGodsNPCActor* Npc = World->SpawnActorDeferred<AShadowGodsNPCActor>(AShadowGodsNPCActor::StaticClass(), Spot, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!Npc)
		{
			return;
		}
		Npc->DisplayName = Person.DisplayName;
		Npc->QuestNpcID = Person.QuestNpcID;
		Npc->NpcRole = Person.Role;
		Npc->ArtLook = Person.Look ? FName(Person.Look) : NAME_None;
		Npc->NpcControlPlaneId = Person.ControlPlaneId ? Person.ControlPlaneId : TEXT("");
		Npc->FallbackLines = Person.Lines;
		Npc->BodyColor = FLinearColor(0.16f, 0.22f, 0.42f);
		Extra(*Npc);
		Npc->FinishSpawning(Spot);
	};
	auto NoExtra = [](AShadowGodsNPCActor&) {};

	// --- The moorings: the ferry (Hob at the mast in the Vale, Wren at the end of the Grand Pier) and ---
	// the dockhands at the Vale's other two masts. Each keeps a mooring (UShadowGodsVoyageSubsystem).
	auto ArrivalYaw = [](FName LandingID)
	{
		const FShadowGodsMooring* Mooring = UShadowGodsVoyageSubsystem::FindMooring(LandingID);
		return Mooring ? Mooring->ArrivalYaw : 0.f;
	};
	auto AtMast = [](const FMooringMast& Mast)
	{
		const FVector2D Keeper = Mast.KeeperSpot();
		return FTransform(FRotator(0.f, Mast.FrontYaw(), 0.f), FVector(Keeper, GetGroundHeight(Keeper) + 100.f));
	};
	{
		Spawn(AtMast(GetFerryMast()), { TEXT("npc_ferry_vale"), TEXT("Ferrymaster Hob"), EShadowGodsNpcRole::Ferry, TEXT("Npc_Ferryman"), nullptr, {
			TEXT("Galeport? Up the Greyspire, on the next updraft. Mind the gap between hull and mast."),
			TEXT("Forty years I've flown this ferry. The mountain hasn't moved, but the pirates have."),
		} }, [&ArrivalYaw](AShadowGodsNPCActor& Npc)
		{
			Npc.MooringID = POI_FerryVale;
			Npc.FerryDestinationID = POI_GaleportFerry;
			Npc.FerryArrivalYaw = ArrivalYaw(POI_GaleportFerry);
			Npc.FerryVoyageLine = TEXT("The ferry rides the Greyspire's updraft, the Vale shrinking below, and docks at Galeport's Grand Pier.");
		});
		Spawn(Plan.NpcSpots.FindChecked(TEXT("npc_ferry_galeport")), { TEXT("npc_ferry_galeport"), TEXT("Ferrymistress Wren"), EShadowGodsNpcRole::Ferry, TEXT("Npc_Ferrywoman"), nullptr, {
			TEXT("Down to the Vale? Hold the rail - the drop off the pier end is the fast way, and the last."),
			TEXT("My brother Hob keeps the mast below. Tell him his cells are leaking again."),
		} }, [&ArrivalYaw](AShadowGodsNPCActor& Npc)
		{
			Npc.MooringID = POI_GaleportFerry;
			Npc.FerryDestinationID = POI_FerryVale;
			Npc.FerryArrivalYaw = ArrivalYaw(POI_FerryVale);
			Npc.FerryVoyageLine = TEXT("The ferry drops away from the pier, spirals down past the cliffs and moors at the mast below Millhaven.");
		});
		Spawn(AtMast(GetDuskwatchMast()), { TEXT("npc_dockhand_duskwatch"), TEXT("Dockhand Tamsin Rook"), EShadowGodsNpcRole::Dockhand, TEXT("Npc_Dockhand"), nullptr, {
			TEXT("Lights on the tower again last night. Purple ones. I keep my lamp turned toward the road."),
			TEXT("The Guild put a mast out here for the captains who won't queue for Hob. Two a month, if that."),
		} }, [](AShadowGodsNPCActor& Npc)
		{
			Npc.MooringID = POI_DuskwatchMast;
		});
		Spawn(AtMast(GetAshgraveMast()), { TEXT("npc_dockhand_ashgrave"), TEXT("Dockhand Ezra Fell"), EShadowGodsNpcRole::Dockhand, TEXT("Npc_Dockhand"), nullptr, {
			TEXT("Quiet berth, this. The neighbours keep to the barrow, mostly."),
			TEXT("Grave-diggers built the footings. You can tell - they're very deep and nobody asked why."),
		} }, [](AShadowGodsNPCActor& Npc)
		{
			Npc.MooringID = POI_AshgraveMast;
		});
	}

	// --- Galeport's people -----------------------------------------------------------------------------
	const FPerson People[] = {
		{ TEXT("npc_galeport_mayor"), TEXT("Mayor Ottilie Vane"), EShadowGodsNpcRole::Storyteller, TEXT("Npc_Mayor"), TEXT("npc_galeport_mayor"), {
			TEXT("Galeport floats on aether and trade. Lately the pirates want both."),
			TEXT("The Wind Hall's doors are open to anyone who'll fight for this city."),
		} },
		{ TEXT("npc_galeport_harbormaster"), TEXT("Harbormaster Brannoc Thale"), EShadowGodsNpcRole::Storyteller, TEXT("Npc_Harbormaster"), TEXT("npc_galeport_harbormaster"), {
			TEXT("Four piers, a dozen hulls a day, and every one of them wants the Grand Pier."),
			TEXT("Watch the gantries. A dropped cask from up here goes through a roof in the Vale."),
		} },
		{ TEXT("npc_galeport_commodore"), TEXT("Commodore Isra Calloway"), EShadowGodsNpcRole::Storyteller, TEXT("Npc_Commodore"), TEXT("npc_galeport_commodore"), {
			TEXT("The Sailors' Guild takes anyone. The Guild keeps few."),
			TEXT("A captain's coat is earned on a pier with a pirate in front of you, not in a hall."),
		} },
		{ TEXT("npc_galeport_alchemist"), TEXT("Master Alchemist Fen Aurel"), EShadowGodsNpcRole::Storyteller, TEXT("Npc_Alchemist"), TEXT("npc_galeport_alchemist"), {
			TEXT("Aether is patient until it isn't. Keep your sparks away from my stills."),
			TEXT("Every hull in this harbour floats on cells I brewed. Remember that when you sneer at the smell."),
		} },
		{ TEXT("npc_galeport_shipwright"), TEXT("Shipwright Dorrit Kael"), EShadowGodsNpcRole::Storyteller, TEXT("Npc_Shipwright"), nullptr, {
			TEXT("She'll be the finest hull on the Greyspire - if I ever get ironwood for her keel."),
			TEXT("Mind the cradle. She's not finished, and neither are my fingers."),
		} },
		{ TEXT("npc_galeport_chandler"), TEXT("Chandler Lisbet Mott"), EShadowGodsNpcRole::Vendor, TEXT("Npc_Chandler"), TEXT("npc_galeport_chandler"), {
			TEXT("Rope, powder, cutlasses, cells - if it flies, I sell for it."),
			TEXT("Pistols are for pirates and Sailors. You look like one or the other."),
		}, TEXT("Shop_Galeport_Chandlery") },
		{ TEXT("npc_galeport_shipbroker"), TEXT("Shipbroker Oswin Larke"), EShadowGodsNpcRole::Vendor, TEXT("Npc_Shipbroker"), TEXT("npc_galeport_shipbroker"), {
			TEXT("Dorrit builds them, I find them captains. She says I oversell her hulls. I say she undersells them."),
			TEXT("A Petrel, friend: offcut oak and a single Works cell. Every child on the Greyspire wants one before they want a sword."),
			TEXT("A Tern leaves the Greyspire at dawn and is drinking in the capital by dusk, if the wind and the cells hold."),
			TEXT("Ugly, slow and always full: a Cormorant pays for itself in a season of ironwood. I'd never say ugly to her face."),
			TEXT("Skuas and Albatrosses go to Captains only, Guild charter. The crown sends no warships, so the Guild built its own - and Vex stole the best of them."),
		}, TEXT("Shop_Galeport_Shipyard") },
		{ TEXT("npc_galeport_lamplighter"), TEXT("Old Pell"), EShadowGodsNpcRole::Storyteller, TEXT("Npc_Lamplighter"), nullptr, {
			TEXT("Forty years I kept the beacon lit. My knees kept it for thirty."),
			TEXT("When the lens burns blue, the whole Vale knows Galeport's awake."),
		} },
		{ TEXT("npc_galeport_cartographer"), TEXT("Cartographer Siv Arden"), EShadowGodsNpcRole::Storyteller, TEXT("Npc_Cartographer"), nullptr, {
			TEXT("The wind round the Greyspire changes every hour. My charts change with it."),
			TEXT("From the overlooks you can see three kingdoms on a clear day, and pirates on a bad one."),
		} },
		{ TEXT("npc_galeport_innkeeper"), TEXT("Marla Gant"), EShadowGodsNpcRole::Storyteller, TEXT("Npc_Innkeeper"), nullptr, {
			TEXT("Welcome to the Gilded Gull. Ale's from the Vale, the stories are from everywhere."),
			TEXT("Fights in the yard, not in my common room."),
		} },
		{ TEXT("npc_galeport_tollwarden"), TEXT("Tollwarden Asher Crane"), EShadowGodsNpcRole::Storyteller, TEXT("Npc_Tollwarden"), nullptr, {
			TEXT("Every cask through Galeport wears my stamp, or it wears a hole in someone's purse."),
			TEXT("Honest trade pays its toll. The other kind pays more, later."),
		} },
		{ TEXT("npc_galeport_beacon"), TEXT("Beacon lens valve"), EShadowGodsNpcRole::Fixture, nullptr, nullptr, {
			TEXT("A brass valve wheel on the aether feed to the beacon's lens."),
		} },
	};
	for (const FPerson& Person : People)
	{
		Spawn(Plan.NpcSpots.FindChecked(Person.QuestNpcID), Person, [&Person](AShadowGodsNPCActor& Npc)
		{
			if (Person.ShopID)
			{
				Npc.GetVendor()->ShopID = Person.ShopID;
			}
		});
	}
	{
		FPerson Shrine{ TEXT("npc_galeport_shrine"), TEXT("Wind Shrine"), EShadowGodsNpcRole::Shrine, nullptr, nullptr, {
			TEXT("The wind turns about the shrine and settles. Your wounds close."),
		} };
		Spawn(Plan.NpcSpots.FindChecked(Shrine.QuestNpcID), Shrine, [](AShadowGodsNPCActor& Npc)
		{
			Npc.RespawnPointID = TEXT("POI_GaleportShrine");
			Npc.BodyColor = ShrineColor;
		});
	}

	// --- Galeport's enemies -------------------------------------------------------------------------
	struct FFoe
	{
		UClass* Class;
		FVector2D Local;
		float LocalYaw;
		FName Encounter;
	};
	TArray<FFoe> Foes;
	auto OnDeck = [&Plan, &Foes](FName DeckName, UClass* Class, float Along, float Lateral, FName Encounter)
	{
		if (const FDeck* Deck = Plan.FindDeck(DeckName))
		{
			Foes.Add({ Class, Deck->At(Along, Lateral), Deck->Angle + 180.f, Encounter });
		}
	};
	auto InYard = [&Plan, &Foes](FName YardName, UClass* Class, float Angle, float Distance, FName Encounter)
	{
		if (const FYard* Yard = Plan.FindYard(YardName))
		{
			const FVector2D Spot = Yard->Center + Polar(AngleOf(Yard->Center) + Angle, Distance);
			Foes.Add({ Class, Spot, AngleOf(-Spot), Encounter });
		}
	};
	const FName EastRaid(TEXT("Encounter_EastPierRaid"));
	const FName WestRaid(TEXT("Encounter_WestPierRaid"));
	const FName Wraiths(TEXT("Encounter_AetherWraiths"));
	const FName Smugglers(TEXT("Encounter_Smugglers"));
	const FName Trial(TEXT("Encounter_GuildTrial"));
	const FName Flagship(TEXT("Encounter_PirateLord"));
	OnDeck(TEXT("EastPier"), AShadowGodsEnemy_SkyPirate::StaticClass(), 1300.f, -140.f, EastRaid);
	OnDeck(TEXT("EastPier"), AShadowGodsEnemy_SkyPirate::StaticClass(), 1650.f, 150.f, EastRaid);
	OnDeck(TEXT("EastPier"), AShadowGodsEnemy_PirateGunner::StaticClass(), 2050.f, 0.f, EastRaid);
	OnDeck(TEXT("WestPier"), AShadowGodsEnemy_SkyPirate::StaticClass(), 1250.f, 140.f, WestRaid);
	OnDeck(TEXT("WestPier"), AShadowGodsEnemy_PirateGunner::StaticClass(), 1750.f, -150.f, WestRaid);
	OnDeck(TEXT("WestPier"), AShadowGodsEnemy_SkyPirate::StaticClass(), 2050.f, 120.f, WestRaid);
	OnDeck(TEXT("SouthPier"), AShadowGodsEnemy_SkyPirate::StaticClass(), 1250.f, -150.f, Flagship);
	OnDeck(TEXT("SouthPier"), AShadowGodsEnemy_SkyPirate::StaticClass(), 1350.f, 150.f, Flagship);
	OnDeck(TEXT("SouthPier"), AShadowGodsEnemy_PirateLord::StaticClass(), 1950.f, 0.f, Flagship);
	OnDeck(TEXT("Slipway"), AShadowGodsEnemy_SkyPirate::StaticClass(), 1100.f, -380.f, Trial);
	OnDeck(TEXT("Slipway"), AShadowGodsEnemy_Smuggler::StaticClass(), 1500.f, 380.f, Trial);
	OnDeck(TEXT("Slipway"), AShadowGodsEnemy_SkyPirate::StaticClass(), 1950.f, 0.f, Trial);
	InYard(TEXT("VatYard"), AShadowGodsEnemy_AetherWraith::StaticClass(), 0.f, 350.f, Wraiths);
	InYard(TEXT("VatYard"), AShadowGodsEnemy_AetherWraith::StaticClass(), 80.f, 380.f, Wraiths);
	InYard(TEXT("VatYard"), AShadowGodsEnemy_AetherWraith::StaticClass(), -80.f, 380.f, Wraiths);
	InYard(TEXT("Warehouses"), AShadowGodsEnemy_Smuggler::StaticClass(), 0.f, 250.f, Smugglers);
	InYard(TEXT("Warehouses"), AShadowGodsEnemy_Smuggler::StaticClass(), 90.f, 260.f, Smugglers);
	InYard(TEXT("Warehouses"), AShadowGodsEnemy_Smuggler::StaticClass(), -90.f, 260.f, Smugglers);
	InYard(TEXT("TavernYard"), AShadowGodsEnemy_Duelist::StaticClass(), 0.f, 120.f, NAME_None);

	for (const FFoe& Foe : Foes)
	{
		const FTransform Transform(FRotator(0.f, ToWorldYaw(Foe.LocalYaw), 0.f), ToWorld(Foe.Local, 110.f));
		AShadowGodsEnemyCharacterBase* Enemy = World->SpawnActorDeferred<AShadowGodsEnemyCharacterBase>(Foe.Class, Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (Enemy)
		{
			Enemy->EncounterID = Foe.Encounter;
			Enemy->FinishSpawning(Transform);
		}
	}
}
