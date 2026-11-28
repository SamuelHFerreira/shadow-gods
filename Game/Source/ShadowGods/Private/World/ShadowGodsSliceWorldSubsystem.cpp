#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "AI/Enemies/ShadowGodsEnemy_Undead.h"
#include "AI/Enemies/ShadowGodsEnemy_Beastkin.h"
#include "AI/Enemies/ShadowGodsEnemy_CultistCaster.h"
#include "AI/Enemies/ShadowGodsEnemy_BarrowWarden.h"
#include "Net/ShadowGodsNPCActor.h"
#include "Items/ShadowGodsVendorComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/SkyAtmosphereComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Engine/PlayerStartPIE.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "World/ShadowGodsNavigationSystem.h"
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

namespace ShadowGodsSliceLayout
{
	// Coordinates in cm. +X is north, +Y is east; Millhaven's square is the origin. The layout
	// follows Game/Docs/vertical-slice-level-blockout.md, compressed to ~180 m across so the slice
	// plays in minutes: Player Start (west) - Millhaven - Thornhollow Wood (east), Duskwatch Tower
	// to the north, the Sunken Field and Ashgrave Barrow beneath it to the south.
	static constexpr float GroundHalfExtent = 9000.f;
	static constexpr float BoundaryWallHeight = 600.f;

	// Duskwatch: a raised platform reached by a ramp from the south.
	static constexpr float TowerPlatformHeight = 400.f;
	static const FVector TowerPlatformCenter(6000.f, 0.f, 0.f);
	static constexpr float TowerPlatformHalfSize = 600.f;
	static constexpr float RampStartX = 4700.f;

	// Ashgrave Barrow: a walled, roofless burial complex. North wall (with the entrance) at
	// BarrowNorthX, an inner wall with a doorway at BarrowInnerX, the burial hall beyond it.
	static constexpr float BarrowNorthX = -5200.f;
	static constexpr float BarrowInnerX = -6400.f;
	static constexpr float BarrowSouthX = -8000.f;
	static constexpr float BarrowHalfWidth = 1400.f;
	static constexpr float BarrowSideWallY = 500.f;
	static constexpr float DoorHalfWidth = 260.f;
	static constexpr float BarrowWallHeight = 450.f;

	// Albedo kept well below 0.5: the low sun plus auto-exposure blew brighter values out to white.
	static const FLinearColor GroundColor(0.16f, 0.085f, 0.035f);
	static const FLinearColor PathColor(0.24f, 0.18f, 0.11f);
	static const FLinearColor StoneColor(0.26f, 0.26f, 0.27f);
	static const FLinearColor DarkStoneColor(0.13f, 0.135f, 0.14f);
	static const FLinearColor BarrowFloorColor(0.09f, 0.09f, 0.1f);
	static const FLinearColor WallColor(0.32f, 0.26f, 0.19f);
	static const FLinearColor RoofColor(0.38f, 0.12f, 0.06f);
	static const FLinearColor TrunkColor(0.22f, 0.13f, 0.07f);
	static const FLinearColor CanopyColor(0.7f, 0.28f, 0.04f);
	static const FLinearColor CanopyColorAlt(0.55f, 0.15f, 0.03f);
	static const FLinearColor GraveColor(0.4f, 0.4f, 0.42f);
	static const FLinearColor ShrineColor(0.95f, 0.85f, 0.45f);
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
	PointsOfInterest.Add(POI_PlayerStart, FVector(0.f, -3600.f, 100.f));
	PointsOfInterest.Add(POI_Millhaven, FVector(0.f, 0.f, 100.f));
	PointsOfInterest.Add(POI_MillhavenShrine, FVector(-350.f, -450.f, 100.f));
	PointsOfInterest.Add(POI_Herald, FVector(350.f, 0.f, 100.f));
	PointsOfInterest.Add(POI_Trader, FVector(0.f, 550.f, 100.f));
	PointsOfInterest.Add(POI_SunkenField, FVector(-3200.f, 0.f, 100.f));
	PointsOfInterest.Add(POI_Thornhollow, FVector(0.f, 5000.f, 100.f));
	PointsOfInterest.Add(POI_ThornhollowClearing, FVector(0.f, 6900.f, 100.f));
	PointsOfInterest.Add(POI_Duskwatch, FVector(RampStartX - 300.f, 0.f, 100.f));
	PointsOfInterest.Add(POI_DuskwatchTop, TowerPlatformCenter + FVector(0.f, 0.f, TowerPlatformHeight + 100.f));
	PointsOfInterest.Add(POI_AshgraveEntrance, FVector(BarrowNorthX + 400.f, 0.f, 100.f));
	PointsOfInterest.Add(POI_AshgraveHall, FVector(-7200.f, 0.f, 100.f));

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
	const FVector RampBottom(RampStartX - 200.f, 0.f, 100.f);
	const FVector RampTop(TowerPlatformCenter.X - TowerPlatformHalfSize + 150.f, 0.f, TowerPlatformHeight + 100.f);

