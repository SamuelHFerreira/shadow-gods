#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/ShadowGodsWorldClock.h"
#include "ShadowGodsArtReviewDirector.generated.h"

class ACameraActor;

/**
 * Art review (development builds): -SGArtReview lines up every class/race and enemy look on the
 * road south of Millhaven, then flies a camera through the slice's locations, saving a screenshot
 * at each (Saved/Screenshots/<platform>/artreview_*.png) and quitting. Run it in a rendered session,
 * e.g. UnrealEditor.exe <project> -game -windowed -ResX=1280 -ResY=720 -skipmenu -SGArtReview.
 * -SGArtReview=<name> restricts the tour to shots whose name contains <name>. The guard_* shots
 * show the heroes with their guard raised; guard_sparks also fires each block outcome's sparks.
 * death_fall and death_down kill the enemy lineup and catch it falling, then lying still;
 * death_revived brings it back to its feet. The npc_lineup_* shots show every speaking NPC's look.
 *
 * The tour runs at a fixed, flattering time (16:00, clear) with the clock stopped. The sky_* shots
 * set their own time and weather (sky_<vista>_<mood>: dawn, morning, noon, dusk, night, overcast,
 * rain, storm, fog from the town square, the Vale and high above it), and hud_clock shows the HUD
 * from the player's camera.
 *
 * The ships_* shots show every airship class and named ship (the kit's SGDE meshes), each from her
 * own bow quarter: moored at the piers, circling (the camera keeps pace), on the slipway, or put in
 * the Grand Pier's berth for the shot; ships_harbour_golden and ships_harbour_night take in the
 * whole harbour at golden hour and at night, and ships_night_* show two ships' lights close by.
 *
 * Every site adds its own shots (IShadowGodsContinentSite::GetReviewShots; the Proving's are
 * proving_*), and the director builds a shot's site on this machine before framing it.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsArtReviewDirector : public AActor
{
	GENERATED_BODY()

public:
	AShadowGodsArtReviewDirector();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FShot
	{
		FString Name;
		FVector Camera;
		FVector Target;
		float FieldOfView = 70.f;
		/** Time of day for the shot (hours); negative keeps the tour's time. */
		float Hour = -1.f;
		EShadowGodsWeather Weather = EShadowGodsWeather::Clear;
		/** A storm shot that waits for a lightning strike. */
		bool bStrike = false;
		/**
		 * A ship shot: the kit ship tagged so (UShadowGodsAirshipComponent), Camera and Target in her
		 * space (bow +X, starboard +Y, up +Z), followed as she moves.
		 */
		FName Ship;
		/** Fill the players' berths with these vessels first (berth order). */
		TArray<FName> Berths;
		/** A site's own shot (IShadowGodsContinentSite::GetReviewShots): the site is built here first. */
		FName Site;
	};

	void SpawnLineup();
	void FrameShot(const FShot& Shot);
	/** Points the camera at a ship shot's ship where she is now; false if she isn't there (yet). */
	bool FrameShip(const FShot& Shot);

	TArray<FShot> Shots;
	int32 ShotIndex = -1;
	double NextActionTime = 0.0;
	bool bWaitingForCapture = false;
	bool bSparksFired = false;
	bool bStrikeFired = false;
	double FrameSeconds = 0.0;
	double GPUFrameSeconds = 0.0;
	int32 Frames = 0;
	/** Frame and GPU time while the current shot settles (logged with its capture). */
	double ShotFrameSeconds = 0.0;
	double ShotGPUSeconds = 0.0;
	double ShotGameThreadSeconds = 0.0;
	double ShotRenderThreadSeconds = 0.0;
	int32 ShotFrames = 0;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	/** The four heroes of the lineup (guard shots raise their guard). */
	TArray<TWeakObjectPtr<class AShadowGodsCharacterBase>> LineupHeroes;

	/** The four enemies of the lineup (the death shots kill them). */
	TArray<TWeakObjectPtr<class AShadowGodsCharacterBase>> LineupEnemies;
	double DeathTime = -1.0;
	double ReviveTime = -1.0;

	/** The time and weather the last shot was set to (sky shots change them). */
	float CurrentHour = -1.f;
	EShadowGodsWeather CurrentWeather = EShadowGodsWeather::Clear;
};
