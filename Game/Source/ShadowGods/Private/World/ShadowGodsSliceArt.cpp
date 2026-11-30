#include "World/ShadowGodsSliceArt.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Art/ShadowGodsLightFlickerComponent.h"
#include "Audio/ShadowGodsAudioSubsystem.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"

using namespace ShadowGodsSliceLayout;

namespace ShadowGodsSliceArtPrivate
{
	float Smooth(float Edge0, float Edge1, float X)
	{
		return FMath::SmoothStep(Edge0, Edge1, X);
	}

	uint8 ToByte(float Value)
	{
		return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Value * 255.f), 0, 255));
	}
}

using namespace ShadowGodsSliceArtPrivate;

FShadowGodsSliceArt::FShadowGodsSliceArt(UWorld& InWorld, UShadowGodsArtSubsystem& InArt, const FShadowGodsSliceArtLayout& InLayout, const TMap<FName, FVector>& InPointsOfInterest)
	: World(InWorld)
	, Art(InArt)
	, Layout(InLayout)
	, PointsOfInterest(InPointsOfInterest)
{
}

int32 FShadowGodsSliceArt::Build()
{
	bHorizon = Art.GetStaticMesh(FString::Printf(TEXT("%s/Meshes/Landscape/SM_Horizon_Vale_Foothills_00.SM_Horizon_Vale_Foothills_00"), UShadowGodsArtSubsystem::MountRoot)) != nullptr;
	BuildTerrain();
	BuildBoundary();
	BuildTown();
	BuildCastle();
	BuildOutskirts();
	BuildGaleport();
	BuildSunkenField();
	BuildThornhollow();
	BuildDuskwatch();
	BuildBarrow();
	BuildSky();
	return Triangles;
}

// --- infrastructure ----------------------------------------------------------------------------

AActor* FShadowGodsSliceArt::Spawn(const FShadowGodsMeshBuilder& Builder, const TCHAR* Label, bool bMovable, bool bCastShadow, const FVector& Offset, float CullDistance, const FVector& Scale)
{
	if (Builder.IsEmpty())
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Name = MakeUniqueObjectName(World.PersistentLevel, AActor::StaticClass(), FName(FString::Printf(TEXT("Art_%s"), Label)));
	AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Actor)
	{
		return nullptr;
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Actor, TEXT("Mesh"));
	Mesh->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(bCastShadow);
	Mesh->SetRelativeLocation(Offset);
	Mesh->SetRelativeScale3D(Scale);
	if (CullDistance > 0.f)
	{
		Mesh->SetCullDistance(CullDistance);
	}
	Actor->SetRootComponent(Mesh);
	Mesh->RegisterComponent();
	Builder.Commit(Mesh, [this](FName Surface) { return MaterialFor(Surface); });
	Triangles += Builder.NumTriangles();
	return Actor;
}

UStaticMeshComponent* FShadowGodsSliceArt::SpawnKitProp(UStaticMesh& Mesh, const FTransform& Transform, const TCHAR* Label)
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Name = MakeUniqueObjectName(World.PersistentLevel, AActor::StaticClass(), FName(FString::Printf(TEXT("Art_%s"), Label)));
	AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), Transform, Params);
	if (!Actor)
	{
		return nullptr;
	}
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Actor, TEXT("Mesh"));
	Component->SetMobility(EComponentMobility::Static);
	Component->SetStaticMesh(&Mesh);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Component->SetCanEverAffectNavigation(false);
	Component->SetGenerateOverlapEvents(false);
	Actor->SetRootComponent(Component);
	Component->SetWorldTransform(Transform);
	Component->RegisterComponent();
	return Component;
}

AActor* FShadowGodsSliceArt::SpawnShipActor(const TCHAR* Label, bool bMovable, const FVector& Location)
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Name = MakeUniqueObjectName(World.PersistentLevel, AActor::StaticClass(), FName(FString::Printf(TEXT("Art_%s"), Label)));
	AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform(Location), Params);
	if (!Actor)
	{
		return nullptr;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
	Root->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	Actor->SetRootComponent(Root);
	Root->SetWorldLocation(Location);
	Root->RegisterComponent();
	return Actor;
}

FString FShadowGodsSliceArt::GetHarbourPropPath(const TCHAR* Name)
{
	return FString::Printf(TEXT("%s/Meshes/Harbour/SM_Harbour_%s.SM_Harbour_%s"), UShadowGodsArtSubsystem::MountRoot, Name, Name);
}

UStaticMesh* FShadowGodsSliceArt::GetHarbourProp(const TCHAR* Name)
{
	return Art.GetStaticMesh(GetHarbourPropPath(Name));
}

AActor* FShadowGodsSliceArt::SpawnStaticMesh(UStaticMesh* Mesh, const TCHAR* Label, const FVector& Offset, bool bCastShadow)
{
	if (!Mesh)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Name = MakeUniqueObjectName(World.PersistentLevel, AActor::StaticClass(), FName(FString::Printf(TEXT("Art_%s"), Label)));
	AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Actor)
	{
		return nullptr;
	}
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Actor, TEXT("Mesh"));
	Component->SetMobility(EComponentMobility::Static);
	Component->SetStaticMesh(Mesh);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(bCastShadow);
	Component->SetRelativeLocation(Offset);
	Actor->SetRootComponent(Component);
	Component->RegisterComponent();
	return Actor;
}

UMaterialInterface* FShadowGodsSliceArt::MaterialFor(FName Surface)
{
	if (UMaterialInterface** Found = Materials.Find(Surface))
	{
		return *Found;
	}
	UMaterialInterface* Result = Art.ResolveBuilderSurface(Surface);
	Materials.Add(Surface, Result);
	return Result;
}

void FShadowGodsSliceArt::SpawnLight(const FVector& Location, const FLinearColor& Color, float Intensity, float Radius, bool bFlicker, float FireVolume)
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	APointLight* Point = World.SpawnActor<APointLight>(Location, FRotator::ZeroRotator, Params);
	if (!Point)
	{
		return;
	}
	UPointLightComponent* Light = Cast<UPointLightComponent>(Point->GetLightComponent());
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetLightColor(Color);
	Light->SetIntensity(Intensity);
	Light->SetAttenuationRadius(Radius);
	Light->SetCastShadows(false);
	if (bFlicker)
	{
		UShadowGodsLightFlickerComponent* Flicker = NewObject<UShadowGodsLightFlickerComponent>(Point);
		Flicker->RegisterComponent();
		Flicker->Setup(Light);
	}
	if (FireVolume > 0.f)
	{
		if (UShadowGodsAudioSubsystem* Audio = UShadowGodsAudioSubsystem::Get(&World))
		{
			Audio->AttachLoop(Point->GetRootComponent(), TEXT("Loop_Fire"), FireVolume);
		}
	}
}

// --- the citadel -------------------------------------------------------------------------------

namespace ShadowGodsCastleArt
{
	/**
	 * A pointed arch's outline (X across, Y up, base on Y = 0): straight jambs, then two arcs of
	 * radius Width * RadiusScale meeting at the apex (1 = equilateral; lower is blunter).
	 */
	TArray<FVector2D> PointedArch(float Width, float Height, float RadiusScale)
	{
		const float A = Width * 0.5f;
		const float R = FMath::Max(A + 1.f, Width * RadiusScale);
		const float Rise = FMath::Sqrt(R * R - (R - A) * (R - A));
		const float Spring = FMath::Max(0.f, Height - Rise);
		const float Sweep = FMath::Acos((R - A) / R);
		constexpr int32 Steps = 6;
		TArray<FVector2D> Outline = { FVector2D(-A, 0.f), FVector2D(A, 0.f) };
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const float Angle = Sweep * Step / Steps;
			Outline.Add(FVector2D(A - R + R * FMath::Cos(Angle), Spring + R * FMath::Sin(Angle)));
		}
		for (int32 Step = Steps - 1; Step >= 0; --Step)
		{
			const float Angle = Sweep * Step / Steps;
			Outline.Add(FVector2D(-(A - R + R * FMath::Cos(Angle)), Spring + R * FMath::Sin(Angle)));
		}
		return Outline;
	}

	/** Half the opening's width at height Z inside the arch above (same parameters as PointedArch). */
	float ArchHalfWidthAt(float Width, float Height, float Z, float RadiusScale)
	{
		const float A = Width * 0.5f;
		const float R = FMath::Max(A + 1.f, Width * RadiusScale);
		const float Spring = FMath::Max(0.f, Height - FMath::Sqrt(R * R - (R - A) * (R - A)));
		if (Z <= Spring)
		{
			return A;
		}
		const float Above = Z - Spring;
		return Above >= R ? 0.f : FMath::Max(0.f, FMath::Sqrt(R * R - Above * Above) - (R - A));
	}

	/** An arched slab standing on Base, its face across Along (the current space's up stays up). */
	void AddArchedPanel(FShadowGodsMeshBuilder& Builder, FName Surface, const FVector& Base, const FVector& Along, float Width, float Height, float Depth, float RadiusScale)
	{
		const FTransform Parent = Builder.GetTransform();
		Builder.SetTransform(FTransform(FRotationMatrix::MakeFromXY(Along, FVector::UpVector).ToQuat(), Base) * Parent);
		Builder.AddExtrudedPolygon(Surface, PointedArch(Width, Height, RadiusScale), Depth);
		Builder.SetTransform(Parent);
	}

	/** A lancet window on a wall face: a pale surround, the glass (or darkness) proud of it, a mullion and a sill. */
	void AddLancet(FShadowGodsMeshBuilder& Builder, FName Glass, const FVector& Base, const FVector& Along, const FVector& Out, float Width, float Height, FName Surround)
	{
		AddArchedPanel(Builder, Surround, Base + Out * 4.f, Along, Width + 26.f, Height + 18.f, 8.f);
		AddArchedPanel(Builder, Glass, Base + Out * 8.f + FVector(0.f, 0.f, 9.f), Along, Width, Height - 4.f, 4.f);
		if (Width > 70.f)
		{
			Builder.AddBeam(Surround, Base + Out * 11.f + FVector(0.f, 0.f, 9.f), Base + Out * 11.f + FVector(0.f, 0.f, Height - Width * 0.75f), 7.f);
		}
		Builder.AddOrientedBox(Surround, Base + Out * 9.f, FRotationMatrix::MakeFromXY(Along, FVector::UpVector).Rotator(), FVector(Width * 0.5f + 18.f, 6.f, 9.f));
	}

	/** A round window with spokes of tracery, facing Out. */
	void AddRoseWindow(FShadowGodsMeshBuilder& Builder, FName Glass, const FVector& Center, const FVector& Out, float Radius)
	{
		const FTransform Parent = Builder.GetTransform();
		Builder.SetTransform(FTransform(FRotationMatrix::MakeFromZ(Out).ToQuat(), Center) * Parent);
		Builder.AddCylinder(Trim, FVector(0.f, 0.f, -6.f), Radius + 28.f, Radius + 28.f, 14.f, 28, true, true);
		Builder.AddCylinder(Glass, FVector(0.f, 0.f, 6.f), Radius, Radius, 5.f, 28, false, true);
		Builder.AddCylinder(Trim, FVector(0.f, 0.f, 6.f), Radius * 0.26f, Radius * 0.26f, 9.f, 14, false, true);
		for (int32 Spoke = 0; Spoke < 12; ++Spoke)
		{
			const float Angle = 2.f * PI * Spoke / 12;
			const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			Builder.AddBeam(Trim, Direction * Radius * 0.26f + FVector(0.f, 0.f, 13.f), Direction * Radius + FVector(0.f, 0.f, 13.f), 6.f);
		}
		TArray<FVector> Ring;
		TArray<float> Radii;
		for (int32 Step = 0; Step <= 36; ++Step)
		{
			const float Angle = 2.f * PI * Step / 36;
			Ring.Add(FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Radius * 0.64f + FVector(0.f, 0.f, 13.f));
			Radii.Add(3.5f);
		}
		Builder.AddTube(Trim, Ring, Radii, 5, false);
		Builder.SetTransform(Parent);
	}

	/** A needle spire of slate with banding and a gilded finial. */
	void AddSpire(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Radius, float Height, int32 Sides)
	{
		Builder.AddCone(Slate, Base, Base + FVector(0.f, 0.f, Height), Radius, Sides);
		for (float Fraction : { 0.28f, 0.56f })
		{
			const float Band = Height * 0.015f;
			Builder.AddCylinder(Steel, Base + FVector(0.f, 0.f, Height * Fraction), Radius * (1.f - Fraction) + 3.f, Radius * (1.f - Fraction - 0.015f) + 3.f, Band, Sides, false, false);
		}
		const FVector Tip = Base + FVector(0.f, 0.f, Height);
		const float Rod = FMath::Max(3.f, Radius * 0.025f);
		Builder.AddBeam(Gold, Tip - FVector(0.f, 0.f, Height * 0.04f), Tip + FVector(0.f, 0.f, Height * 0.07f), Rod);
		Builder.AddBlob(Gold, Tip + FVector(0.f, 0.f, Height * 0.015f), FVector(Rod * 2.4f), 1, 0.f, 1.f);
		Builder.AddBeam(Gold, Tip + FVector(-Rod * 5.f, 0.f, Height * 0.05f), Tip + FVector(Rod * 5.f, 0.f, Height * 0.05f), Rod * 0.8f);
	}

	/** A slender pinnacle: a shaft, a pale collar, a pointed cap and a knob. */
	void AddPinnacle(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Size, float Height, FName Surface)
	{
		Builder.AddBox(Surface, Base + FVector(0.f, 0.f, Height * 0.2f), FVector(Size, Size, Height * 0.2f));
		Builder.AddBox(Trim, Base + FVector(0.f, 0.f, Height * 0.4f + 3.f), FVector(Size + 4.f, Size + 4.f, 4.f));
		Builder.AddCone(Surface, Base + FVector(0.f, 0.f, Height * 0.4f + 7.f), Base + FVector(0.f, 0.f, Height), Size * 1.2f, 8);
		Builder.AddBlob(Trim, Base + FVector(0.f, 0.f, Height + 4.f), FVector(Size * 0.32f), 1, 0.f, 1.f);
	}

}