	// Leaving the barrow or tower first, through their single openings.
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
	if (OnTower(GoalLocation) && !OnTower(From))
	{
		OutRoute.Add(RampBottom);
		OutRoute.Add(RampTop);
	}

	OutRoute.Add(GoalLocation);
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

	BuildGeometry();

	// The navmesh covers the walled playable area (see UShadowGodsNavigationSystem).
	if (UShadowGodsNavigationSystem* Navigation = Cast<UShadowGodsNavigationSystem>(FNavigationSystem::GetCurrent<UNavigationSystemV1>(World)))
	{
		const float Extent = ShadowGodsSliceLayout::GroundHalfExtent;
		Navigation->RegisterRuntimeBounds(FBox(FVector(-Extent, -Extent, -200.f), FVector(Extent, Extent, 1500.f)));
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
	}
	if (World->GetNetMode() != NM_Client)
	{
		SpawnGameplayActors();
	}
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
	return Actor;
}

void UShadowGodsSliceWorldSubsystem::SpawnBox(const FVector& Center, const FVector& Size, const FLinearColor& Color, float Yaw)
{
	// The engine cube is 100 cm with its pivot at the centre.
	SpawnBlock(CubeMesh, Center, FRotator(0.f, Yaw, 0.f), Size / 100.f, Color);
}

void UShadowGodsSliceWorldSubsystem::SpawnWallSegment(const FVector& From, const FVector& To, float Height, float Thickness, const FLinearColor& Color)
{
	const FVector Delta = To - From;
	const float Length = Delta.Size2D();
	if (Length < 1.f)
	{
		return;
	}
	const FVector Center = (From + To) * 0.5f + FVector(0.f, 0.f, Height * 0.5f);
	SpawnBox(Center, FVector(Length, Thickness, Height), Color, Delta.Rotation().Yaw);
}

