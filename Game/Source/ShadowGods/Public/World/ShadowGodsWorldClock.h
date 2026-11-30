#pragma once

#include "CoreMinimal.h"
#include "ShadowGodsWorldClock.generated.h"

/**
 * Time of day and weather for the Vale: the types AShadowGodsGameState replicates and the pure
 * maths behind them (the clock, day phases, the sun and moon, the seeded weather schedule). The
 * server owns the clock and the weather; every machine derives the same values from a few
 * replicated numbers and the synchronised server time, so nothing replicates per frame.
 * Visuals live in AShadowGodsSkyDirector. See Game/Docs/art-pipeline.md ("Lighting, sky and
 * weather") and Game/Docs/playing-and-testing.md (flags and console commands).
 */

UENUM(BlueprintType)
enum class EShadowGodsDayPhase : uint8
{
	Dawn,
	Morning,
	Noon,
	Afternoon,
	Dusk,
	Night,
};

UENUM(BlueprintType)
enum class EShadowGodsWeather : uint8
{
	Clear,
	Cloudy,
	Overcast,
	Fog,
	Rain,
	Storm,
};

/**
 * The replicated clock: the game time at one server time, and how fast it runs from there. It
 * changes only when the time, the speed or the day length is set.
 */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FShadowGodsClockAnchor
{
	GENERATED_BODY()

	/** Server world time (seconds) the anchor was taken at. */
	UPROPERTY()
	double ServerSeconds = 0.0;

	/** Game hours since Day 1, 00:00 at that moment (Day 1, 08:00 is 8). */
	UPROPERTY()
	double TotalHours = 8.0;

	/** Game hours per real second; 0 stops the clock. */
	UPROPERTY()
	float HoursPerSecond = 24.f / (48.f * 60.f);

	double TotalHoursAt(double ServerSecondsNow) const
	{
		return TotalHours + (ServerSecondsNow - ServerSeconds) * static_cast<double>(HoursPerSecond);
	}
};

/** The weather's look as numbers (each 0..1) that the sky, fog, rain and materials read. */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FShadowGodsWeatherBlend
{
	GENERATED_BODY()

	/** How much of the sky the clouds cover. */
	UPROPERTY(BlueprintReadOnly, Category = "ShadowGods|Weather")
	float CloudCoverage = 0.f;

	/** How thick and dark the clouds are (fair-weather puffs at 0, storm banks at 1). */
	UPROPERTY(BlueprintReadOnly, Category = "ShadowGods|Weather")
	float CloudDensity = 0.f;

	/** Ground fog and haze on top of the Vale's light background haze. */
	UPROPERTY(BlueprintReadOnly, Category = "ShadowGods|Weather")
	float FogDensity = 0.f;

	/** Wet surfaces: darker and glossier. */
	UPROPERTY(BlueprintReadOnly, Category = "ShadowGods|Weather")
	float Wetness = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "ShadowGods|Weather")
	float RainIntensity = 0.f;

	/** Storm activity: how often lightning strikes. */
	UPROPERTY(BlueprintReadOnly, Category = "ShadowGods|Weather")
	float Lightning = 0.f;

	static FShadowGodsWeatherBlend For(EShadowGodsWeather Weather);
	static FShadowGodsWeatherBlend Lerp(const FShadowGodsWeatherBlend& A, const FShadowGodsWeatherBlend& B, float Alpha);
};

/** The replicated weather: what it was, what it is turning into, and when the turn started. */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FShadowGodsWeatherState
{
	GENERATED_BODY()

	UPROPERTY()
	EShadowGodsWeather From = EShadowGodsWeather::Clear;

	UPROPERTY()
	EShadowGodsWeather To = EShadowGodsWeather::Clear;

	UPROPERTY()
	double BlendStartServerSeconds = 0.0;

	/** Real seconds the turn takes; 0 switches at once. */
	UPROPERTY()
	float BlendSeconds = 0.f;

	/** Seeds the storm's lightning, so every machine sees the same strikes. */
	UPROPERTY()
	int32 Seed = 0;

	/** 0 = all From, 1 = all To (smoothed). */
	float AlphaAt(double ServerSecondsNow) const;
	FShadowGodsWeatherBlend BlendAt(double ServerSecondsNow) const;
	/** The weather to name: To once the turn is half done. */
	EShadowGodsWeather DominantAt(double ServerSecondsNow) const;
};