void FShadowGodsSliceArt::AddRoundTower(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Radius, float Height, float SpireHeight, const FVector& Outward, FName WindowGlow, FName Stone, bool bConicalCap)
{
	using namespace ShadowGodsCastleArt;
	constexpr int32 Sides = 28;
	const float Crown = Height - 90.f;
	Builder.AddCylinder(Stone, Base, Radius + ShadowGodsSliceLayout::CastleBatter, Radius, 200.f, Sides, false, false, 2.f, 2);
	Builder.AddCylinder(Stone, Base + FVector(0.f, 0.f, 200.f), Radius, Radius - 8.f, Crown - 200.f, Sides, false, false, 2.5f, 6);
	for (float Z : { 200.f, Height * 0.46f })
	{
		Builder.AddCylinder(Trim, Base + FVector(0.f, 0.f, Z), Radius + 7.f, Radius + 6.f, 14.f, Sides, false, true);
	}
	// The crown flares out on a ring of corbels.
	Builder.AddCylinder(Stone, Base + FVector(0.f, 0.f, Crown), Radius - 8.f, Radius + 26.f, 90.f, Sides, false, false);
	for (int32 Corbel = 0; Corbel < 22; ++Corbel)
	{
		const float Angle = 2.f * PI * Corbel / 22;
		const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		Builder.AddOrientedBox(Trim, Base + Direction * (Radius + 4.f) + FVector(0.f, 0.f, Crown + 26.f), FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FVector(14.f, 8.f, 26.f));
	}
	Builder.AddCylinder(Stone, Base + FVector(0.f, 0.f, Height), Radius + 26.f, Radius + 26.f, 50.f, Sides, false, true);
	for (int32 Merlon = 0; Merlon < 12; ++Merlon)
	{
		const float Angle = 2.f * PI * (Merlon + 0.5f) / 12;
		const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		Builder.AddOrientedBox(Stone, Base + Direction * (Radius + 18.f) + FVector(0.f, 0.f, Height + 82.f), FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FVector(10.f, 24.f, 32.f), 1.5f);
	}
	if (bConicalCap)
	{
		// A steep slate cap over the crown, like the town's towers.
		Builder.AddCone(Slate, Base + FVector(0.f, 0.f, Height + 40.f), Base + FVector(0.f, 0.f, Height + 40.f + SpireHeight), Radius + 40.f, 16);
		Builder.AddBeam(Rust, Base + FVector(0.f, 0.f, Height + SpireHeight), Base + FVector(0.f, 0.f, Height + SpireHeight + 120.f), 4.f);
	}
	else
	{
		AddSpire(Builder, Base + FVector(0.f, 0.f, Height + 30.f), Radius + 4.f, SpireHeight, 16);
	}

	// Arrow slits on three sides of the outward face, at two levels; a lit window near the top.
	const float OutYaw = FMath::RadiansToDegrees(FMath::Atan2(Outward.Y, Outward.X));
	for (float Offset : { -55.f, 0.f, 55.f })
	{
		const float Angle = FMath::DegreesToRadians(OutYaw + Offset);
		const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		for (float Fraction : { 0.3f, 0.62f })
		{
			Builder.AddOrientedBox(Void, Base + Direction * (Radius - 3.f) + FVector(0.f, 0.f, Height * Fraction), FRotator(0.f, OutYaw + Offset, 0.f), FVector(5.f, 7.f, 42.f));
		}
	}
	const FVector Along(-Outward.Y, Outward.X, 0.f);
	AddLancet(Builder, WindowGlow, Base + Outward * (Radius - 12.f) + FVector(0.f, 0.f, Height * 0.72f), Along, Outward, 48.f, 130.f);
}


