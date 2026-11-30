#include "World/ShadowGodsSkyDirector.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Core/ShadowGodsGameState.h"
#include "World/ShadowGodsSliceLayout.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "ProceduralMeshComponent.h"
#include "ShadowGods.h"

namespace ShadowGodsSky
{
	/** Physical units: the sun above the atmosphere (the atmosphere dims and reddens it on the way down). */
	constexpr float SunIlluminance = 100000.f;
	/** A near-full moon. */
	constexpr float MoonIlluminance = 0.35f;
	/** Directional lights only turn in steps this big: every turn invalidates their virtual shadow map pages. */
	constexpr float LightStepDegrees = 0.1f;
	/** The sky dome: an IsSky sphere far beyond the clouds' tracing distance (the engine sphere is 4096 cm). */
	constexpr float SkyDomeScale = 200.f * 1000.f * 100.f / 4096.f;
	/** The rain box around the camera (cm); M_SG_Rain wraps its streaks inside it. */
	const FVector RainBox(3000.f, 3000.f, 1800.f);
	constexpr int32 RainStreaks = 2600;

	float Smooth(float Edge0, float Edge1, float X)
	{
		return FMath::SmoothStep(Edge0, Edge1, X);
	}

	/** Exposure for a clear sky by the sun's elevation (EV100; see Game/Docs/art-pipeline.md, "Moods"). */
	float ClearSkyEV100(float SunElevation)
	{
		static const FVector2f Points[] = {
			{ -18.f, -0.5f }, { -12.f, 0.f }, { -8.f, 2.f }, { -5.f, 4.6f }, { -2.f, 7.f }, { 1.f, 8.6f }, { 4.f, 9.7f },
			{ 8.f, 10.9f }, { 15.f, 12.4f }, { 22.f, 13.3f }, { 35.f, 14.2f }, { 60.f, 14.7f },
		};
		if (SunElevation <= Points[0].X)
		{
			return Points[0].Y;
		}
		for (int32 Index = 1; Index < UE_ARRAY_COUNT(Points); ++Index)
		{
			if (SunElevation <= Points[Index].X)
			{
				const float T = (SunElevation - Points[Index - 1].X) / (Points[Index].X - Points[Index - 1].X);
				return FMath::Lerp(Points[Index - 1].Y, Points[Index].Y, T);
			}
		}
		return Points[UE_ARRAY_COUNT(Points) - 1].Y;
	}

	/** Rough colour and strength of sunlight at the ground (relative, 0..1 per channel) - air mass reddening. */
	FLinearColor SunAtGround(float SunElevation)
	{
		if (SunElevation < -1.f)
		{
			return FLinearColor::Black;
		}
		const float Elevation = FMath::Max(SunElevation, 0.f);
		// Kasten-Young air mass.
		const float AirMass = 1.f / (FMath::Sin(FMath::DegreesToRadians(Elevation)) + 0.50572f * FMath::Pow(Elevation + 6.07995f, -1.6364f));
		const FLinearColor Extinction(0.09f, 0.17f, 0.34f);
		const float Horizon = Smooth(-1.f, 1.f, SunElevation);
		return FLinearColor(FMath::Exp(-Extinction.R * AirMass), FMath::Exp(-Extinction.G * AirMass), FMath::Exp(-Extinction.B * AirMass)) * Horizon;
	}

	/** One look of the colour grade. */
	struct FGrade
	{
		float Saturation = 1.f;
		float Contrast = 1.f;
		float ShadowSaturation = 1.f;
		FVector3f ShadowGain = FVector3f(1.f);
		FVector3f HighlightGain = FVector3f(1.f);
		float Bloom = 0.35f;
		float Vignette = 0.25f;
		float Grain = 0.04f;

		static FGrade Lerp(const FGrade& A, const FGrade& B, float Alpha)
		{
			FGrade Out;
			Out.Saturation = FMath::Lerp(A.Saturation, B.Saturation, Alpha);
			Out.Contrast = FMath::Lerp(A.Contrast, B.Contrast, Alpha);
			Out.ShadowSaturation = FMath::Lerp(A.ShadowSaturation, B.ShadowSaturation, Alpha);
			Out.ShadowGain = FMath::Lerp(A.ShadowGain, B.ShadowGain, Alpha);
			Out.HighlightGain = FMath::Lerp(A.HighlightGain, B.HighlightGain, Alpha);
			Out.Bloom = FMath::Lerp(A.Bloom, B.Bloom, Alpha);
			Out.Vignette = FMath::Lerp(A.Vignette, B.Vignette, Alpha);
			Out.Grain = FMath::Lerp(A.Grain, B.Grain, Alpha);
			return Out;
		}
	};