void UShadowGodsSliceWorldSubsystem::BuildGeometry()
{
	using namespace ShadowGodsSliceLayout;

	// --- Ground and the edge of the world ---------------------------------------------------
	SpawnBox(FVector(0.f, 0.f, -50.f), FVector(GroundHalfExtent * 2.f, GroundHalfExtent * 2.f, 100.f), GroundColor);
	const float E = GroundHalfExtent;
	SpawnWallSegment(FVector(-E, -E, 0.f), FVector(E, -E, 0.f), BoundaryWallHeight, 200.f, DarkStoneColor);
	SpawnWallSegment(FVector(E, -E, 0.f), FVector(E, E, 0.f), BoundaryWallHeight, 200.f, DarkStoneColor);
	SpawnWallSegment(FVector(E, E, 0.f), FVector(-E, E, 0.f), BoundaryWallHeight, 200.f, DarkStoneColor);
	SpawnWallSegment(FVector(-E, E, 0.f), FVector(-E, -E, 0.f), BoundaryWallHeight, 200.f, DarkStoneColor);

	// Dirt roads (visual only) from the square to every point of interest.
	SpawnBlock(CubeMesh, FVector(0.f, 1700.f, 1.f), FRotator::ZeroRotator, FVector(4.f, 68.f, 0.02f), PathColor, false);
	SpawnBlock(CubeMesh, FVector(2350.f, 0.f, 1.f), FRotator::ZeroRotator, FVector(47.f, 4.f, 0.02f), PathColor, false);
	SpawnBlock(CubeMesh, FVector(-2600.f, 0.f, 1.f), FRotator::ZeroRotator, FVector(52.f, 4.f, 0.02f), PathColor, false);

	// --- Millhaven: houses around the square, a mill, the shrine ----------------------------
	struct FHouse { FVector Center; float Yaw; };
	const FHouse Houses[] = {
		{ FVector(1250.f, 1150.f, 0.f), 15.f },
		{ FVector(1300.f, -1250.f, 0.f), -10.f },
		{ FVector(-1250.f, 1250.f, 0.f), -20.f },
		{ FVector(-1300.f, -1200.f, 0.f), 8.f },
		{ FVector(750.f, 1950.f, 0.f), 90.f },
		{ FVector(-700.f, -1950.f, 0.f), 85.f },
	};
	for (const FHouse& House : Houses)
	{
		SpawnBox(House.Center + FVector(0.f, 0.f, 175.f), FVector(560.f, 460.f, 350.f), WallColor, House.Yaw);
		SpawnBlock(ConeMesh, House.Center + FVector(0.f, 0.f, 350.f + 110.f), FRotator(0.f, House.Yaw + 45.f, 0.f), FVector(5.f, 5.f, 2.2f), RoofColor, false);
	}
	SpawnBlock(CylinderMesh, FVector(1600.f, -2300.f, 450.f), FRotator::ZeroRotator, FVector(4.f, 4.f, 9.f), WallColor);
	SpawnBox(FVector(1600.f, -2300.f, 800.f), FVector(60.f, 900.f, 60.f), TrunkColor, 30.f);

	// Market stall for the trader, a well in the square.
	SpawnBox(FVector(0.f, 700.f, 50.f), FVector(160.f, 260.f, 100.f), TrunkColor);
	SpawnBlock(CylinderMesh, FVector(-250.f, 250.f, 50.f), FRotator::ZeroRotator, FVector(1.6f, 1.6f, 1.f), StoneColor);

	// Shrine: a pale pillar with a glow.
	const FVector Shrine = PointsOfInterest.FindChecked(POI_MillhavenShrine);
	SpawnBlock(CylinderMesh, FVector(Shrine.X - 120.f, Shrine.Y - 120.f, 150.f), FRotator::ZeroRotator, FVector(0.7f, 0.7f, 3.f), ShrineColor);

	// --- The Sunken Field: graves and broken pillars ----------------------------------------
	FRandomStream FieldRandom(1201);
	for (int32 Index = 0; Index < 26; ++Index)
	{
		const FVector Spot(-3200.f + FieldRandom.FRandRange(-1300.f, 1300.f), FieldRandom.FRandRange(-1600.f, 1600.f), 0.f);
		if (FMath::Abs(Spot.Y) < 350.f)
		{
			continue; // keep the road clear
		}
		if (Index % 5 == 0)
		{
			const float Height = FieldRandom.FRandRange(150.f, 380.f);
			SpawnBlock(CylinderMesh, Spot + FVector(0.f, 0.f, Height * 0.5f), FRotator(FieldRandom.FRandRange(-8.f, 8.f), 0.f, FieldRandom.FRandRange(-8.f, 8.f)), FVector(0.9f, 0.9f, Height / 100.f), StoneColor);
		}
		else
		{
			SpawnBox(Spot + FVector(0.f, 0.f, 45.f), FVector(40.f, 110.f, 90.f), GraveColor, FieldRandom.FRandRange(-25.f, 25.f));
		}
	}

	// --- Thornhollow Wood: trees, with a path to the Alpha's clearing ------------------------
	FRandomStream WoodRandom(4242);
	const FVector Clearing = PointsOfInterest.FindChecked(POI_ThornhollowClearing);
	for (int32 Index = 0; Index < 90; ++Index)
	{
		const FVector Spot(WoodRandom.FRandRange(-2600.f, 2600.f), WoodRandom.FRandRange(3900.f, 8600.f), 0.f);
		const bool bOnPath = FMath::Abs(Spot.X) < 420.f;
		const bool bInClearing = FVector::Dist2D(Spot, Clearing) < 900.f;
		if (bOnPath || bInClearing)
		{
			continue;
		}
		const float TrunkHeight = WoodRandom.FRandRange(450.f, 750.f);
		SpawnBlock(CylinderMesh, Spot + FVector(0.f, 0.f, TrunkHeight * 0.5f), FRotator::ZeroRotator, FVector(0.6f, 0.6f, TrunkHeight / 100.f), TrunkColor);
		const float CanopySize = WoodRandom.FRandRange(2.6f, 4.0f);
		SpawnBlock(SphereMesh, Spot + FVector(0.f, 0.f, TrunkHeight + CanopySize * 30.f), FRotator::ZeroRotator, FVector(CanopySize), (Index % 3 == 0) ? CanopyColorAlt : CanopyColor, false);
	}

	// --- Duskwatch Tower: platform, ramp, broken tower -------------------------------------
	SpawnBox(TowerPlatformCenter + FVector(0.f, 0.f, TowerPlatformHeight * 0.5f), FVector(TowerPlatformHalfSize * 2.f, TowerPlatformHalfSize * 2.f, TowerPlatformHeight), StoneColor);
	{
		// A solid wedge, not a thin slab: with a slab, characters could walk underneath its upper
		// end and get wedged against the platform (found by autoplay). The box is thick enough
		// that its underside sits below the ground everywhere; only its top face is exposed.
		const float RampEndX = TowerPlatformCenter.X - TowerPlatformHalfSize;
		const float Run = RampEndX - RampStartX;
		const float Length = FMath::Sqrt(Run * Run + TowerPlatformHeight * TowerPlatformHeight);
		const float PitchRadians = FMath::Atan2(TowerPlatformHeight, Run);
		const float Thickness = 600.f;
		const FVector SurfaceCenter((RampStartX + RampEndX) * 0.5f, 0.f, TowerPlatformHeight * 0.5f);
		const FVector SurfaceNormal(-FMath::Sin(PitchRadians), 0.f, FMath::Cos(PitchRadians));
		SpawnBlock(CubeMesh, SurfaceCenter - SurfaceNormal * (Thickness * 0.5f), FRotator(FMath::RadiansToDegrees(PitchRadians), 0.f, 0.f),
			FVector(Length / 100.f + 0.4f, 4.f, Thickness / 100.f), DarkStoneColor);
	}
	SpawnBlock(CylinderMesh, TowerPlatformCenter + FVector(300.f, 300.f, TowerPlatformHeight + 600.f), FRotator::ZeroRotator, FVector(4.f, 4.f, 12.f), DarkStoneColor);
	// Parapets (low, so casters stay visible) on three sides.
	const float P = TowerPlatformHalfSize;
	const FVector PC = TowerPlatformCenter + FVector(0.f, 0.f, TowerPlatformHeight);
	SpawnWallSegment(PC + FVector(P, -P, 0.f), PC + FVector(P, P, 0.f), 90.f, 40.f, DarkStoneColor);
	SpawnWallSegment(PC + FVector(-P, P, 0.f), PC + FVector(P, P, 0.f), 90.f, 40.f, DarkStoneColor);
	SpawnWallSegment(PC + FVector(-P, -P, 0.f), PC + FVector(P, -P, 0.f), 90.f, 40.f, DarkStoneColor);

	// --- Ashgrave Barrow: walled rooms with single doorways ---------------------------------
	const float W = BarrowHalfWidth;
	const float H = BarrowWallHeight;
	const float D = DoorHalfWidth;
	// North wall with the entrance.
	SpawnWallSegment(FVector(BarrowNorthX, -W, 0.f), FVector(BarrowNorthX, -D, 0.f), H, 80.f, DarkStoneColor);
	SpawnWallSegment(FVector(BarrowNorthX, D, 0.f), FVector(BarrowNorthX, W, 0.f), H, 80.f, DarkStoneColor);
	// Outer walls.
	SpawnWallSegment(FVector(BarrowNorthX, -W, 0.f), FVector(BarrowSouthX, -W, 0.f), H, 80.f, DarkStoneColor);
	SpawnWallSegment(FVector(BarrowNorthX, W, 0.f), FVector(BarrowSouthX, W, 0.f), H, 80.f, DarkStoneColor);
	SpawnWallSegment(FVector(BarrowSouthX, -W, 0.f), FVector(BarrowSouthX, W, 0.f), H, 80.f, DarkStoneColor);
	// Inner wall with the doorway into the burial hall.
	SpawnWallSegment(FVector(BarrowInnerX, -W, 0.f), FVector(BarrowInnerX, -D, 0.f), H, 80.f, DarkStoneColor);
	SpawnWallSegment(FVector(BarrowInnerX, D, 0.f), FVector(BarrowInnerX, W, 0.f), H, 80.f, DarkStoneColor);
	// Side chamber off the antechamber, with its own doorway.
	SpawnWallSegment(FVector(BarrowNorthX, BarrowSideWallY, 0.f), FVector(-5600.f, BarrowSideWallY, 0.f), H, 60.f, DarkStoneColor);
	SpawnWallSegment(FVector(-6050.f, BarrowSideWallY, 0.f), FVector(BarrowInnerX, BarrowSideWallY, 0.f), H, 60.f, DarkStoneColor);
	// Floor slab and a sarcophagus in the hall.
	SpawnBlock(CubeMesh, FVector((BarrowNorthX + BarrowSouthX) * 0.5f, 0.f, 1.f), FRotator::ZeroRotator, FVector((BarrowNorthX - BarrowSouthX) / 100.f, W * 2.f / 100.f, 0.02f), BarrowFloorColor, false);
	SpawnBox(FVector(-7700.f, 0.f, 50.f), FVector(220.f, 120.f, 100.f), GraveColor);
	// Burial mounds outside (the barrow lies beneath the Sunken Field).
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const float Y = (Index % 2 == 0 ? -1 : 1) * (W + 500.f + Index * 150.f);
		SpawnBlock(SphereMesh, FVector(-6200.f - Index * 400.f, Y, -150.f), FRotator::ZeroRotator, FVector(8.f, 8.f, 4.f), GroundColor);
	}
}