/** A square belfry tower: clasping buttresses, paired belfry lancets, corner pinnacles, an octagonal spire. */
void FShadowGodsSliceArt::AddBelfryTower(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Half, float Height, float SpireHeight, FName Glow, FName Stone)
{
	using namespace ShadowGodsCastleArt;
	Builder.AddBox(Stone, Base + FVector(0.f, 0.f, Height * 0.5f), FVector(Half, Half, Height * 0.5f));
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			for (int32 Stage = 0; Stage < 3; ++Stage)
			{
				const float Z0 = Height * 0.3f * Stage;
				const float Z1 = Stage == 2 ? Height : Height * 0.3f * (Stage + 1);
				const float Size = 30.f - Stage * 6.f;
				const float Inset = Stage * 7.f;
				Builder.AddRoughBox(Stone, Base + FVector(SX * (Half + 12.f - Inset), SY * (Half + 12.f - Inset), (Z0 + Z1) * 0.5f), FVector(Size, Size, (Z1 - Z0) * 0.5f), 1.5f);
			}
		}
	}
	for (float Fraction : { 0.3f, 0.6f })
	{
		Builder.AddBox(Trim, Base + FVector(0.f, 0.f, Height * Fraction), FVector(Half + 7.f, Half + 7.f, 7.f));
	}
	const FVector Faces[] = { FVector(1.f, 0.f, 0.f), FVector(-1.f, 0.f, 0.f), FVector(0.f, 1.f, 0.f), FVector(0.f, -1.f, 0.f) };
	for (const FVector& Out : Faces)
	{
		const FVector Along(-Out.Y, Out.X, 0.f);
		for (int32 Pair = -1; Pair <= 1; Pair += 2)
		{
			AddLancet(Builder, Glow, Base + Out * Half + Along * (Pair * Half * 0.38f) + FVector(0.f, 0.f, Height * 0.64f), Along, Out, Half * 0.42f, Height * 0.27f);
		}
		AddLancet(Builder, Void, Base + Out * Half + FVector(0.f, 0.f, Height * 0.36f), Along, Out, Half * 0.3f, Height * 0.15f);
	}
	Builder.AddBox(Trim, Base + FVector(0.f, 0.f, Height + 10.f), FVector(Half + 16.f, Half + 16.f, 10.f));
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			AddPinnacle(Builder, Base + FVector(SX * (Half + 2.f), SY * (Half + 2.f), Height + 20.f), 20.f, 420.f, Stone);
		}
	}
	AddSpire(Builder, Base + FVector(0.f, 0.f, Height + 20.f), Half * 0.92f, SpireHeight, 8);
}
void FShadowGodsSliceArt::BuildCastle()
{
	using namespace ShadowGodsCastleArt;
	BuildCrag();
	// Everything below stands on the crag's terrace: built from the ground plane, spawned raised.
	const FVector Lift(0.f, 0.f, CastleRockHeight);
	const float S = CastleHalfSize;
	const float T = CastleWallThickness;
	const float H = CastleWallHeight;

	// --- The curtain wall, its towers and the gatehouse -----------------------------------------
	FShadowGodsMeshBuilder Walls(7000);
	// Each side in its own frame: +X out of the castle, +Y along the wall. The gate is in the west side.
	const float SideYaws[] = { -90.f, 0.f, 90.f, 180.f };
	for (float Yaw : SideYaws)
	{
		const bool bGateSide = Yaw == -90.f;
		Walls.SetTransform(FTransform(FRotator(0.f, Yaw, 0.f)));
		auto Clear = [bGateSide](float Y, float Margin) { return !bGateSide || FMath::Abs(Y) > GateTowerOffset + GateTowerRadius + Margin; };

		Walls.AddBox(Stone, FVector(S - T * 0.5f, 0.f, H * 0.5f), FVector(T * 0.5f, S, H * 0.5f));
		// A battered skirt, then a plinth course.
		Walls.AddQuad(Stone, FVector(S + CastleBatter, -S, 0.f), FVector(S + CastleBatter, S, 0.f), FVector(S, S, 200.f), FVector(S, -S, 200.f), FVector(1.f, 0.f, 0.25f));
		Walls.AddRoughBox(Trim, FVector(S + 5.f, 0.f, 206.f), FVector(8.f, S, 7.f), 1.f);
		// Pilaster buttresses.
		for (float Y = -S + 250.f; Y < S - 200.f; Y += 500.f)
		{
			if (Clear(Y, 60.f))
			{
				Walls.AddRoughBox(Stone, FVector(S + 18.f, Y, 430.f), FVector(20.f, 38.f, 430.f), 2.f);
			}
		}
		// Arrow slits between the buttresses (the gate side has the banners there instead).
		for (float Y : { -500.f, 500.f })
		{
			if (!bGateSide)
			{
				for (float Z : { 420.f, 640.f })
				{
					Walls.AddBox(Void, FVector(S + 1.f, Y, Z), FVector(4.f, 7.f, 42.f));
				}
			}
		}
		// Machicolations: a projecting parapet on corbels, crenellated.
		Walls.AddBox(Stone, FVector(S - T * 0.5f + 20.f, 0.f, H - 10.f), FVector(T * 0.5f + 20.f, S, 30.f));
		for (float Y = -S + 60.f; Y < S - 40.f; Y += 62.f)
		{
			Walls.AddBox(Trim, FVector(S + 18.f, Y, H - 70.f), FVector(16.f, 10.f, 28.f));
		}
		for (float Y = -S + 70.f; Y < S - 50.f; Y += 112.f)
		{
			if (Clear(Y, 10.f))
			{
				Walls.AddRoughBox(Stone, FVector(S + 24.f, Y, H + 60.f), FVector(15.f, 32.f, 40.f), 1.5f);
			}
		}
		// The king's banners hang from the parapet: two on the gate side, one on each other side.
		for (float Y : bGateSide ? TArray<float>{ -650.f, 650.f } : TArray<float>{ 0.f })
		{
			AddBanner(Walls, FVector(S + 46.f, Y, H - 60.f), 0.f, 430.f, TEXT("Cloth_Rough:Crimson"), true);
		}
	}
	Walls.ResetTransform();

	// Corner towers: lit windows on the two facing the town's approach, dark on the far side.
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			const FVector Outward = FVector(SX, SY, 0.f).GetSafeNormal();
			AddRoundTower(Walls, FVector(SX * S, SY * S, 0.f), CastleTowerRadius, CastleTowerHeight, 950.f, Outward, SY < 0 ? WarmGlow : Void);
		}
	}

	// The gatehouse: two towers, a crenellated block between them, a bretèche over the gate, the
	// portcullis down.
	const float GateFront = -S - 40.f;
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		AddRoundTower(Walls, FVector(Side * GateTowerOffset, -S, 0.f), GateTowerRadius, GateTowerHeight, 680.f, FVector(Side * 0.35f, -1.f, 0.f).GetSafeNormal(), WarmGlow);
	}
	Walls.AddBox(Stone, FVector(0.f, -S + 50.f, 575.f), FVector(GateTowerOffset, 90.f, 575.f));
	Walls.AddBox(Trim, FVector(0.f, GateFront, 1150.f), FVector(GateTowerOffset + 10.f, 12.f, 10.f));
	for (float X = -GateTowerOffset + 40.f; X < GateTowerOffset - 20.f; X += 100.f)
	{
		Walls.AddRoughBox(Stone, FVector(X, GateFront + 14.f, 1200.f), FVector(30.f, 14.f, 40.f), 1.5f);
	}
	Walls.AddBox(Stone, FVector(0.f, GateFront - 38.f, 740.f), FVector(170.f, 36.f, 60.f));
	for (float X = -150.f; X <= 150.f; X += 50.f)
	{
		Walls.AddBox(Trim, FVector(X, GateFront - 30.f, 662.f), FVector(10.f, 26.f, 22.f));
	}
	for (float X : { -120.f, 0.f, 120.f })
	{
		Walls.AddRoughBox(Stone, FVector(X, GateFront - 60.f, 830.f), FVector(26.f, 12.f, 30.f), 1.f);
	}
	// The gate: a deep pointed arch, darkness behind an iron portcullis.
	{
		const float Width = GateHalfWidth * 2.f;
		const float Height = 580.f;
		AddArchedPanel(Walls, Trim, FVector(0.f, GateFront - 6.f, 0.f), FVector(1.f, 0.f, 0.f), Width + 80.f, Height + 60.f, 12.f);
		AddArchedPanel(Walls, Void, FVector(0.f, GateFront - 12.f, 0.f), FVector(1.f, 0.f, 0.f), Width, Height, 8.f);
		const float BarsY = GateFront - 20.f;
		for (float X = -GateHalfWidth + 15.f; X < GateHalfWidth - 5.f; X += 30.f)
		{
			// Each bar rises until it meets the arch.
			float Top = 0.f;
			while (Top < Height && ArchHalfWidthAt(Width, Height, Top) >= FMath::Abs(X) + 4.f)
			{
				Top += 5.f;
			}
			Walls.AddBeam(Rust, FVector(X, BarsY, 0.f), FVector(X, BarsY, Top), 6.f);
		}
		for (float Z = 70.f; Z < Height - 40.f; Z += 80.f)
		{
			const float HalfWidth = ArchHalfWidthAt(Width, Height, Z) - 6.f;
			if (HalfWidth > 10.f)
			{
				Walls.AddBeam(Rust, FVector(-HalfWidth, BarsY - 3.f, Z), FVector(HalfWidth, BarsY - 3.f, Z), 7.f);
			}
		}
	}
	Spawn(Walls, TEXT("CastleWalls"), false, true, Lift);

	// Braziers either side of the gate.
	{
		FShadowGodsMeshBuilder Fires(7050);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			AddBrazier(Fires, FVector(Side * 560.f, -S - 260.f, CastleRockHeight));
		}
		Spawn(Fires, TEXT("CastleFires"));
	}

	// --- The keep: a gothic cathedral-fortress -----------------------------------------------------
	// Nave along Y with its west front towards the gate, aisles and flying buttresses on both sides,
	// a polygonal apse to the east, twin belfry towers on the front and a lantern tower with the
	// tallest spire over the middle.
	FShadowGodsMeshBuilder Keep(7100);
	const float NaveHalf = 380.f;
	const float NaveFront = -560.f;
	const float NaveBack = 380.f;
	const float NaveHeight = 2000.f;
	const float NaveMid = (NaveFront + NaveBack) * 0.5f;
	const float NaveHalfLength = (NaveBack - NaveFront) * 0.5f;
	const float RoofRise = 760.f;

	Keep.AddBox(Stone, FVector(0.f, NaveMid, NaveHeight * 0.5f), FVector(NaveHalf, NaveHalfLength, NaveHeight * 0.5f));
	Keep.AddBox(Trim, FVector(0.f, NaveMid, NaveHeight + 8.f), FVector(NaveHalf + 14.f, NaveHalfLength + 4.f, 10.f));
	Keep.SetTransform(FTransform(FRotator(0.f, 90.f, 0.f), FVector(0.f, NaveMid, NaveHeight + 16.f)));
	Keep.AddGableRoof(Slate, Stone, FVector::ZeroVector, NaveBack - NaveFront, NaveHalf * 2.f, RoofRise, 26.f, 18.f);
	Keep.ResetTransform();
	// Iron cresting along the ridge.
	for (float Y = NaveFront + 40.f; Y < NaveBack - 20.f; Y += 70.f)
	{
		Keep.AddCone(Steel, FVector(0.f, Y, NaveHeight + 16.f + RoofRise - 4.f), FVector(0.f, Y, NaveHeight + 16.f + RoofRise + 70.f), 7.f, 4);
	}

	// Aisles with lean-to roofs.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		Keep.AddBox(Stone, FVector(Side * 490.f, NaveMid, 425.f), FVector(110.f, NaveHalfLength, 425.f));
		Keep.AddQuad(Slate, FVector(Side * NaveHalf, NaveFront, 1100.f), FVector(Side * NaveHalf, NaveBack, 1100.f), FVector(Side * 625.f, NaveBack, 860.f), FVector(Side * 625.f, NaveFront, 860.f), FVector(Side * 0.7f, 0.f, 1.f));
	}

	// Bays: wall buttresses, flying buttresses over the aisles to outer piers, clerestory lancets between.
	const float Bays[] = { -400.f, -160.f, 80.f, 320.f };
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const FVector Out(Side, 0.f, 0.f);
		for (float Y : Bays)
		{
			Keep.AddBox(Stone, FVector(Side * (NaveHalf + 20.f), Y, NaveHeight * 0.5f), FVector(20.f, 32.f, NaveHeight * 0.5f));
			AddPinnacle(Keep, FVector(Side * (NaveHalf + 20.f), Y, NaveHeight + 16.f), 16.f, 320.f);

			Keep.AddRoughBox(Stone, FVector(Side * 730.f, Y, 700.f), FVector(42.f, 46.f, 700.f), 2.f);
			Keep.AddBox(Trim, FVector(Side * 730.f, Y, 1404.f), FVector(48.f, 52.f, 6.f));
			AddPinnacle(Keep, FVector(Side * 730.f, Y, 1410.f), 28.f, 440.f);

			// The flyer: a straight strut on top, an arch beneath, two struts between.
			const FVector StrutFrom(Side * 700.f, Y, 1380.f);
			const FVector StrutTo(Side * (NaveHalf + 40.f), Y, 1840.f);
			Keep.AddBeam(Stone, StrutFrom, StrutTo, 30.f);
			TArray<FVector> Arch;
			TArray<float> Radii;
			for (int32 Step = 0; Step <= 8; ++Step)
			{
				const float Fraction = Step / 8.f;
				Arch.Add(FVector(Side * FMath::Lerp(700.f, NaveHalf + 40.f, Fraction), Y, 1160.f + 500.f * FMath::Sin(Fraction * HALF_PI)));
				Radii.Add(14.f);
			}
			Keep.AddTube(Trim, Arch, Radii, 6, false);
			for (float Fraction : { 0.35f, 0.68f })
			{
				const FVector Top = FMath::Lerp(StrutFrom, StrutTo, Fraction);
				Keep.AddBeam(Trim, FVector(Top.X, Y, 1160.f + 500.f * FMath::Sin(Fraction * HALF_PI)), Top, 8.f);
			}
		}
		for (float Y : { -280.f, -40.f, 200.f })
		{
			AddLancet(Keep, ColdGlow, FVector(Side * (NaveHalf - 2.f), Y, 1260.f), FVector(0.f, 1.f, 0.f), Out, 120.f, 560.f);
		}
	}

	// The apse: a ten-sided chevet with tall lancets and its own conical roof.
	{
		const FVector Apse(0.f, NaveBack, 0.f);
		Keep.AddCylinder(Stone, Apse, NaveHalf, NaveHalf, NaveHeight, 10, false, false, 1.5f, 4);
		Keep.AddCylinder(Trim, Apse + FVector(0.f, 0.f, NaveHeight), NaveHalf + 14.f, NaveHalf + 14.f, 16.f, 10, false, true);
		Keep.AddCone(Slate, Apse + FVector(0.f, 0.f, NaveHeight + 16.f), Apse + FVector(0.f, 0.f, NaveHeight + 640.f), NaveHalf + 30.f, 10);
		const float FaceRadius = NaveHalf * FMath::Cos(PI / 10.f);
		for (int32 Face = 0; Face < 10; ++Face)
		{
			const float Angle = PI / 10.f + 2.f * PI * Face / 10;
			const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			if (Out.Y < 0.2f)
			{
				continue; // inside the nave
			}
			AddLancet(Keep, ColdGlow, Apse + Out * (FaceRadius - 2.f) + FVector(0.f, 0.f, 1000.f), FVector(-Out.Y, Out.X, 0.f), Out, 100.f, 720.f);
			const FVector Corner(FMath::Cos(Angle + PI / 10.f), FMath::Sin(Angle + PI / 10.f), 0.f);
			Keep.AddRoughBox(Stone, Apse + Corner * (NaveHalf + 18.f) + FVector(0.f, 0.f, NaveHeight * 0.5f), FVector(22.f, 22.f, NaveHeight * 0.5f), 1.5f);
			AddPinnacle(Keep, Apse + Corner * (NaveHalf + 18.f) + FVector(0.f, 0.f, NaveHeight + 16.f), 16.f, 300.f);
		}
	}

	// The west front: twin belfry towers, a portal under a gable, a gallery of niches, the rose window.
	const float TowerHalf = 150.f;
	const float FrontY = -800.f;
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		AddBelfryTower(Keep, FVector(Side * 330.f, FrontY + TowerHalf, 0.f), TowerHalf, 3200.f, 1850.f, Side < 0 ? ColdGlow : Void);
	}
	Keep.AddBox(Stone, FVector(0.f, (FrontY + NaveFront) * 0.5f, 1075.f), FVector(180.f, (NaveFront - FrontY) * 0.5f, 1075.f));
	{
		// The front's gable, then the portal: stepped orders, dark doors, a crocketed gable above.
		const FVector Out(0.f, -1.f, 0.f);
		const FVector Across(1.f, 0.f, 0.f);
		Keep.SetTransform(FTransform(FRotationMatrix::MakeFromXY(Across, FVector::UpVector).ToQuat(), FVector(0.f, FrontY + 20.f, 2150.f)));
		Keep.AddExtrudedPolygon(Stone, { FVector2D(-180.f, 0.f), FVector2D(180.f, 0.f), FVector2D(0.f, 520.f) }, 40.f);
		Keep.ResetTransform();
		AddPinnacle(Keep, FVector(0.f, FrontY + 20.f, 2650.f), 18.f, 360.f);

		AddArchedPanel(Keep, Trim, FVector(0.f, FrontY - 6.f, 0.f), Across, 340.f, 640.f, 12.f);
		AddArchedPanel(Keep, Stone, FVector(0.f, FrontY - 12.f, 0.f), Across, 290.f, 590.f, 8.f);
		AddArchedPanel(Keep, DarkPlanks, FVector(0.f, FrontY - 17.f, 0.f), Across, 230.f, 530.f, 6.f);
		for (float Z : { 120.f, 300.f })
		{
			Keep.AddBeam(Rust, FVector(-110.f, FrontY - 21.f, Z), FVector(110.f, FrontY - 21.f, Z), 6.f);
		}
		Keep.SetTransform(FTransform(FRotationMatrix::MakeFromXY(Across, FVector::UpVector).ToQuat(), FVector(0.f, FrontY - 14.f, 640.f)));
		Keep.AddExtrudedPolygon(Trim, { FVector2D(-200.f, 0.f), FVector2D(200.f, 0.f), FVector2D(0.f, 330.f) }, 14.f);
		Keep.ResetTransform();
		AddPinnacle(Keep, FVector(0.f, FrontY - 14.f, 965.f), 10.f, 160.f);

		Keep.AddBox(Trim, FVector(0.f, FrontY - 6.f, 1080.f), FVector(185.f, 8.f, 8.f));
		for (float X = -125.f; X <= 126.f; X += 62.5f)
		{
			AddArchedPanel(Keep, Void, FVector(X, FrontY - 4.f, 1090.f), Across, 38.f, 150.f, 6.f);
		}
		AddRoseWindow(Keep, ColdGlow, FVector(0.f, FrontY - 4.f, 1560.f), Out, 165.f);
	}

	// The lantern tower over the nave: eight tall lancets, pinnacles at its corners, the great spire.
	{
		const FVector Lantern(0.f, -40.f, 0.f);
		const float Radius = 270.f;
		const float Bottom = NaveHeight - 60.f;
		const float Top = 3900.f;
		Keep.AddCylinder(Stone, Lantern + FVector(0.f, 0.f, Bottom), Radius, Radius - 10.f, Top - Bottom, 8, false, false, 1.5f, 4);
		Keep.AddCylinder(Trim, Lantern + FVector(0.f, 0.f, NaveHeight + RoofRise + 60.f), Radius + 6.f, Radius + 6.f, 14.f, 8, false, true);
		Keep.AddCylinder(Trim, Lantern + FVector(0.f, 0.f, Top - 10.f), Radius + 20.f, Radius + 20.f, 24.f, 8, false, true);
		const float FaceRadius = (Radius - 6.f) * FMath::Cos(PI / 8.f);
		for (int32 Face = 0; Face < 8; ++Face)
		{
			const float Angle = PI / 8.f + 2.f * PI * Face / 8;
			const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			AddLancet(Keep, ColdGlow, Lantern + Out * FaceRadius + FVector(0.f, 0.f, 2900.f), FVector(-Out.Y, Out.X, 0.f), Out, 96.f, 760.f);
			const FVector Corner(FMath::Cos(Angle + PI / 8.f), FMath::Sin(Angle + PI / 8.f), 0.f);
			AddPinnacle(Keep, Lantern + Corner * (Radius + 6.f) + FVector(0.f, 0.f, Top + 14.f), 18.f, 460.f);
		}
		AddSpire(Keep, Lantern + FVector(0.f, 0.f, Top + 14.f), Radius - 14.f, 2500.f, 8);
	}

	// Gargoyles at the nave's corners, leaning out over the aisles.
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (float Y : { NaveFront + 30.f, NaveBack - 30.f })
		{
			const FVector Perch(SX * (NaveHalf + 30.f), Y, NaveHeight - 30.f);
			Keep.AddBlob(Stone, Perch, FVector(38.f, 16.f, 18.f), 1, 0.25f, 3.f);
			Keep.AddBlob(Stone, Perch + FVector(SX * 40.f, 0.f, 6.f), FVector(16.f, 13.f, 14.f), 1, 0.2f, 3.f);
			for (int32 Horn = -1; Horn <= 1; Horn += 2)
			{
				Keep.AddCone(Bone, Perch + FVector(SX * 40.f, Horn * 8.f, 16.f), Perch + FVector(SX * 30.f, Horn * 16.f, 42.f), 4.f, 5);
			}
		}
	}
	Spawn(Keep, TEXT("CastleKeep"), false, true, Lift);

	// A cold glow before the rose window, so the front reads at dusk.
	SpawnLight(Lift + FVector(0.f, FrontY - 260.f, 1500.f), FLinearColor(0.55f, 0.45f, 1.f), 900.f, 900.f, false);
}