	// Neutral by day (materials are judged at noon); warm keys against cool shadows at dawn and dusk;
	// cool and desaturated shadows at night, where lamps keep their colour; weather mutes and softens.
	const FGrade DayGrade{ 1.02f, 1.04f, 1.f, FVector3f(0.98f, 0.99f, 1.03f), FVector3f(1.02f, 1.f, 0.97f), 0.35f, 0.25f, 0.04f };
	const FGrade GoldenGrade{ 1.f, 1.05f, 0.95f, FVector3f(0.94f, 0.97f, 1.08f), FVector3f(1.04f, 1.f, 0.95f), 0.5f, 0.3f, 0.04f };
	const FGrade NightGrade{ 0.85f, 1.06f, 0.6f, FVector3f(0.93f, 0.98f, 1.1f), FVector3f(1.f, 1.f, 1.f), 0.75f, 0.35f, 0.06f };
	const FGrade OvercastGrade{ 0.92f, 0.96f, 0.9f, FVector3f(0.98f, 0.99f, 1.02f), FVector3f(1.f, 1.f, 1.f), 0.3f, 0.25f, 0.04f };
	const FGrade RainGrade{ 0.78f, 1.02f, 0.8f, FVector3f(0.96f, 0.98f, 1.04f), FVector3f(0.99f, 1.f, 1.01f), 0.45f, 0.3f, 0.05f };
	const FGrade StormGrade{ 0.8f, 1.15f, 0.8f, FVector3f(0.94f, 0.97f, 1.07f), FVector3f(1.f, 1.f, 1.02f), 0.45f, 0.38f, 0.05f };
	const FGrade FogGrade{ 0.8f, 0.9f, 0.85f, FVector3f(1.f, 1.f, 1.f), FVector3f(1.f, 1.f, 1.f), 0.4f, 0.2f, 0.03f };

	bool Changed(float& Last, float Value, float Epsilon)
	{
		if (FMath::Abs(Last - Value) <= Epsilon)
		{
			return false;
		}
		Last = Value;
		return true;
	}
}

AShadowGodsSkyDirector::AShadowGodsSkyDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	bReplicates = false;
	SetCanBeDamaged(false);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Root);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetUsingAbsoluteRotation(true);
	Sun->SetAtmosphereSunLight(true);
	Sun->SetAtmosphereSunLightIndex(0);
	Sun->SetForwardShadingPriority(1);
	Sun->SetLightColor(FLinearColor(FColor(255, 245, 236)));
	Sun->SetIntensity(ShadowGodsSky::SunIlluminance);
	Sun->SetLightSourceAngle(0.53f);
	Sun->SetDynamicShadowDistanceMovableLight(60000.f);
	Sun->ContactShadowLength = 0.04f;
	Sun->bCastCloudShadows = true;
	Sun->bCastShadowsOnClouds = true;
	Sun->SetVolumetricScatteringIntensity(1.f);
	// Both atmosphere lights light the whole level, the far landscape's lighting channel included.
	Sun->SetLightingChannels(true, true, false);

	Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	Moon->SetupAttachment(Root);
	Moon->SetMobility(EComponentMobility::Movable);
	Moon->SetUsingAbsoluteRotation(true);
	Moon->SetAtmosphereSunLight(true);
	Moon->SetAtmosphereSunLightIndex(1);
	Moon->SetForwardShadingPriority(0);
	Moon->SetLightColor(FLinearColor(FColor(207, 219, 255)));
	Moon->SetIntensity(ShadowGodsSky::MoonIlluminance);
	// A little larger than the real moon, so its disc reads in the sky.
	Moon->SetLightSourceAngle(1.1f);
	Moon->SetDynamicShadowDistanceMovableLight(30000.f);
	Moon->bCastCloudShadows = true;
	Moon->SetVolumetricScatteringIntensity(1.f);
	Moon->SetLightingChannels(true, true, false);

	Flash = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("LightningFlash"));
	Flash->SetupAttachment(Root);
	Flash->SetMobility(EComponentMobility::Movable);
	Flash->SetUsingAbsoluteRotation(true);
	Flash->SetAtmosphereSunLight(false);
	Flash->SetCastShadows(false);
	Flash->SetLightColor(FLinearColor(FColor(221, 230, 255)));
	Flash->SetIntensity(0.f);
	Flash->SetVolumetricScatteringIntensity(2.f);
	Flash->SetLightingChannels(true, true, false);
	Flash->SetVisibility(false);

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SkyAtmosphere"));
	Atmosphere->SetupAttachment(Root);

	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(Root);
	Clouds->SetLayerBottomAltitude(1.5f);
	Clouds->SetLayerHeight(4.f);
	Clouds->SetbUsePerSampleAtmosphericLightTransmittance(true);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->bLowerHemisphereIsBlack = false;
	// The Vale's average ground (#4E4A3E): what the sky light's lower half sees.
	SkyLight->SetLowerHemisphereColor(FLinearColor(FColor(78, 74, 62)));
	// The real-time capture already sees the clouds: their ambient occlusion would count them twice.
	SkyLight->bCloudAmbientOcclusion = false;
	SkyLight->SetIntensity(1.f);

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("HeightFog"));
	Fog->SetupAttachment(Root);
	Fog->SetVolumetricFog(true);
	Fog->SetFogMaxOpacity(1.f);

	PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Grade"));
	PostProcess->SetupAttachment(Root);
	PostProcess->bUnbound = true;

	SkyDome = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SkyDome"));
	SkyDome->SetupAttachment(Root);
	SkyDome->SetMobility(EComponentMobility::Movable);
	SkyDome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkyDome->SetCanEverAffectNavigation(false);
	SkyDome->SetCastShadow(false);
	SkyDome->bVisibleInRayTracing = false;
	SkyDome->bAffectDynamicIndirectLighting = false;
	SkyDome->bAffectDistanceFieldLighting = false;
	SkyDome->SetUsingAbsoluteScale(true);
	SkyDome->SetWorldScale3D(FVector(ShadowGodsSky::SkyDomeScale));
	SkyDome->SetVisibility(false);
}