void UShadowGodsSliceWorldSubsystem::BuildLighting()
{
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;

	// A low autumn sun: the eclipse is coming, so the light is warm but long-shadowed.
	if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0.f, 0.f, 3000.f), FRotator(-38.f, 35.f, 0.f), Params))
	{
		UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Sun->GetLightComponent());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensity(7.f);
		Light->SetLightColor(FLinearColor(1.f, 0.82f, 0.62f));
		Light->SetAtmosphereSunLight(true);
		// The sun, not the fill light, drives forward shading / fog (avoids the engine's on-screen warning).
		Light->SetForwardShadingPriority(1);
		Light->SetDynamicShadowDistanceMovableLight(12000.f);
	}

	if (AActor* Sky = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params))
	{
		USkyAtmosphereComponent* Atmosphere = NewObject<USkyAtmosphereComponent>(Sky, TEXT("SkyAtmosphere"));
		Sky->SetRootComponent(Atmosphere);
		Atmosphere->RegisterComponent();
	}

	if (ASkyLight* SkyLight = World->SpawnActorDeferred<ASkyLight>(ASkyLight::StaticClass(), FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		USkyLightComponent* Light = SkyLight->GetLightComponent();
		Light->SetMobility(EComponentMobility::Movable);
		Light->bRealTimeCapture = true;
		Light->bLowerHemisphereIsBlack = false;
		Light->SetLowerHemisphereColor(FLinearColor(0.12f, 0.08f, 0.05f));
		Light->SetIntensity(1.5f);
		SkyLight->FinishSpawning(FTransform::Identity);
		Light->RecaptureSky();
	}

	// Shadow-less cool fill from the opposite side: without it every shadowed face rendered pure
	// black in playtest screenshots (the runtime sky capture contributes little ambient).
	if (ADirectionalLight* Fill = World->SpawnActor<ADirectionalLight>(FVector(0.f, 0.f, 3000.f), FRotator(-30.f, 215.f, 0.f), Params))
	{
		UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Fill->GetLightComponent());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensity(2.2f);
		Light->SetLightColor(FLinearColor(0.6f, 0.68f, 0.9f));
		Light->SetCastShadows(false);
		Light->SetAtmosphereSunLight(false);
	}

	// The coming eclipse hangs over the Vale (GDD/continents/continent-01-valcrest.md): a dark disc
	// high in the northern sky, ringed by a pale corona.
	{
		const FVector EclipseCenter(60000.f, -15000.f, 30000.f);
		SpawnBlock(SphereMesh, EclipseCenter, FRotator::ZeroRotator, FVector(55.f), FLinearColor(0.01f, 0.01f, 0.012f), false);
		SpawnBlock(SphereMesh, EclipseCenter + FVector(400.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(60.f), FLinearColor(0.9f, 0.75f, 0.5f), false);
	}

	// Slight exposure compensation: the blockout reads better a little darker and moodier.
	if (APostProcessVolume* PostProcess = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, Params))
	{
		PostProcess->bUnbound = true;
		PostProcess->Settings.bOverride_AutoExposureBias = true;
		PostProcess->Settings.AutoExposureBias = -0.3f;
		PostProcess->Settings.bOverride_VignetteIntensity = true;
		PostProcess->Settings.VignetteIntensity = 0.5f;
	}

	if (AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0.f, 0.f, -200.f), FRotator::ZeroRotator, Params))
	{
		Fog->GetComponent()->SetFogDensity(0.012f);
		Fog->GetComponent()->SetFogInscatteringColor(FLinearColor(0.45f, 0.32f, 0.25f));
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
	SpawnPointLight(FVector(-5800.f, 0.f, 380.f), FLinearColor(0.5f, 0.65f, 1.f), 6000.f, 1400.f);
	SpawnPointLight(FVector(-7300.f, 0.f, 380.f), FLinearColor(0.4f, 0.55f, 1.f), 8000.f, 1600.f);
	SpawnPointLight(ShadowGodsSliceLayout::TowerPlatformCenter + FVector(0.f, 0.f, 700.f), FLinearColor(0.75f, 0.35f, 1.f), 9000.f, 1500.f);
}