void FShadowGodsSliceArt::BuildCrag()
{
	// The crag the citadel stands on: dark rock bulging at its foot, dressed masonry above it with
	// buttresses and a string course, a crenellated parapet round the paved terrace, and the grand
	// stair down to the square between balustrades, braziers on plinths at its foot.
	using namespace ShadowGodsCastleArt;
	FShadowGodsMeshBuilder Builder(6900);
	FRandomStream& Random = Builder.GetRandom();
	const float R = CastleRockHalfSize;
	const float H = CastleRockHeight;
	const float StairClear = StairHalfWidth + 90.f;

	// Each side in its own frame: +X out of the crag, +Y along it. The stair is on the west side.
	const float SideYaws[] = { -90.f, 0.f, 90.f, 180.f };
	for (float Yaw : SideYaws)
	{
		const bool bStairSide = Yaw == -90.f;
		Builder.SetTransform(FTransform(FRotator(0.f, Yaw, 0.f)));
		auto Clear = [bStairSide, StairClear](float Y, float Margin) { return !bStairSide || FMath::Abs(Y) > StairClear + Margin; };

		// Dressed masonry, a little battered, over the whole face.
		Builder.AddQuad(Stone, FVector(R + 8.f, -R, 0.f), FVector(R + 8.f, R, 0.f), FVector(R - 6.f, R, H), FVector(R - 6.f, -R, H), FVector(1.f, 0.f, 0.02f));
		Builder.AddRoughBox(Trim, FVector(R + 2.f, 0.f, H - 16.f), FVector(10.f, R + 10.f, 9.f), 1.f);
		for (float Y = -R + 260.f; Y < R - 200.f; Y += 520.f)
		{
			if (Clear(Y, 80.f))
			{
				Builder.AddRoughBox(Stone, FVector(R + 26.f, Y, H * 0.5f - 20.f), FVector(28.f, 44.f, H * 0.5f - 20.f), 2.f);
				Builder.AddBox(Trim, FVector(R + 28.f, Y, H - 40.f), FVector(32.f, 48.f, 8.f));
			}
		}
		// The rock it was cut from, bulging at the foot (barely past the blockout's face).
		for (float Y = -R + 120.f; Y < R; Y += Random.FRandRange(260.f, 380.f))
		{
			if (!Clear(Y, 140.f))
			{
				continue;
			}
			const FVector Size(Random.FRandRange(200.f, 300.f), Random.FRandRange(220.f, 340.f), Random.FRandRange(150.f, 260.f));
			Builder.AddBlob(TEXT("Stone_Rock:Dark"), FVector(R - Size.X * 1.05f, Y, Size.Z * 0.35f), Size, 2, 0.3f, 2.2f, -0.6f, true);
		}
		// The parapet: a coping with merlons, open at the head of the stair.
		for (float Y = -R + 60.f; Y < R - 30.f; Y += 120.f)
		{
			if (Clear(Y, 20.f))
			{
				Builder.AddRoughBox(Stone, FVector(R - 25.f, Y, H + 55.f), FVector(25.f, 61.f, 55.f), 1.f);
				if (FMath::RoundToInt((Y + R) / 120.f) % 2 == 0)
				{
					Builder.AddRoughBox(Stone, FVector(R - 25.f, Y, H + 140.f), FVector(23.f, 40.f, 30.f), 1.2f);
				}
			}
		}
		Builder.AddBox(Trim, FVector(R - 25.f, 0.f, H + 112.f), FVector(30.f, R, 4.f));
	}
	Builder.ResetTransform();

	// The terrace's paving.
	for (float X = -R + 75.f; X < R; X += 150.f)
	{
		for (float Y = -R + 75.f; Y < R; Y += 150.f)
		{
			if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) > CastleHalfSize + 20.f)
			{
				Builder.AddRoughBox(Trim, FVector(X, Y, H - 2.f), FVector(73.f, 73.f, 4.f), 0.8f);
			}
		}
	}

	// The grand stair: forty steps, a balustrade either side, newel posts top and bottom.
	const int32 Steps = 40;
	const float Tread = StairRun / Steps;
	const float Riser = H / Steps;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		const float Y0 = StairFootY + Step * Tread;
		const float Top = (Step + 1) * Riser;
		// Pale treads over dark risers, so the flight reads step by step even in flat light.
		Builder.AddBox(Trim, FVector(0.f, Y0 + Tread * 0.5f + 6.f, Top * 0.5f), FVector(StairHalfWidth, Tread * 0.5f + 6.f, Top * 0.5f));
		Builder.AddBox(Stone, FVector(0.f, Y0 - 0.5f, Top - Riser * 0.5f - 2.f), FVector(StairHalfWidth + 1.f, 1.5f, Riser * 0.5f - 1.f));
		Builder.AddBox(Trim, FVector(0.f, Y0 + 3.f, Top - 1.f), FVector(StairHalfWidth + 3.f, 5.f, 2.5f));
	}
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float X = Side * (StairHalfWidth + 30.f);
		// The balustrade: a sloping wall, its coping, and the newels.
		Builder.AddBeam(Stone, FVector(X, StairFootY, 50.f), FVector(X, -R, H + 50.f), 60.f, 110.f);
		Builder.AddBeam(Trim, FVector(X, StairFootY, 110.f), FVector(X, -R, H + 110.f), 72.f, 12.f);
		Builder.AddRoughBox(Stone, FVector(X, StairFootY + 40.f, 90.f), FVector(48.f, 48.f, 90.f), 1.5f);
		Builder.AddBox(Trim, FVector(X, StairFootY + 40.f, 186.f), FVector(54.f, 54.f, 8.f));
		AddPinnacle(Builder, FVector(X, StairFootY + 40.f, 194.f), 26.f, 170.f);
		// Braziers on tall plinths, either side of the stair's foot.
		const FVector Plinth(Side * 650.f, StairFootY + 120.f, 0.f);
		Builder.AddRoughBox(Stone, Plinth + FVector(0.f, 0.f, 55.f), FVector(75.f, 75.f, 55.f), 1.5f);
		Builder.AddBox(Trim, Plinth + FVector(0.f, 0.f, 116.f), FVector(82.f, 82.f, 6.f));
		AddBrazier(Builder, Plinth + FVector(0.f, 0.f, 120.f));
	}
	Spawn(Builder, TEXT("Crag"));
}