void AShadowGodsSkyDirector::BeginPlay()
{
	Super::BeginPlay();
	SetActorLocation(FVector::ZeroVector);
	SetupAssets();
	ApplyNow();
}

void AShadowGodsSkyDirector::SetupAssets()
{
	// The engine's volumetric cloud material: Cloud_GlobalCoverage, Cloud_GlobalDensity and
	// StormClouds give the weather its sky (probed in the art builder; see art-pipeline.md).
	if (UMaterialInterface* CloudBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
	{
		CloudMaterial = UMaterialInstanceDynamic::Create(CloudBase, this);
		Clouds->SetMaterial(CloudMaterial);
		// Storm banks in a neutral slate grey (the engine's default leans blue).
		CloudMaterial->SetVectorParameterValue(TEXT("Storm_AlbedoColor"), FLinearColor(0.33f, 0.34f, 0.36f, 0.333333f));
	}
	else
	{
		UE_LOG(LogShadowGods, Warning, TEXT("Sky: the engine's volumetric cloud material is missing; no clouds."));
		Clouds->SetVisibility(false);
	}

	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(this);
	if (!Art || !Art->IsAvailable())
	{
		UE_LOG(LogShadowGods, Display, TEXT("Sky: no ShadowGodsArt plugin; the sky atmosphere draws a plain sky (no stars, no rain)."));
		return;
	}

	WorldParameters = Art->GetWorldParameters();
	UStaticMesh* DomeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere"));
	if (UMaterialInterface* DomeMaterial = Art->GetMaterial(TEXT("M_SG_SkyDome")); DomeMaterial && DomeMesh)
	{
		SkyMaterial = UMaterialInstanceDynamic::Create(DomeMaterial, this);
		SkyDome->SetStaticMesh(DomeMesh);
		SkyDome->SetMaterial(0, SkyMaterial);
		SkyDome->SetVisibility(true);
		// The eclipse hangs in the northern sky (ShadowGodsSliceLayout::EclipseCenter's direction and size).
		const FVector EclipseDirection = ShadowGodsSliceLayout::EclipseCenter.GetSafeNormal();
		SkyMaterial->SetVectorParameterValue(TEXT("EclipseDirection"), FLinearColor(EclipseDirection));
		SkyMaterial->SetScalarParameterValue(TEXT("EclipseRadius"), FMath::Atan(ShadowGodsSliceLayout::EclipseRadius / ShadowGodsSliceLayout::EclipseCenter.Size()));
		SkyMaterial->SetScalarParameterValue(TEXT("LatitudeDeg"), ShadowGodsWorldClock::LatitudeDegrees);
	}
	else
	{
		UE_LOG(LogShadowGods, Warning, TEXT("Sky: M_SG_SkyDome missing from the ShadowGodsArt plugin (build its \"sky\" step); no stars."));
	}

	if (UMaterialInterface* RainBase = Art->GetMaterial(TEXT("M_SG_Rain")))
	{
		RainMaterial = UMaterialInstanceDynamic::Create(RainBase, this);
		BuildRainMesh();
	}
}

void AShadowGodsSkyDirector::BuildRainMesh()
{
	using namespace ShadowGodsSky;
	Rain = NewObject<UProceduralMeshComponent>(this, TEXT("Rain"));
	Rain->SetupAttachment(Root);
	Rain->SetMobility(EComponentMobility::Movable);
	Rain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Rain->SetCanEverAffectNavigation(false);
	Rain->SetCastShadow(false);
	Rain->bVisibleInRayTracing = false;
	Rain->bAffectDynamicIndirectLighting = false;
	Rain->bAffectDistanceFieldLighting = false;
	Rain->bVisibleInReflectionCaptures = false;
	Rain->bVisibleInRealTimeSkyCaptures = false;
	// The material moves every streak into a box around the camera, wherever the mesh is.
	Rain->SetBoundsScale(40.f);
	Rain->RegisterComponent();

	// Each streak is a quad collapsed onto its centre; UV0 says which corner, UV1.x is its random.
	FRandomStream Random(0x5A17);
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UV0, UV1, Unused;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	Vertices.Reserve(RainStreaks * 4);
	Triangles.Reserve(RainStreaks * 6);
	const FVector2D Corners[] = { FVector2D(0.f, 0.f), FVector2D(1.f, 0.f), FVector2D(1.f, 1.f), FVector2D(0.f, 1.f) };
	for (int32 Streak = 0; Streak < RainStreaks; ++Streak)
	{
		const FVector Center(Random.FRandRange(-0.5f, 0.5f) * RainBox.X, Random.FRandRange(-0.5f, 0.5f) * RainBox.Y, Random.FRandRange(-0.5f, 0.5f) * RainBox.Z);
		const float Roll = Random.FRand();
		const int32 First = Vertices.Num();
		for (const FVector2D& Corner : Corners)
		{
			Vertices.Add(Center);
			Normals.Add(FVector::UpVector);
			UV0.Add(Corner);
			UV1.Add(FVector2D(Roll, 0.f));
			Tangents.Add(FProcMeshTangent(1.f, 0.f, 0.f));
		}
		Triangles.Append({ First, First + 1, First + 2, First, First + 2, First + 3 });
	}
	Rain->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UV0, UV1, Unused, Unused, Colors, Tangents, false);
	Rain->SetMaterial(0, RainMaterial);
	RainMaterial->SetVectorParameterValue(TEXT("Box"), FLinearColor(RainBox.X, RainBox.Y, RainBox.Z, 0.f));
	Rain->SetVisibility(false);
}

void AShadowGodsSkyDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Apply(DeltaSeconds, false);
}

void AShadowGodsSkyDirector::ApplyNow()
{
	Apply(0.f, true);
}

void AShadowGodsSkyDirector::StrikeNow()
{
	const UWorld* World = GetWorld();
	const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
	StrikeStartSeconds = GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.0);
	StrikeDirection = FRotator(55.f, 200.f, 0.f).Vector();
	StrikePeak = 4.f * FMath::Pow(2.f, TargetEV100) * 2.2f;
	Flash->SetWorldRotation((-StrikeDirection).Rotation());
}

void AShadowGodsSkyDirector::SetWorldParameter(FName Name, float Value)
{
	if (!WorldParameters)
	{
		return;
	}
	float& Last = LastWorldParameters.FindOrAdd(Name, -1.f);
	if (FMath::Abs(Last - Value) < 1e-3f)
	{
		return;
	}
	Last = Value;
	if (UMaterialParameterCollectionInstance* Instance = GetWorld()->GetParameterCollectionInstance(WorldParameters))
	{
		Instance->SetScalarParameterValue(Name, Value);
	}
}

void AShadowGodsSkyDirector::Apply(float DeltaSeconds, bool bForce)
{
	using namespace ShadowGodsSky;
	UWorld* World = GetWorld();
	const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
	const double ServerSeconds = GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.0);
	const float Hour = GameState ? GameState->GetTimeOfDayHours() : ShadowGodsWorldClock::DefaultStartHour;
	const FShadowGodsWeatherBlend Weather = GameState ? GameState->GetWeatherBlend() : FShadowGodsWeatherBlend::For(EShadowGodsWeather::Clear);

	const FVector SunDirection = ShadowGodsWorldClock::SunDirection(Hour);
	const FVector MoonDirection = ShadowGodsWorldClock::MoonDirection(Hour);
	SunElevation = ShadowGodsWorldClock::ElevationDegrees(SunDirection);
	MoonElevation = ShadowGodsWorldClock::ElevationDegrees(MoonDirection);

	// --- How much of each mood -------------------------------------------------------------------
	const float Day = Smooth(-6.f, 6.f, SunElevation);
	const float NightFactor = 1.f - Smooth(-8.f, 4.f, SunElevation);
	const float DeepNight = 1.f - Smooth(-12.f, -3.f, SunElevation);
	const float Golden = Smooth(-7.f, 0.f, SunElevation) * (1.f - Smooth(7.f, 20.f, SunElevation));
	const bool bMorning = Hour < 12.f;
	const float Overcast = Smooth(0.5f, 1.f, Weather.CloudCoverage) * FMath::Lerp(0.7f, 1.f, Weather.CloudDensity);
	const float FogAmount = Weather.FogDensity * (1.f - 0.6f * Overcast);
	const float MoonUp = Smooth(-3.f, 5.f, MoonElevation);

	// --- Sun and moon ----------------------------------------------------------------------------
	if (bForce || FVector::DotProduct(SunDirection, AppliedSunDirection) < FMath::Cos(FMath::DegreesToRadians(LightStepDegrees)))
	{
		AppliedSunDirection = SunDirection;
		Sun->SetWorldRotation((-SunDirection).Rotation());
	}
	if (bForce || FVector::DotProduct(MoonDirection, AppliedMoonDirection) < FMath::Cos(FMath::DegreesToRadians(LightStepDegrees)))
	{
		AppliedMoonDirection = MoonDirection;
		Moon->SetWorldRotation((-MoonDirection).Rotation());
	}
	// Overcast hides the sun's disc and softens its shadows; fog diffuses it.
	Sun->SetIntensity(SunIlluminance * (1.f - 0.85f * Overcast) * (1.f - 0.4f * FogAmount));
	// Changing the source angle rebuilds the light's render state: only in quarter-degree steps.
	const float SourceAngle = FMath::GridSnap(FMath::Lerp(0.53f, 8.f, FMath::Max(Overcast, FogAmount * 0.6f)), 0.25f);
	if (bForce || FMath::Abs(Sun->LightSourceAngle - FMath::Max(SourceAngle, 0.53f)) > 0.01f)
	{
		Sun->SetLightSourceAngle(FMath::Max(SourceAngle, 0.53f));
	}
	const bool bSunVisible = SunElevation > -14.f;
	if (Sun->IsVisible() != bSunVisible)
	{
		Sun->SetVisibility(bSunVisible);
	}
	const bool bSunShadows = SunElevation > -1.5f;
	if (Sun->CastShadows != bSunShadows)
	{
		Sun->SetCastShadows(bSunShadows);
	}
	Moon->SetIntensity(MoonIlluminance * MoonUp * (1.f - 0.85f * Overcast) * (1.f - 0.5f * FogAmount));
	const bool bMoonVisible = MoonElevation > -5.f;
	if (Moon->IsVisible() != bMoonVisible)
	{
		Moon->SetVisibility(bMoonVisible);
	}
	// The moon is the key light (and casts) only once the sun is well down.
	const bool bMoonShadows = SunElevation < -6.f && MoonElevation > 2.f;
	if (Moon->CastShadows != bMoonShadows)
	{
		Moon->SetCastShadows(bMoonShadows);
	}

	// --- Exposure: per-mood limits, blended with the sun ------------------------------------------
	const float WeatherShift = -(3.5f * Overcast + 0.8f * Weather.RainIntensity + 0.5f * Weather.Lightning + 1.2f * FogAmount * (1.f - Overcast)) * Day;
	TargetEV100 = ClearSkyEV100(SunElevation) + WeatherShift;
	// The day turns slowly enough for the eye to follow; a jump in time or weather snaps the exposure.
	const double RealSeconds = World ? World->GetRealTimeSeconds() : 0.0;
	if (FMath::Abs(TargetEV100 - LastTargetEV100) > 1.f)
	{
		FastExposureUntil = RealSeconds + 1.5;
	}
	LastTargetEV100 = TargetEV100;
	const bool bFastExposure = RealSeconds < FastExposureUntil;

	// --- Lightning -------------------------------------------------------------------------------
	ApplyLightning(DeltaSeconds, GameState ? &GameState->GetWeatherState() : nullptr, ServerSeconds, Weather.Lightning);
	const float FlashLevel = StrikePeak > 0.f ? Flash->Intensity / StrikePeak : 0.f;

	// --- Sky light -------------------------------------------------------------------------------
	// A little lift at night keeps shadowed ground readable under the moon; a strike floods the sky.
	SkyLight->SetIntensity(FMath::Lerp(1.f, 1.6f, DeepNight) * (1.f + 0.4f * Overcast) * (1.f + 2.f * FlashLevel));

	// --- Atmosphere and clouds -------------------------------------------------------------------
	{
		const float Mie = 0.003996f * (1.f + 2.f * FogAmount + 1.2f * Overcast + 0.2f * Golden);
		if (bForce || Changed(LastMie, Mie, 1.5e-4f))
		{
			Atmosphere->SetMieScatteringScale(Mie);
		}
		// Under a full cloud deck the air between the viewer and the clouds turns grey, not blue.
		if (bForce || Changed(LastSkyGrey, Overcast, 0.01f))
		{
			Atmosphere->SetSkyAndAerialPerspectiveLuminanceFactor(FMath::Lerp(FLinearColor::White, FLinearColor(1.f, 0.96f, 0.8f), Overcast));
		}
	}
	if (CloudMaterial)
	{
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), FMath::Lerp(-0.55f, 0.9f, Weather.CloudCoverage));
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), FMath::Lerp(0.006f, 0.03f, Weather.CloudDensity));
		CloudMaterial->SetScalarParameterValue(TEXT("StormClouds"), Smooth(0.6f, 1.f, Weather.CloudDensity));
		const float Bottom = FMath::Lerp(1.5f, 0.9f, Weather.CloudDensity);
		const float Height = FMath::Lerp(4.f, 9.f, Weather.Lightning);
		if (bForce || Changed(LastCloudBottom, Bottom, 0.01f))
		{
			Clouds->SetLayerBottomAltitude(Bottom);
		}
		if (bForce || Changed(LastCloudHeight, Height, 0.05f))
		{
			Clouds->SetLayerHeight(Height);
		}
	}

	// --- Fog -------------------------------------------------------------------------------------
	{
		// A thin haze, thicker at dawn and dusk, murky in rain; the second layer is ground mist that
		// gathers on clear nights and mornings and becomes the fog of foggy weather.
		const float Haze = FMath::Lerp(0.002f, 0.007f, Weather.FogDensity) + 0.0004f * Golden + 0.0008f * DeepNight + 0.003f * Weather.RainIntensity;
		const float Mist = FMath::Max3(Smooth(0.55f, 1.f, Weather.FogDensity), (bMorning ? 0.3f : 0.06f) * Golden, 0.15f * DeepNight);
		if (bForce || Changed(LastHaze, Haze, 1e-5f))
		{
			Fog->SetFogDensity(Haze);
			Fog->SetFogHeightFalloff(FMath::Lerp(0.2f, 0.45f, Weather.FogDensity));
			Fog->SetStartDistance(FMath::Lerp(800.f, 0.f, Weather.FogDensity));
			Fog->SetVolumetricFogExtinctionScale(FMath::Lerp(1.f, 2.5f, Weather.FogDensity));
			Fog->SetVolumetricFogDistance(FMath::Lerp(20000.f, 9000.f, Weather.FogDensity));
		}
		if (bForce || Changed(LastMist, Mist, 1e-4f))
		{
			FExponentialHeightFogData Ground;
			Ground.FogDensity = 0.025f * Mist;
			Ground.FogHeightFalloff = 0.8f;
			Ground.FogHeightOffset = 0.f;
			Fog->SetSecondFogData(Ground);
		}
		// A faint glow of the sun through the haze; the fog's colour comes from the sky atmosphere and
		// the volumetric fog scatters the sun and moon physically.
		const FLinearColor SunGround = SunAtGround(SunElevation) * (1.f - 0.85f * Overcast);
		Fog->SetDirectionalInscatteringColor(SunGround * (SunIlluminance * 0.0006f));
		Fog->SetDirectionalInscatteringExponent(FMath::Lerp(6.f, 14.f, Day * (1.f - Golden)));
		Fog->SetDirectionalInscatteringStartDistance(2000.f);
		Fog->SetFogInscatteringColor(FLinearColor::Black);
		Fog->SetVolumetricFogAlbedo(FColor(232, 234, 238));
		Fog->SetVolumetricFogScatteringDistribution(FMath::Lerp(0.6f, 0.75f, Golden));
	}

	// --- Exposure and grade ----------------------------------------------------------------------
	{
		using FGrade = ShadowGodsSky::FGrade;
		FGrade Grade = FGrade::Lerp(DayGrade, GoldenGrade, Golden);
		Grade = FGrade::Lerp(Grade, NightGrade, DeepNight);
		Grade = FGrade::Lerp(Grade, OvercastGrade, Overcast * (1.f - Weather.RainIntensity) * 0.85f);
		Grade = FGrade::Lerp(Grade, RainGrade, Weather.RainIntensity * (1.f - Weather.Lightning) * 0.85f);
		Grade = FGrade::Lerp(Grade, StormGrade, Weather.Lightning * 0.85f);
		Grade = FGrade::Lerp(Grade, FogGrade, FogAmount * 0.85f);

		FPostProcessSettings& Settings = PostProcess->Settings;
		Settings.bOverride_AutoExposureMethod = true;
		Settings.AutoExposureMethod = AEM_Histogram;
		Settings.bOverride_AutoExposureMinBrightness = true;
		// The meter may brighten a dark view by up to 1.5 EV (shade, an interior) but never lift
		// night or a storm to daylight, nor darken much below the mood.
		Settings.AutoExposureMinBrightness = TargetEV100 - 1.5f;
		Settings.bOverride_AutoExposureMaxBrightness = true;
		Settings.AutoExposureMaxBrightness = TargetEV100 + 0.75f;
		Settings.bOverride_AutoExposureBias = true;
		Settings.AutoExposureBias = 0.f;
		Settings.bOverride_AutoExposureSpeedUp = true;
		Settings.AutoExposureSpeedUp = bFastExposure ? 40.f : 2.5f;
		Settings.bOverride_AutoExposureSpeedDown = true;
		Settings.AutoExposureSpeedDown = bFastExposure ? 40.f : 1.5f;
		Settings.bOverride_LocalExposureHighlightContrastScale = true;
		Settings.LocalExposureHighlightContrastScale = 0.75f;
		Settings.bOverride_LocalExposureShadowContrastScale = true;
		Settings.LocalExposureShadowContrastScale = 0.65f;

		Settings.bOverride_ColorSaturation = true;
		Settings.ColorSaturation = FVector4(Grade.Saturation, Grade.Saturation, Grade.Saturation, 1.f);
		Settings.bOverride_ColorContrast = true;
		Settings.ColorContrast = FVector4(Grade.Contrast, Grade.Contrast, Grade.Contrast, 1.f);
		Settings.bOverride_ColorSaturationShadows = true;
		Settings.ColorSaturationShadows = FVector4(1.f, 1.f, 1.f, Grade.ShadowSaturation);
		Settings.bOverride_ColorGainShadows = true;
		Settings.ColorGainShadows = FVector4(Grade.ShadowGain.X, Grade.ShadowGain.Y, Grade.ShadowGain.Z, 1.f);
		Settings.bOverride_ColorGainHighlights = true;
		Settings.ColorGainHighlights = FVector4(Grade.HighlightGain.X, Grade.HighlightGain.Y, Grade.HighlightGain.Z, 1.f);
		Settings.bOverride_BloomIntensity = true;
		Settings.BloomIntensity = Grade.Bloom;
		Settings.bOverride_VignetteIntensity = true;
		Settings.VignetteIntensity = Grade.Vignette;
		Settings.bOverride_FilmGrainIntensity = true;
		Settings.FilmGrainIntensity = Grade.Grain;
	}

	// --- Sky dome, rain and the materials' world parameters ----------------------------------------
	if (SkyMaterial)
	{
		SkyMaterial->SetScalarParameterValue(TEXT("StarBrightness"), 1.6f * DeepNight * DeepNight);
		// The sky turns once a day about the celestial pole.
		SkyMaterial->SetScalarParameterValue(TEXT("StarRotation"), FMath::DegreesToRadians(Hour * 15.f));
		SkyMaterial->SetScalarParameterValue(TEXT("EclipseDarkness"), FMath::Lerp(0.7f, 0.97f, NightFactor));
		SkyMaterial->SetScalarParameterValue(TEXT("CoronaGlow"), FMath::Lerp(1.4f, 0.9f, NightFactor) * (1.f - 0.6f * Overcast));
	}
	if (Rain && RainMaterial)
	{
		const bool bRaining = Weather.RainIntensity > 0.01f;
		if (Rain->IsVisible() != bRaining)
		{
			Rain->SetVisibility(bRaining);
		}
		if (bRaining)
		{
			const float Wind = 0.3f + 0.7f * Weather.Lightning;
			RainMaterial->SetScalarParameterValue(TEXT("RainIntensity"), Weather.RainIntensity);
			RainMaterial->SetVectorParameterValue(TEXT("Velocity"), FLinearColor(180.f * Wind, 70.f * Wind, -1100.f, 0.f));
			RainMaterial->SetScalarParameterValue(TEXT("Brightness"), FMath::Lerp(0.75f, 0.22f, NightFactor) * (1.f + 3.f * FlashLevel));
			RainMaterial->SetScalarParameterValue(TEXT("Opacity"), 0.5f);
		}
	}
	SetWorldParameter(TEXT("NightFactor"), NightFactor);
	SetWorldParameter(TEXT("Wetness"), Weather.Wetness);
	SetWorldParameter(TEXT("Puddles"), Smooth(0.5f, 1.f, Weather.Wetness) * 0.7f);
	SetWorldParameter(TEXT("RainIntensity"), Weather.RainIntensity);
	SetWorldParameter(TEXT("Lightning"), FlashLevel);
	SetWorldParameter(TEXT("WindStrength"), 0.3f + 0.4f * Weather.CloudDensity + 0.3f * Weather.Lightning);
}

