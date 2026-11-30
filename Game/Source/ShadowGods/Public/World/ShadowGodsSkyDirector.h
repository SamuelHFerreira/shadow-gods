#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/ShadowGodsWorldClock.h"
#include "ShadowGodsSkyDirector.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UMaterialInstanceDynamic;
class UMaterialParameterCollection;
class UPostProcessComponent;
class UProceduralMeshComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;
class UVolumetricCloudComponent;

/**
 * The Vale's sky, light and weather on screen (client-side; never on a dedicated server, nor in
 * -nullrhi runs). Every frame it reads the replicated clock and weather from AShadowGodsGameState
 * and drives:
 * - the sun (atmosphere light 0, physical units: 100 000 lux above the atmosphere, which reddens
 *   it near the horizon) and the moon (atmosphere light 1: 0.25 lux, cool, its disc in the sky),
 *   each casting virtual shadow maps only while it is the key light;
 * - the sky atmosphere, the volumetric clouds (coverage, density, storm look), the real-time sky
 *   light, the height and volumetric fog;
 * - exposure limits and the colour grade per mood (dawn, day, dusk, night, overcast, rain, storm,
 *   fog);
 * - with the ShadowGodsArt plugin: the sky dome (stars and the galaxy band turning at night, the
 *   eclipse behind the clouds), the camera-following rain and MPC_SG_World (NightFactor, Wetness,
 *   Puddles, RainIntensity, Lightning, WindStrength) for the plugin's materials;
 * - storm lightning, struck on the same quarter-seconds on every machine.
 * Without the plugin the sky atmosphere draws a plainer sky (no stars, no rain).
 * See Game/Docs/art-pipeline.md ("Lighting, sky and weather").
 */
UCLASS(NotBlueprintable, NotPlaceable)
class SHADOWGODS_API AShadowGodsSkyDirector : public AActor
{
	GENERATED_BODY()

public:
	AShadowGodsSkyDirector();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** What the sky shows now. */
	float GetSunElevation() const { return SunElevation; }
	float GetMoonElevation() const { return MoonElevation; }
	/** The middle of the exposure range (EV100) the director allows for the current mood. */
	float GetTargetExposure() const { return TargetEV100; }

	/** Applies the current time and weather at once (light directions included), e.g. after a jump in time. */
	void ApplyNow();

	/** Starts a lightning strike now, whatever the weather (the art review's storm shots). */
	void StrikeNow();

private:
	void SetupAssets();
	void BuildRainMesh();
	void Apply(float DeltaSeconds, bool bForce);
	void ApplyLightning(float DeltaSeconds, const FShadowGodsWeatherState* Weather, double ServerSeconds, float Lightning);
	void SetWorldParameter(FName Name, float Value);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDirectionalLightComponent> Moon;

	/** A storm's lightning: a brief, cold, shadowless light from the sky. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDirectionalLightComponent> Flash;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkyAtmosphereComponent> Atmosphere;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UVolumetricCloudComponent> Clouds;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UExponentialHeightFogComponent> Fog;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPostProcessComponent> PostProcess;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> SkyDome;

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Rain;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SkyMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RainMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> WorldParameters;

	TMap<FName, float> LastWorldParameters;
	// The last values given to setters that rebuild render state, so they only run on a change.
	float LastMie = -1.f;
	float LastSkyGrey = -1.f;
	float LastCloudBottom = -1.f;
	float LastCloudHeight = -1.f;
	float LastHaze = -1.f;
	float LastMist = -1.f;
	/** After a jump in time the exposure adapts at once instead of over many seconds. */
	double FastExposureUntil = -1.0;
	float LastTargetEV100 = -100.f;
	FVector AppliedSunDirection = FVector::ZeroVector;
	FVector AppliedMoonDirection = FVector::ZeroVector;
	float SunElevation = 0.f;
	float MoonElevation = 0.f;
	float TargetEV100 = 0.f;

	// Lightning: the strike playing now.
	int64 LastStrikeWindow = -1;
	double StrikeStartSeconds = -100.0;
	FVector StrikeDirection = FVector::UpVector;
	float StrikePeak = 0.f;
};