// --- the Sunken Field --------------------------------------------------------------------------

void FShadowGodsSliceArt::AddGrave(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& Grave, int32 Index)
{
	FRandomStream& Random = Builder.GetRandom();
	const FRotator Lean(Random.FRandRange(-9.f, 9.f), Grave.Rotation.Yaw, Random.FRandRange(-6.f, 6.f));
	Builder.SetTransform(FTransform(Lean, Grave.Location));
	switch (Index % 4)
	{
	case 0:
	case 3:
		// A weathered headstone with a rounded top.
		Builder.AddRoughBox(Rock, FVector(0.f, 0.f, 36.f), FVector(15.f, 48.f, 36.f), 2.5f);
		Builder.AddBlob(Rock, FVector(0.f, 0.f, 72.f), FVector(15.f, 47.f, 22.f), 1, 0.08f, 2.f, 0.f);
		break;
	case 1:
	{
		// A ringed stone cross.
		Builder.AddRoughBox(Rock, FVector(0.f, 0.f, 8.f), FVector(22.f, 32.f, 8.f), 2.f);
		Builder.AddBeam(Rock, FVector(0.f, 0.f, 10.f), FVector(0.f, 0.f, 108.f), 16.f);
		Builder.AddBeam(Rock, FVector(0.f, -36.f, 78.f), FVector(0.f, 36.f, 78.f), 15.f);
		TArray<FVector> Ring;
		TArray<float> Radii;
		for (int32 Step = 0; Step <= 16; ++Step)
		{
			const float Angle = 2.f * PI * Step / 16;
			Ring.Add(FVector(0.f, FMath::Cos(Angle) * 23.f, 78.f + FMath::Sin(Angle) * 23.f));
			Radii.Add(3.5f);
		}
		Builder.AddTube(Rock, Ring, Radii, 6, false);
		break;
	}
	default:
		// A soldier's grave: a rusted sword driven in, a dented helm on its pommel.
		Builder.AddBlade(Rust, DarkPlanks, 120.f, 8.f, 40.f);
		Builder.AddBlob(Steel, FVector(0.f, 0.f, 112.f), FVector(13.f, 12.f, 14.f), 1, 0.1f, 2.f, -0.2f);
		break;
	}
	// The earth over the grave.
	Builder.ResetTransform();
	const FVector Forward = Grave.Rotation.RotateVector(FVector(1.f, 0.f, 0.f));
	Builder.AddBlob(Mud, Grave.Location + Forward * 70.f - FVector(0.f, 0.f, 8.f), FVector(70.f, 42.f, 16.f), 1, 0.18f, 2.f, 0.f);
}

void FShadowGodsSliceArt::AddBrokenColumn(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& Pillar)
{
	FRandomStream& Random = Builder.GetRandom();
	Builder.SetTransform(FTransform(Pillar.Rotation, Pillar.Location));
	Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, 12.f), FVector(58.f, 58.f, 12.f), 3.f);
	float Z = 24.f;
	while (Z < Pillar.Height - 40.f)
	{
		const float Drum = FMath::Min(Random.FRandRange(55.f, 75.f), Pillar.Height - Z);
		Builder.AddCylinder(Masonry, FVector(Random.FRandRange(-2.f, 2.f), Random.FRandRange(-2.f, 2.f), Z), 44.f, 43.f, Drum - 2.f, 16, false, true, 1.2f);
		Z += Drum;
	}
	// The broken top: a jagged crown of chunks.
	for (int32 Chunk = 0; Chunk < 4; ++Chunk)
	{
		const float Angle = 2.f * PI * Chunk / 4 + Random.FRandRange(0.f, 0.8f);
		const FVector Spot(FMath::Cos(Angle) * 22.f, FMath::Sin(Angle) * 22.f, Z + Random.FRandRange(4.f, 26.f));
		Builder.AddOrientedBox(Masonry, Spot, FRotator(Random.FRandRange(-20.f, 20.f), FMath::RadiansToDegrees(Angle), Random.FRandRange(-20.f, 20.f)), FVector(18.f, 14.f, Random.FRandRange(8.f, 24.f)), 3.f);
	}
	Builder.ResetTransform();
	// Fallen drums and rubble around the base.
	for (int32 Piece = 0; Piece < 5; ++Piece)
	{
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		const FVector Spot = Pillar.Location + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Random.FRandRange(90.f, 190.f);
		if (Piece == 0)
		{
			Builder.SetTransform(FTransform(FRotator(90.f, FMath::RadiansToDegrees(Angle) + 90.f, 0.f), Spot + FVector(0.f, 0.f, 42.f)));
			Builder.AddCylinder(Masonry, FVector(0.f, 0.f, -32.f), 42.f, 42.f, 64.f, 16, true, true, 1.5f);
			Builder.ResetTransform();
		}
		else
		{
			Builder.AddOrientedBox(Masonry, Spot + FVector(0.f, 0.f, 8.f), FRotator(Random.FRandRange(-25.f, 25.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-25.f, 25.f)), FVector(Random.FRandRange(8.f, 18.f), Random.FRandRange(8.f, 16.f), Random.FRandRange(6.f, 12.f)), 2.f);
		}
	}
}

void FShadowGodsSliceArt::AddBanner(FShadowGodsMeshBuilder& Builder, const FVector& Top, float Yaw, float Height, FName Cloth, bool bSigil)
{
	const FTransform Parent = Builder.GetTransform();
	Builder.SetTransform(FTransform(FRotator(0.f, Yaw, 0.f), Top) * Parent);
	Builder.AddBeam(DarkPlanks, FVector(0.f, -55.f, 0.f), FVector(0.f, 55.f, 0.f), 7.f);
	// Cloth hangs from the crossbar, its lower edge cut into tatters.
	Builder.AddBox(Cloth, FVector(0.f, 0.f, -Height * 0.5f), FVector(1.5f, 48.f, Height * 0.5f));
	for (int32 Tatter = 0; Tatter < 4; ++Tatter)
	{
		Builder.AddCone(Cloth, FVector(0.f, -36.f + Tatter * 24.f, -Height), FVector(0.f, -36.f + Tatter * 24.f, -Height - 28.f), 12.f, 4);
	}
	if (bSigil)
	{
		// Antiga Alexandria's sigil: a crescent cradling a star.
		Builder.SetTransform(FTransform(FRotator(90.f, 0.f, 0.f), FVector(3.f, 0.f, -Height * 0.42f)) * FTransform(FRotator(0.f, Yaw, 0.f), Top) * Parent);
		TArray<FVector2D> Crescent;
		for (int32 Step = 0; Step <= 10; ++Step)
		{
			const float Angle = PI * (0.15f + 0.7f * Step / 10.f);
			Crescent.Add(FVector2D(FMath::Cos(Angle) * 30.f, -FMath::Sin(Angle) * 30.f));
		}
		Builder.AddExtrudedPolygon(Gilt, Crescent, 1.5f);
		TArray<FVector2D> Star;
		for (int32 Point = 0; Point < 8; ++Point)
		{
			const float Angle = PI * Point / 4.f;
			const float Radius = (Point % 2 == 0) ? 13.f : 5.f;
			Star.Add(FVector2D(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius - 2.f));
		}
		Builder.AddExtrudedPolygon(Gilt, Star, 1.5f);
	}
	Builder.SetTransform(Parent);
}