namespace ShadowGodsWorldClock
{
	/** One game day lasts this many real minutes unless -SGDayMinutes says otherwise. */
	inline constexpr float DefaultDayMinutes = 48.f;
	/** Sessions start on Day 1 at 08:00 unless -SGTime says otherwise. */
	inline constexpr float DefaultStartHour = 8.f;

	/**
	 * The sun: an autumn equinox for the Vale (the day and night are even), rising due east at
	 * 06:30, standing 38 degrees high due south at 12:30 and setting due west at 18:30. The
	 * latitude is chosen so the equinox sun culminates at 38 degrees.
	 */
	inline constexpr float SunriseHour = 6.5f;
	inline constexpr float SolarNoonHour = 12.5f;
	inline constexpr float SunsetHour = 18.5f;
	inline constexpr float LatitudeDegrees = 52.f;
	/** The moon is near full, north of the celestial equator: it rides high in the southern sky all night. */
	inline constexpr float MoonDeclinationDegrees = 12.f;
	inline constexpr float MoonTransitHour = 0.5f;

	/** 0 <= hour < 24 of a total game time. */
	SHADOWGODS_API float HourOfDay(double TotalHours);
	/** Day 1 is the first day. */
	SHADOWGODS_API int32 DayNumber(double TotalHours);

	/**
	 * Night 19:30-05:30, Dawn 05:30-07:30, Morning 07:30-11:30, Noon 11:30-13:30,
	 * Afternoon 13:30-17:30, Dusk 17:30-19:30 (dawn and dusk straddle sunrise and sunset).
	 */
	SHADOWGODS_API EShadowGodsDayPhase PhaseAt(float Hour);
	/** Night means the sun is down: before sunrise or after sunset. */
	SHADOWGODS_API bool IsNightAt(float Hour);
	SHADOWGODS_API FText PhaseDisplayName(EShadowGodsDayPhase Phase);
	SHADOWGODS_API FText WeatherDisplayName(EShadowGodsWeather Weather);
	/** Case-insensitive weather name (Clear, Cloudy, Overcast, Fog, Rain, Storm). */
	SHADOWGODS_API bool ParseWeather(const FString& Text, EShadowGodsWeather& OutWeather);
	/** "HH:MM" or decimal hours ("21.5"), 0 <= hours < 24. */
	SHADOWGODS_API bool ParseClockTime(const FString& Text, float& OutHours);
	/** The HUD's clock: "Day 3 · 21:30" (minutes rounded down). */
	SHADOWGODS_API FString FormatClock(int32 Day, float Hour);

	/** Unit vector from the ground towards the sun (world space: +X north, +Y east, +Z up). */
	SHADOWGODS_API FVector SunDirection(float Hour);
	/** Unit vector towards the moon. */
	SHADOWGODS_API FVector MoonDirection(float Hour);
	/** Degrees above the horizon of a direction. */
	SHADOWGODS_API float ElevationDegrees(const FVector& Direction);
}

namespace ShadowGodsWeatherSchedule
{
	/**
	 * The weather of schedule slot SlotIndex, deterministic for a seed. Weighted: clear and cloudy
	 * skies are commonest, fog is likelier around dawn and rare in the afternoon, rain and storms
	 * are rarer, and storms mostly grow out of overcast or rainy weather. Slot 0 (the session's
	 * first look at the Vale) is clear or cloudy.
	 */
	SHADOWGODS_API EShadowGodsWeather PickWeather(int32 Seed, int32 SlotIndex, EShadowGodsWeather Previous, float HourOfDay);
	/** How long slot SlotIndex lasts, in game hours (2 to 5). */
	SHADOWGODS_API float SlotHours(int32 Seed, int32 SlotIndex);
	/** How long the turn into slot SlotIndex takes, in real seconds (60 to 120). */
	SHADOWGODS_API float BlendSeconds(int32 Seed, int32 SlotIndex);
	/** True when a lightning strike begins in the quarter-second window Window (deterministic for a seed). */
	SHADOWGODS_API bool IsStrikeWindow(int32 Seed, int64 Window, float Lightning);
}