void AShadowGodsSkyDirector::ApplyLightning(float DeltaSeconds, const FShadowGodsWeatherState* WeatherState, double ServerSeconds, float Lightning)
{
	const int32 Seed = WeatherState ? WeatherState->Seed : 0;
	// Strikes are looked up per quarter-second of server time, so every client sees the same ones.
	const int64 Window = FMath::FloorToInt64(ServerSeconds * 4.0);
	if (LastStrikeWindow < 0 || Window - LastStrikeWindow > 8)
	{
		LastStrikeWindow = Window - 1;
	}
	for (int64 Candidate = LastStrikeWindow + 1; Candidate <= Window; ++Candidate)
	{
		if (ShadowGodsWeatherSchedule::IsStrikeWindow(Seed, Candidate, Lightning))
		{
			const uint32 Hash = HashCombine(GetTypeHash(Seed), GetTypeHash(Candidate * 7919));
			const float Azimuth = static_cast<float>(Hash % 3600u) / 10.f;
			const float Elevation = 35.f + static_cast<float>((Hash / 3600u) % 35u);
			StrikeDirection = FRotator(Elevation, Azimuth, 0.f).Vector();
			StrikeStartSeconds = Candidate / 4.0;
			// A few times the scene's light, so a strike flares whatever the exposure.
			StrikePeak = 4.f * FMath::Pow(2.f, TargetEV100) * 2.2f * (0.6f + 0.4f * static_cast<float>((Hash >> 11) % 100u) / 100.f);
			Flash->SetWorldRotation((-StrikeDirection).Rotation());
		}
	}
	LastStrikeWindow = Window;

	// A strike flickers: a main stroke, a return stroke and a fading afterglow.
	const float T = static_cast<float>(ServerSeconds - StrikeStartSeconds);
	float Envelope = 0.f;
	if (T >= 0.f && T < 0.9f)
	{
		auto Pulse = [T](float Start, float Width) { return FMath::Max(0.f, 1.f - FMath::Abs(T - Start) / Width); };
		Envelope = FMath::Max3(Pulse(0.03f, 0.05f), 0.65f * Pulse(0.16f, 0.06f), 0.35f * Pulse(0.34f, 0.12f)) + 0.12f * FMath::Max(0.f, 1.f - T / 0.9f);
	}
	const float Intensity = StrikePeak * FMath::Min(Envelope, 1.f);
	Flash->SetIntensity(Intensity);
	const bool bVisible = Intensity > 0.f;
	if (Flash->IsVisible() != bVisible)
	{
		Flash->SetVisibility(bVisible);
	}
}