void FShadowGodsSliceArt::BuildSunkenField()
{
	FShadowGodsMeshBuilder Builder(2000);
	int32 Index = 0;
	for (const FShadowGodsSliceArtLayout::FPlacement& Grave : Layout.Graves)
	{
		AddGrave(Builder, Grave, Index++);
	}
	for (const FShadowGodsSliceArtLayout::FPlacement& Pillar : Layout.Pillars)
	{
		AddBrokenColumn(Builder, Pillar);
	}

	// What the Last War left: rusted blades, broken spears, tattered standards, bones.
	FRandomStream Random(2024);
	auto FieldSpot = [&Random]()
	{
		for (int32 Attempt = 0; Attempt < 20; ++Attempt)
		{
			const FVector2D Unit(Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f));
			const FVector Spot(SunkenFieldCenter + Unit * SunkenFieldRadii * 0.95f, 0.f);
			if (FMath::Abs(Spot.Y) > 380.f && Unit.SizeSquared() < 1.f)
			{
				return Spot;
			}
		}
		return FVector(SunkenFieldCenter.X, 900.f, 0.f);
	};
	for (int32 Blade = 0; Blade < 36; ++Blade)
	{
		const FVector Spot = FieldSpot();
		Builder.SetTransform(FTransform(FRotator(Random.FRandRange(-25.f, 25.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-20.f, 20.f)), Spot));
		Builder.AddBlade(Rust, DarkPlanks, 100.f, 7.f, 30.f);
		Builder.ResetTransform();
	}
	for (int32 Standard = 0; Standard < 12; ++Standard)
	{
		const FVector Spot = FieldSpot();
		const float Lean = Random.FRandRange(-14.f, 14.f);
		Builder.SetTransform(FTransform(FRotator(Lean, Random.FRandRange(0.f, 360.f), 0.f), Spot));
		Builder.AddBeam(DarkPlanks, FVector(0.f, 0.f, -20.f), FVector(0.f, 0.f, 330.f), 7.f);
		Builder.AddCone(Rust, FVector(0.f, 0.f, 330.f), FVector(0.f, 0.f, 365.f), 5.f, 4);
		AddBanner(Builder, FVector(0.f, 0.f, 310.f), 0.f, 150.f, TEXT("Cloth_Rough:Crimson"), Standard % 2 == 0);
		Builder.ResetTransform();
	}
	for (int32 Pile = 0; Pile < 30; ++Pile)
	{
		const FVector Spot = FieldSpot();
		for (int32 BoneIndex = 0; BoneIndex < 5; ++BoneIndex)
		{
			const FVector Offset(Random.FRandRange(-30.f, 30.f), Random.FRandRange(-30.f, 30.f), 3.f);
			const FVector Direction = FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f).Vector();
			Builder.AddTube(Bone, { Spot + Offset, Spot + Offset + Direction * Random.FRandRange(25.f, 40.f) }, { 2.4f, 2.f }, 6, true);
		}
		Builder.AddBlob(Bone, Spot + FVector(0.f, 0.f, 9.f), FVector(10.f, 8.f, 9.f), 1, 0.1f, 3.f, -0.4f);
	}
	Spawn(Builder, TEXT("SunkenField"), false, true, FVector::ZeroVector, 26000.f);

	// Dead trees round the field's rim and along the barrow's mounds (away from the fighting).
	FShadowGodsMeshBuilder Trees(2100);
	for (int32 Tree = 0; Tree < 16; ++Tree)
	{
		const float Angle = 2.f * PI * Tree / 16 + Random.FRandRange(-0.12f, 0.12f);
		const FVector2D Spot = SunkenFieldCenter + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * SunkenFieldRadii * Random.FRandRange(1.25f, 1.6f);
		if (FMath::Abs(Spot.Y) < 900.f)
		{
			continue; // the road
		}
		AddTree(Trees, FVector(Spot, GetGroundHeight(Spot) - 10.f), Random.FRandRange(420.f, 640.f), 0.f, 2100 + Tree, true);
	}
	Spawn(Trees, TEXT("DeadTrees"));
}

// --- Thornhollow Wood --------------------------------------------------------------------------

void FShadowGodsSliceArt::AddTree(FShadowGodsMeshBuilder& Builder, const FVector& Base, float TrunkHeight, float CanopyRadius, int32 Seed, bool bDead, bool bSimple)
{
	FRandomStream Random(Seed);
	if (!bDead && Seed % 3 == 0)
	{
		// A black pine: straight trunk, stacked needle tiers.
		Builder.AddTube(Bark, { Base - FVector(0.f, 0.f, 10.f), Base + FVector(0.f, 0.f, TrunkHeight * 0.5f), Base + FVector(0.f, 0.f, TrunkHeight + CanopyRadius * 2.2f) },
			{ TreeTrunkRadius + 4.f, TreeTrunkRadius - 6.f, 4.f }, 9, true);
		const int32 Tiers = 5;
		for (int32 Tier = 0; Tier < Tiers; ++Tier)
		{
			const float Alpha = static_cast<float>(Tier) / Tiers;
			const float Radius = CanopyRadius * FMath::Lerp(1.05f, 0.35f, Alpha) * Random.FRandRange(0.9f, 1.1f);
			const float Bottom = TrunkHeight * 0.55f + Alpha * (TrunkHeight * 0.45f + CanopyRadius * 1.6f);
			const FVector TierBase = Base + FVector(Random.FRandRange(-8.f, 8.f), Random.FRandRange(-8.f, 8.f), Bottom);
			Builder.AddCone(Needles, TierBase, TierBase + FVector(0.f, 0.f, Radius * 1.25f), Radius, 11);
			Builder.AddBlob(Needles, TierBase + FVector(0.f, 0.f, Radius * 0.12f), FVector(Radius * 0.95f, Radius * 0.95f, Radius * 0.22f), 1, 0.35f, 3.f);
		}
		return;
	}
	const FVector Lean(Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f), 0.f);
	TArray<FVector> Trunk;
	TArray<float> Radii;
	const int32 Steps = 7;
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const float Alpha = static_cast<float>(Step) / Steps;
		const FVector Wobble(FMath::PerlinNoise1D(Alpha * 3.f + Seed * 0.37f), FMath::PerlinNoise1D(Alpha * 3.f + Seed * 0.71f + 9.f), 0.f);
		Trunk.Add(Base + FVector(0.f, 0.f, -10.f + (TrunkHeight + 10.f) * Alpha) + (Lean * 30.f * Alpha * Alpha) + Wobble * 14.f * Alpha);
		Radii.Add(FMath::Lerp(TreeTrunkRadius + 6.f, 12.f, FMath::Pow(Alpha, 0.8f)) * (1.f + 0.12f * FMath::PerlinNoise1D(Alpha * 7.f + Seed)));
	}
	Builder.AddTube(Bark, Trunk, Radii, 10, true);

	// Root flares.
	for (int32 Root = 0; Root < 4; ++Root)
	{
		const float Angle = 2.f * PI * Root / 4 + Random.FRandRange(-0.4f, 0.4f);
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		Builder.AddTube(Bark, { Base + FVector(0.f, 0.f, 45.f), Base + Out * 40.f + FVector(0.f, 0.f, 12.f), Base + Out * Random.FRandRange(80.f, 120.f) - FVector(0.f, 0.f, 8.f) },
			{ 17.f, 11.f, 3.f }, 6, true);
	}

	// Branches from the upper trunk, with the canopy clumped at their ends.
	const FName Foliage = (Seed % 5 == 1) ? Needles : Leaves;
	const int32 BranchCount = bDead ? Random.RandRange(4, 6) : Random.RandRange(3, 5);
	for (int32 Branch = 0; Branch < BranchCount; ++Branch)
	{
		const float Alpha = Random.FRandRange(0.55f, 0.92f);
		const int32 Joint = FMath::Clamp(FMath::RoundToInt(Alpha * Steps), 1, Steps);
		const FVector Start = Trunk[Joint];
		const float Angle = 2.f * PI * Branch / BranchCount + Random.FRandRange(-0.5f, 0.5f);
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		const float Reach = bDead ? Random.FRandRange(120.f, 220.f) : FMath::Max(80.f, CanopyRadius * Random.FRandRange(0.6f, 0.9f));
		const FVector Mid = Start + Out * Reach * 0.55f + FVector(0.f, 0.f, Random.FRandRange(30.f, 70.f));
		const FVector End = Start + Out * Reach + FVector(0.f, 0.f, Random.FRandRange(bDead ? -10.f : 40.f, bDead ? 90.f : 120.f));
		Builder.AddTube(Bark, { Start, Mid, End }, { 10.f, 6.f, 2.f }, 6, true);
		if (bDead && Random.FRand() < 0.6f)
		{
			const FVector Twig = End + FVector(Random.FRandRange(-40.f, 40.f), Random.FRandRange(-40.f, 40.f), Random.FRandRange(20.f, 60.f));
			Builder.AddTube(Bark, { Mid, (Mid + Twig) * 0.5f + FVector(0.f, 0.f, 10.f), Twig }, { 4.f, 2.5f, 1.f }, 5, true);
		}
		if (!bDead)
		{
			const float Clump = CanopyRadius * Random.FRandRange(0.45f, 0.65f);
			Builder.AddBlob(Foliage, End + FVector(0.f, 0.f, Clump * 0.3f), FVector(Clump, Clump, Clump * 0.8f), bSimple ? 1 : 2, 0.38f, 2.6f);
		}
	}
	if (!bDead)
	{
		// A cloud of clumps rather than one dome: denser at the core, ragged at the edge.
		const FVector Crown = Base + FVector(0.f, 0.f, TrunkHeight + CanopyRadius * 0.5f) + Lean * 30.f;
		Builder.AddBlob(Foliage, Crown, FVector(CanopyRadius * 0.62f, CanopyRadius * 0.62f, CanopyRadius * 0.55f), bSimple ? 1 : 2, 0.35f, 2.4f, -1.f, true);
		const int32 Clumps = bSimple ? Random.RandRange(4, 5) : Random.RandRange(7, 10);
		for (int32 Clump = 0; Clump < Clumps; ++Clump)
		{
			const float Yaw = 2.f * PI * Clump / Clumps + Random.FRandRange(-0.35f, 0.35f);
			const float Pitch = Random.FRandRange(-0.35f, 0.9f);
			const FVector Direction(FMath::Cos(Yaw) * FMath::Cos(Pitch), FMath::Sin(Yaw) * FMath::Cos(Pitch), FMath::Sin(Pitch));
			const float Size = CanopyRadius * Random.FRandRange(0.36f, 0.52f);
			Builder.AddBlob(Foliage, Crown + Direction * CanopyRadius * Random.FRandRange(0.5f, 0.75f), FVector(Size, Size, Size * 0.8f), bSimple ? 1 : 2, 0.4f, 3.2f, -1.f, true);
		}
	}
}