void UShadowGodsSliceWorldSubsystem::SpawnGameplayActors()
{
	UWorld* World = GetWorld();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	// Player start at the western edge of Millhaven, facing the village.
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

	SpawnNpc(PointsOfInterest.FindChecked(POI_Herald), 180.f, [](AShadowGodsNPCActor& Npc)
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

	// Enemies: (class, location, facing, encounter).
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
	const float Top = ShadowGodsSliceLayout::TowerPlatformHeight + 100.f;
	const FEnemySpawn Enemies[] = {
		{ AShadowGodsEnemy_Undead::StaticClass(), FVector(-2900.f, 900.f, 100.f), 0.f, SunkenField },
		{ AShadowGodsEnemy_Undead::StaticClass(), FVector(-3500.f, -700.f, 100.f), 0.f, SunkenField },
		{ AShadowGodsEnemy_Undead::StaticClass(), FVector(-3900.f, 500.f, 100.f), 0.f, SunkenField },

		{ AShadowGodsEnemy_Undead::StaticClass(), FVector(250.f, 4600.f, 100.f), 270.f, Thornhollow },
		{ AShadowGodsEnemy_Undead::StaticClass(), FVector(-300.f, 5600.f, 100.f), 270.f, Thornhollow },
		{ AShadowGodsEnemy_Beastkin::StaticClass(), FVector(0.f, 7200.f, 100.f), 270.f, Thornhollow },

		{ AShadowGodsEnemy_CultistCaster::StaticClass(), FVector(6200.f, -300.f, Top), 180.f, Duskwatch },
		{ AShadowGodsEnemy_CultistCaster::StaticClass(), FVector(6250.f, 350.f, Top), 180.f, Duskwatch },

		{ AShadowGodsEnemy_Undead::StaticClass(), FVector(-5800.f, -700.f, 100.f), 0.f, Ashgrave },
		{ AShadowGodsEnemy_Undead::StaticClass(), FVector(-6050.f, 150.f, 100.f), 0.f, Ashgrave },
		{ AShadowGodsEnemy_CultistCaster::StaticClass(), FVector(-5900.f, 1000.f, 100.f), 180.f, Ashgrave },
		{ AShadowGodsEnemy_BarrowWarden::StaticClass(), FVector(-7350.f, 0.f, 120.f), 0.f, Ashgrave },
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
}
