#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "GameplayTagContainer.h"
#include "Core/ShadowGodsDifficulty.h"
#include "World/ShadowGodsWorldClock.h"
#include "ShadowGodsGameState.generated.h"

/** The world-state tags changed (every machine; see AShadowGodsGameState::OnWorldStateTagsChanged). */
DECLARE_MULTICAST_DELEGATE_OneParam(FShadowGodsWorldStateTagsChanged, const FGameplayTagContainer& /*WorldStateTags*/);

/**
 * Replicated world state. EclipseTimerSeconds/WorldStateTags are the mechanical hook for the
 * Eric/eclipse main-story beat (see GDD/cosmology.md and GDD/continents/continent-01-valcrest.md) -
 * a simple debug-adjustable countdown, not a full event-scripting system (see GDD non-goals).
 *
 * It also owns the time of day and the weather (World/ShadowGodsWorldClock.h). The server keeps an
 * anchor - the game time at one server time and the clock's speed - and the current weather turn;
 * both replicate only when they change, and every machine derives the clock from
 * GetServerWorldTimeSeconds(). Defaults: a game day lasts 48 real minutes, starting on Day 1 at
 * 08:00, with a seeded weather schedule. Command line: -SGTime=HH:MM, -SGDayMinutes=N,
 * -SGWeather=<name> (holds it), -SGWeatherSeed=N. Console (development builds; a client's command
 * goes to the server): sg.SetTime, sg.TimeScale, sg.DayMinutes, sg.Weather, sg.WeatherSeed.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AShadowGodsGameState();

	UPROPERTY(ReplicatedUsing = OnRep_WorldStateTags, BlueprintReadOnly, Category = "ShadowGods|World")
	FGameplayTagContainer WorldStateTags;

	/**
	 * The world-state tags changed: broadcast by the server when SetWorldStateTag changes them, and
	 * on clients when the change arrives. World variants (UShadowGodsWorldVariantComponent) follow it.
	 */
	FShadowGodsWorldStateTagsChanged OnWorldStateTagsChanged;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|World")
	float EclipseTimerSeconds = 0.f;

	/** Chosen once per session by AShadowGodsGameMode (URL option, command line or start menu). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|World")
	EShadowGodsDifficulty Difficulty = EShadowGodsDifficulty::Normal;

	UFUNCTION(BlueprintPure, Category = "ShadowGods|World")
	FShadowGodsDifficultySettings GetDifficultySettings() const { return ShadowGodsDifficulty::GetSettings(Difficulty); }

	/** Server-only; no-ops on clients. */
	UFUNCTION(BlueprintCallable, Category = "ShadowGods|World")
	void SetWorldStateTag(FGameplayTag Tag, bool bActive);

	// --- Time of day ----------------------------------------------------------------------------

	/** Game hours since Day 1, 00:00. */
	double GetTotalGameHours() const;

	/** 0 <= hours < 24. */
	UFUNCTION(BlueprintPure, Category = "ShadowGods|Time")
	float GetTimeOfDayHours() const;

	/** Day 1 is the session's first day. */
	UFUNCTION(BlueprintPure, Category = "ShadowGods|Time")
	int32 GetDayNumber() const;

	/** The sun is down (before 06:30 or from 18:30). */
	UFUNCTION(BlueprintPure, Category = "ShadowGods|Time")
	bool IsNight() const;

	UFUNCTION(BlueprintPure, Category = "ShadowGods|Time")
	EShadowGodsDayPhase GetDayPhase() const;

	UFUNCTION(BlueprintPure, Category = "ShadowGods|Time")
	FText GetDayPhaseDisplayName() const;

	/** Real minutes per game day at the current speed (0 when the clock is stopped). */
	UFUNCTION(BlueprintPure, Category = "ShadowGods|Time")
	float GetDayLengthMinutes() const;

	const FShadowGodsClockAnchor& GetClock() const { return Clock; }

	/** Server-only: moves the clock to Hours (0-24) of the current day, keeping its speed. */
	void SetTimeOfDay(float Hours);
	/** Server-only: the clock runs Scale times its normal speed (0 stops it). */
	void SetTimeScale(float Scale);
	/** Server-only: one game day lasts Minutes real minutes at normal speed. */
	void SetDayLengthMinutes(float Minutes);

	// --- Weather --------------------------------------------------------------------------------

	/** The weather to name (the one being turned into, once the turn is half done). */
	UFUNCTION(BlueprintPure, Category = "ShadowGods|Weather")
	EShadowGodsWeather GetWeather() const;

	UFUNCTION(BlueprintPure, Category = "ShadowGods|Weather")
	FText GetWeatherDisplayName() const;

	/** Cloud coverage, fog, wetness, rain and lightning as the visuals should show them now. */
	UFUNCTION(BlueprintPure, Category = "ShadowGods|Weather")
	FShadowGodsWeatherBlend GetWeatherBlend() const;

	const FShadowGodsWeatherState& GetWeatherState() const { return WeatherState; }
	int32 GetWeatherSeed() const { return WeatherSeed; }
	bool IsWeatherHeld() const { return bWeatherHeld; }

	/** Server-only: turns the weather into Weather over BlendSeconds and holds it there. */
	void ForceWeather(EShadowGodsWeather Weather, float BlendSeconds);
	/** Server-only: lets the seeded schedule pick the weather again from the next slot on. */
	void ResumeWeatherSchedule();
	/** Server-only: restarts the schedule with a new seed (the current weather turns into its first slot). */
	void SetWeatherSeed(int32 Seed);

	/**
	 * Runs a time or weather console command (SetTime, TimeScale, DayMinutes, Weather, WeatherSeed)
	 * on World's authoritative game state. OutMessage is the new clock and weather, or the usage.
	 */
	static bool ExecuteWorldCommand(UWorld* World, const FString& Command, const FString& Argument, FString& OutMessage);

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** Server: reads the command-line overrides and starts the clock and the weather schedule. */
	void StartClockAndWeather();
	/** Server: moves the weather schedule on when the current slot is over. */
	void UpdateWeatherSchedule();
	/** Server: begins the turn into Weather. */
	void BeginWeatherTurn(EShadowGodsWeather Weather, float BlendSeconds);
	void ReanchorClock(double TotalHours, float HoursPerSecond);
	float NormalHoursPerSecond() const;

	UPROPERTY(ReplicatedUsing = OnRep_Clock)
	FShadowGodsClockAnchor Clock;

	UPROPERTY(ReplicatedUsing = OnRep_WeatherState)
	FShadowGodsWeatherState WeatherState;

	UFUNCTION()
	void OnRep_WorldStateTags();

	/** Clients log what the server sent (the anchor only changes when the time or speed is set). */
	UFUNCTION()
	void OnRep_Clock();
	UFUNCTION()
	void OnRep_WeatherState();

	// Server-side schedule.
	float DayLengthMinutes = ShadowGodsWorldClock::DefaultDayMinutes;
	float TimeScale = 1.f;
	int32 WeatherSeed = 0;
	int32 WeatherSlot = 0;
	double NextWeatherChangeHours = 0.0;
	bool bWeatherHeld = false;
	bool bClockStarted = false;
	FTimerHandle WeatherTimer;
};