void FShadowGodsSliceArt::BuildThornhollow()
{
	// Trees in batches by area so each actor culls on its own. Those by the roads and the
	// clearing, which players pass close by, get the full crown; the rest are lighter.
	const FVector2D Lair(RoadEastEnd);
	TMap<FIntPoint, TArray<int32>> Cells;
	for (int32 Index = 0; Index < Layout.Trees.Num(); ++Index)
	{
		const FVector& Location = Layout.Trees[Index].Location;
		Cells.FindOrAdd(FIntPoint(FMath::FloorToInt(Location.X / 3000.f), FMath::FloorToInt(Location.Y / 3000.f))).Add(Index);
	}
	for (const TPair<FIntPoint, TArray<int32>>& Cell : Cells)
	{
		FShadowGodsMeshBuilder Batch(3000 + Cell.Value[0]);
		for (int32 Index : Cell.Value)
		{
			const FShadowGodsSliceArtLayout::FPlacement& Tree = Layout.Trees[Index];
			const FVector2D Spot(Tree.Location);
			const bool bNearWay = FMath::Abs(Spot.X) < 2600.f || FMath::Abs(Spot.Y) < 2600.f || FVector2D::Distance(Spot, Lair) < 2600.f;
			AddTree(Batch, Tree.Location, Tree.Height, Tree.Size, 3000 + Index, false, !bNearWay);
		}
		Spawn(Batch, TEXT("Trees"));
	}

	// Undergrowth: ferns and brambles, mossy rocks; the Alpha's clearing is littered with bones.
	FShadowGodsMeshBuilder Ground(3500);
	FRandomStream Random(3501);
	const FVector Clearing = PointsOfInterest.FindRef(UShadowGodsSliceWorldSubsystem::POI_ThornhollowClearing);
	for (int32 Bush = 0; Bush < 700; ++Bush)
	{
		const FVector2D Flat(Random.FRandRange(-ForestHalfWidth, ForestHalfWidth), Random.FRandRange(ForestStartY - 400.f, GroundHalfExtent - 300.f));
		if (FMath::Abs(Flat.X) < 380.f || FVector2D::Distance(Flat, FVector2D(Clearing)) < 850.f)
		{
			continue;
		}
		const FVector Spot(Flat, GetGroundHeight(Flat));
		if (Bush % 4 == 0)
		{
			const float Size = Random.FRandRange(30.f, 70.f);
			Ground.AddBlob(TEXT("Stone_Rock:Moss"), Spot + FVector(0.f, 0.f, Size * 0.2f), FVector(Size * 1.3f, Size, Size * 0.7f), 1, 0.3f, 2.f, -0.5f);
		}
		else
		{
			const float Size = Random.FRandRange(45.f, 90.f);
			Ground.AddBlob(Bush % 3 == 0 ? Leaves : Needles, Spot + FVector(0.f, 0.f, Size * 0.3f), FVector(Size * 1.2f, Size * 1.2f, Size * 0.6f), 1, 0.45f, 3.f, -0.4f);
		}
	}
	for (int32 Pile = 0; Pile < 10; ++Pile)
	{
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		const FVector Spot = Clearing + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Random.FRandRange(200.f, 750.f);
		for (int32 BoneIndex = 0; BoneIndex < 6; ++BoneIndex)
		{
			const FVector Start = Spot + FVector(Random.FRandRange(-35.f, 35.f), Random.FRandRange(-35.f, 35.f), 4.f);
			Ground.AddTube(Bone, { Start, Start + FRotator(Random.FRandRange(-10.f, 10.f), Random.FRandRange(0.f, 360.f), 0.f).Vector() * Random.FRandRange(30.f, 55.f) }, { 3.f, 2.4f }, 6, true);
		}
		// An antlered skull.
		const FVector Skull = Spot + FVector(0.f, 0.f, 12.f);
		Ground.AddBlob(Bone, Skull, FVector(18.f, 12.f, 11.f), 1, 0.12f, 3.f, -0.3f);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Ground.AddTube(Bone, { Skull + FVector(4.f, Side * 8.f, 8.f), Skull + FVector(-6.f, Side * 30.f, 38.f), Skull + FVector(-20.f, Side * 42.f, 70.f) }, { 3.f, 2.2f, 0.8f }, 5, true);
		}
	}
	Spawn(Ground, TEXT("Undergrowth"), false, true, FVector::ZeroVector, 14000.f);
}

// --- Duskwatch ---------------------------------------------------------------------------------

void FShadowGodsSliceArt::AddMasonryWall(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FWall& Wall, bool bCrenellated, bool bRuined)
{
	FRandomStream& Random = Builder.GetRandom();
	const FVector Delta = Wall.To - Wall.From;
	const float Length = Delta.Size2D();
	const FTransform Frame(FRotator(0.f, Delta.Rotation().Yaw, 0.f), Wall.From);
	Builder.SetTransform(Frame);
	const float T = Wall.Thickness * 0.5f + 2.f;

	Builder.AddBox(Masonry, FVector(Length * 0.5f, 0.f, Wall.Height * 0.5f), FVector(Length * 0.5f + 2.f, T, Wall.Height * 0.5f), 0);

	// Pilasters and a plinth course.
	Builder.AddRoughBox(Masonry, FVector(Length * 0.5f, 0.f, 18.f), FVector(Length * 0.5f + 4.f, T + 7.f, 18.f), 2.f);
	if (bRuined)
	{
		for (float X = 0.f; X <= Length; X += 330.f)
		{
			Builder.AddRoughBox(Masonry, FVector(X, 0.f, Wall.Height * 0.5f), FVector(26.f, T + 12.f, Wall.Height * 0.5f + Random.FRandRange(0.f, 30.f)), 3.f);
		}
		// A ragged top: blocks of uneven height, some fallen at the foot.
		for (float X = 30.f; X < Length - 30.f; X += Random.FRandRange(60.f, 110.f))
		{
			const float Height = Random.FRandRange(-10.f, 45.f);
			if (Height > 5.f)
			{
				Builder.AddRoughBox(Masonry, FVector(X, Random.FRandRange(-6.f, 6.f), Wall.Height + Height * 0.5f), FVector(Random.FRandRange(25.f, 40.f), T * 0.85f, Height * 0.5f), 4.f);
			}
			if (Random.FRand() < 0.2f)
			{
				const float Side = Random.FRand() < 0.5f ? -1.f : 1.f;
				Builder.AddOrientedBox(Masonry, FVector(X, Side * (T + Random.FRandRange(30.f, 90.f)), 12.f), FRotator(Random.FRandRange(-20.f, 20.f), Random.FRandRange(0.f, 90.f), Random.FRandRange(-20.f, 20.f)), FVector(20.f, 16.f, 12.f), 3.f);
			}
		}
	}
	if (bCrenellated)
	{
		Builder.AddRoughBox(Masonry, FVector(Length * 0.5f, 0.f, Wall.Height + 5.f), FVector(Length * 0.5f + 6.f, T + 5.f, 6.f), 1.f);
		for (float X = 35.f; X < Length - 20.f; X += 115.f)
		{
			Builder.AddRoughBox(Masonry, FVector(X, 0.f, Wall.Height + 40.f), FVector(28.f, T, 30.f), 2.f);
		}
	}
	Builder.ResetTransform();
}

void FShadowGodsSliceArt::AddBrazier(FShadowGodsMeshBuilder& Builder, const FVector& Base)
{
	for (int32 Leg = 0; Leg < 3; ++Leg)
	{
		const float Angle = 2.f * PI * Leg / 3;
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		Builder.AddBeam(Rust, Base + Out * 34.f, Base + Out * 16.f + FVector(0.f, 0.f, 86.f), 5.f);
	}
	Builder.AddCylinder(Rust, Base + FVector(0.f, 0.f, 80.f), 20.f, 40.f, 26.f, 12, true, false);
	Builder.AddBlob(TEXT("Glow_Ember"), Base + FVector(0.f, 0.f, 104.f), FVector(32.f, 32.f, 12.f), 1, 0.4f, 3.f);
	SpawnLight(Base + FVector(0.f, 0.f, 150.f), FLinearColor(1.f, 0.45f, 0.15f), 2600.f, 900.f, true, 1.f);
}

void FShadowGodsSliceArt::BuildDuskwatch()
{
	FShadowGodsMeshBuilder Builder(4000);
	FRandomStream& Random = Builder.GetRandom();
	const FVector C = TowerPlatformCenter;
	const float S = TowerPlatformHalfSize;
	const float H = TowerPlatformHeight;

	// The platform: masonry sides with buttresses, flagstones on top.
	Builder.AddBox(Masonry, C + FVector(0.f, 0.f, H * 0.5f), FVector(S + 2.f, S + 2.f, H * 0.5f), 16);
	for (float Offset = -S + 150.f; Offset <= S - 150.f; Offset += 300.f)
	{
		Builder.AddRoughBox(Masonry, C + FVector(S + 22.f, Offset, H * 0.5f - 20.f), FVector(28.f, 32.f, H * 0.5f - 20.f), 3.f);
		Builder.AddRoughBox(Masonry, C + FVector(Offset, S + 22.f, H * 0.5f - 20.f), FVector(32.f, 28.f, H * 0.5f - 20.f), 3.f);
		Builder.AddRoughBox(Masonry, C + FVector(Offset, -S - 22.f, H * 0.5f - 20.f), FVector(32.f, 28.f, H * 0.5f - 20.f), 3.f);
	}
	for (float X = -S + 60.f; X < S; X += 120.f)
	{
		for (float Y = -S + 60.f; Y < S; Y += 120.f)
		{
			Builder.AddRoughBox(Masonry, C + FVector(X, Y, H - 3.f), FVector(57.f, 57.f, 5.f), 1.2f);
		}
	}

	// The ramp: a sloped stone causeway with kerbs.
	{
		const float EndX = C.X - S;
		const FVector A(RampStartX, -RampHalfWidth, 0.f), B(RampStartX, RampHalfWidth, 0.f);
		const FVector D(EndX, -RampHalfWidth, H), E(EndX, RampHalfWidth, H);
		Builder.AddQuad(Masonry, A, B, E, D, FVector(-0.5f, 0.f, 1.f));
		Builder.AddQuad(Masonry, A, D, FVector(EndX, -RampHalfWidth, 0.f), FVector(EndX, -RampHalfWidth, 0.f), FVector(0.f, -1.f, 0.f));
		Builder.AddQuad(Masonry, B, FVector(EndX, RampHalfWidth, 0.f), E, E, FVector(0.f, 1.f, 0.f));
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Builder.AddBeam(Rock, FVector(RampStartX, Side * (RampHalfWidth + 8.f), 10.f), FVector(EndX, Side * (RampHalfWidth + 8.f), H + 12.f), 20.f, 30.f);
		}
	}

	// Parapets with merlons.
	for (const FShadowGodsSliceArtLayout::FWall& Wall : Layout.Walls)
	{
		if (Wall.Kind == FShadowGodsSliceArtLayout::EWallKind::Parapet)
		{
			AddMasonryWall(Builder, Wall, true, false);
		}
	}

	// The broken tower: a stone shaft, arrow slits, a ruined crown.
	const FVector TowerBase = C + TowerOffset + FVector(0.f, 0.f, H);
	Builder.AddCylinder(Masonry, TowerBase, TowerRadius + 14.f, TowerRadius + 2.f, 940.f, 26, false, false, 5.f, 8);
	for (int32 Slit = 0; Slit < 9; ++Slit)
	{
		const float Angle = 2.f * PI * (Slit % 3) / 3 + Slit * 0.9f;
		const float Z = 200.f + (Slit / 3) * 260.f;
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		Builder.AddOrientedBox(TEXT("Stone_Rock:Void"), TowerBase + Out * (TowerRadius + 8.f - Z * 0.0128f) + FVector(0.f, 0.f, Z), FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FVector(4.f, 9.f, 38.f));
	}
	for (int32 Block = 0; Block < 26; ++Block)
	{
		const float Angle = 2.f * PI * Block / 26;
		const float Height = (Block % 7 < 3) ? Random.FRandRange(0.f, 30.f) : Random.FRandRange(60.f, 320.f);
		if (Height < 8.f)
		{
			continue;
		}
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		Builder.AddOrientedBox(Masonry, TowerBase + Out * (TowerRadius - 12.f) + FVector(0.f, 0.f, 940.f + Height * 0.5f), FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FVector(16.f, 26.f, Height * 0.5f), 3.f);
	}

	// The cult's ritual circle, braziers and violet standards.
	const FVector Ritual = C + FVector(-120.f, -150.f, H + 3.f);
	for (float Radius : { 330.f, 260.f })
	{
		TArray<FVector> Ring;
		TArray<float> Radii;
		for (int32 Step = 0; Step <= 48; ++Step)
		{
			const float Angle = 2.f * PI * Step / 48;
			Ring.Add(Ritual + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f));
			Radii.Add(3.5f);
		}
		Builder.AddTube(TEXT("Glow_Rune"), Ring, Radii, 5, false);
	}
	for (int32 Rune = 0; Rune < 7; ++Rune)
	{
		const float Angle = 2.f * PI * Rune / 7;
		const FVector Spot = Ritual + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * 295.f;
		Builder.AddOrientedBox(TEXT("Glow_Rune"), Spot + FVector(0.f, 0.f, 1.f), FRotator(0.f, FMath::RadiansToDegrees(Angle) + 45.f, 0.f), FVector(16.f, 4.f, 1.5f));
		Builder.AddOrientedBox(Rock, Spot * 1.f + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * 70.f + FVector(0.f, 0.f, 40.f), FRotator(0.f, FMath::RadiansToDegrees(Angle), Random.FRandRange(-6.f, 6.f)), FVector(12.f, 22.f, 40.f), 3.f);
	}
	Builder.AddBlob(TEXT("Glow_CultFire"), Ritual + FVector(0.f, 0.f, 16.f), FVector(26.f, 26.f, 14.f), 1, 0.4f, 3.f);
	AddBrazier(Builder, C + FVector(-S + 120.f, S - 120.f, H));
	AddBrazier(Builder, C + FVector(-S + 120.f, -S + 120.f, H));
	AddBrazier(Builder, C + FVector(S - 160.f, -S + 140.f, H));
	for (int32 Corner = 0; Corner < 3; ++Corner)
	{
		const FVector Spot = C + FVector(Corner == 0 ? S - 20.f : -S + 20.f, Corner == 2 ? S - 20.f : -S + 20.f, H);
		if (Corner == 1)
		{
			continue; // the ramp side stays open
		}
		Builder.AddBeam(DarkPlanks, Spot, Spot + FVector(0.f, 0.f, 380.f), 9.f);
		AddBanner(Builder, Spot + FVector(0.f, 0.f, 360.f), Corner * 90.f + 45.f, 220.f, TEXT("Cloth_Rough:Violet"), false);
	}
	SpawnLight(Ritual + FVector(0.f, 0.f, 80.f), FLinearColor(0.45f, 1.f, 0.35f), 1800.f, 700.f, true, 0.9f);
	Spawn(Builder, TEXT("Duskwatch"));
}

// --- Ashgrave Barrow ---------------------------------------------------------------------------

void FShadowGodsSliceArt::BuildBarrow()
{
	FShadowGodsMeshBuilder Builder(5000);
	FRandomStream& Random = Builder.GetRandom();
	for (const FShadowGodsSliceArtLayout::FWall& Wall : Layout.Walls)
	{
		if (Wall.Kind == FShadowGodsSliceArtLayout::EWallKind::Barrow)
		{
			AddMasonryWall(Builder, Wall, false, true);
		}
	}

	// Lintels and jambs over the three doorways.
	auto Doorway = [&](const FVector& Center, float Yaw, float HalfWidth, float Thickness)
	{
		Builder.SetTransform(FTransform(FRotator(0.f, Yaw, 0.f), Center));
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Builder.AddRoughBox(Masonry, FVector(0.f, Side * (HalfWidth + 20.f), 200.f), FVector(Thickness * 0.5f + 14.f, 26.f, 200.f), 2.f);
		}
		Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, 415.f), FVector(Thickness * 0.5f + 12.f, HalfWidth + 60.f, 34.f), 2.f);
		Builder.AddBlob(Bone, FVector(Thickness * 0.5f + 14.f, 0.f, 412.f), FVector(10.f, 13.f, 14.f), 1, 0.08f, 3.f);
		Builder.ResetTransform();
	};
	Doorway(FVector(BarrowNorthX, 0.f, 0.f), 0.f, DoorHalfWidth, 80.f);
	Doorway(FVector(BarrowInnerX, 0.f, 0.f), 0.f, DoorHalfWidth, 80.f);
	Doorway(FVector((BarrowSideChamberX.X + BarrowSideChamberX.Y) * 0.5f, BarrowSideWallY, 0.f), 90.f, 225.f, 60.f);

	// Flagstones across the barrow floor, on a bed of silt that shows in the joints.
	Builder.AddBox(Mud, FVector((BarrowNorthX + BarrowSouthX) * 0.5f, 0.f, -1.5f), FVector((BarrowNorthX - BarrowSouthX) * 0.5f, BarrowHalfWidth, 1.f), 32);
	for (float X = BarrowSouthX + 70.f; X < BarrowNorthX; X += 140.f)
	{
		for (float Y = -BarrowHalfWidth + 70.f; Y < BarrowHalfWidth; Y += 140.f)
		{
			Builder.AddRoughBox(TEXT("Stone_Masonry:Dark"), FVector(X + Random.FRandRange(-2.f, 2.f), Y + Random.FRandRange(-2.f, 2.f), -2.f), FVector(Random.FRandRange(64.f, 68.f), Random.FRandRange(64.f, 68.f), 4.f), 1.2f);
			if (Random.FRand() < 0.12f)
			{
				// Silt and debris washed between the flags.
				Builder.AddBlob(Mud, FVector(X + Random.FRandRange(-40.f, 40.f), Y + Random.FRandRange(-40.f, 40.f), 0.f), FVector(Random.FRandRange(40.f, 80.f), Random.FRandRange(30.f, 60.f), 5.f), 1, 0.3f, 2.f, 0.f);
			}
		}
	}

	// The sarcophagus and its knightly effigy.
	{
		const FVector P = SarcophagusCenter;
		Builder.AddRoughBox(Masonry, P + FVector(0.f, 0.f, 42.f), FVector(SarcophagusSize.X * 0.5f - 4.f, SarcophagusSize.Y * 0.5f - 4.f, 42.f), 1.5f);
		Builder.AddRoughBox(Rock, P + FVector(0.f, 0.f, 90.f), FVector(SarcophagusSize.X * 0.5f + 6.f, SarcophagusSize.Y * 0.5f + 6.f, 8.f), 1.f);
		Builder.AddBlob(Rock, P + FVector(-8.f, 0.f, 106.f), FVector(62.f, 24.f, 12.f), 2, 0.08f, 2.f, -0.5f);
		Builder.AddBlob(Rock, P + FVector(70.f, 0.f, 112.f), FVector(15.f, 13.f, 13.f), 1, 0.05f, 2.f);
		Builder.SetTransform(FTransform(FRotator(0.f, 0.f, 90.f), P + FVector(0.f, 0.f, 120.f)));
		Builder.AddExtrudedPolygon(Rust, { FVector2D(-80.f, -3.f), FVector2D(40.f, -4.f), FVector2D(52.f, 0.f), FVector2D(40.f, 4.f), FVector2D(-80.f, 3.f) }, 2.f, 0.8f);
		Builder.ResetTransform();
		Builder.AddBeam(Rust, P + FVector(40.f, -16.f, 120.f), P + FVector(40.f, 16.f, 120.f), 4.f);
		for (int32 Candle = 0; Candle < 12; ++Candle)
		{
			const float Angle = 2.f * PI * Candle / 12;
			const FVector Spot = P + FVector(FMath::Cos(Angle) * 175.f, FMath::Sin(Angle) * 110.f, 0.f);
			const float Height = 12.f + (Candle % 4) * 7.f;
			Builder.AddCylinder(Bone, Spot, 4.f, 3.5f, Height, 8, false, true);
			Builder.AddBlob(TEXT("Glow_Candle"), Spot + FVector(0.f, 0.f, Height + 3.f), FVector(1.8f, 1.8f, 3.4f), 1, 0.f, 1.f);
		}
		SpawnLight(P + FVector(0.f, 0.f, 160.f), FLinearColor(1.f, 0.6f, 0.3f), 1400.f, 650.f, true, 0.2f);
	}

	// Skull piles along the hall's walls, banners bearing Antiga Alexandria's sigil.
	for (int32 Pile = 0; Pile < 9; ++Pile)
	{
		const float Side = (Pile % 2 == 0) ? -1.f : 1.f;
		const FVector Spot(Random.FRandRange(BarrowSouthX + 150.f, BarrowNorthX - 200.f), Side * (BarrowHalfWidth - 90.f), 0.f);
		for (int32 Skull = 0; Skull < 14; ++Skull)
		{
			const float Layer = Skull < 7 ? 0.f : (Skull < 11 ? 1.f : 2.f);
			const FVector Offset(Random.FRandRange(-55.f, 55.f) * (1.f - Layer * 0.3f), Random.FRandRange(-25.f, 25.f), 10.f + Layer * 17.f);
			Builder.AddBlob(Bone, Spot + Offset, FVector(10.f, 8.f, 9.f), 1, 0.12f, 3.f, -0.3f);
		}
	}
	for (int32 Banner = 0; Banner < 4; ++Banner)
	{
		const float Side = (Banner % 2 == 0) ? -1.f : 1.f;
		const float X = BarrowInnerX - 300.f - (Banner / 2) * 650.f;
		AddBanner(Builder, FVector(X, Side * (BarrowHalfWidth - 52.f), 400.f), Side > 0.f ? -90.f : 90.f, 230.f, TEXT("Cloth_Rough:Crimson"), true);
	}
	Spawn(Builder, TEXT("Barrow"));

	// Burial mounds outside, grassed over, one with a standing stone.
	FShadowGodsMeshBuilder Mounds(5100);
	int32 Index = 0;
	for (const FShadowGodsSliceArtLayout::FPlacement& Mound : Layout.Mounds)
	{
		Mounds.AddBlob(Grass, Mound.Location, FVector(Mound.Size, Mound.Size, Mound.Height), 3, 0.08f, 1.6f, -1.f, true);
		if (Index++ % 2 == 0)
		{
			Mounds.AddRoughBox(Rock, Mound.Location + FVector(0.f, 0.f, Mound.Height - 70.f + 95.f), FVector(22.f, 38.f, 95.f), 5.f);
		}
	}
	Spawn(Mounds, TEXT("Mounds"));
}
void FShadowGodsSliceArt::AddBarrel(FShadowGodsMeshBuilder& Builder, const FVector& Base)
{
	Builder.AddCylinder(Planks, Base, 27.f, 32.f, 42.f, 14, true, false);
	Builder.AddCylinder(Planks, Base + FVector(0.f, 0.f, 42.f), 32.f, 27.f, 42.f, 14, false, true);
	for (float Z : { 10.f, 40.f, 72.f })
	{
		const float Radius = Z < 42.f ? FMath::Lerp(27.f, 32.f, Z / 42.f) : FMath::Lerp(32.f, 27.f, (Z - 42.f) / 42.f);
		Builder.AddCylinder(Rust, Base + FVector(0.f, 0.f, Z - 3.f), Radius + 1.2f, Radius + 1.2f, 6.f, 14, false, false);
	}
}
