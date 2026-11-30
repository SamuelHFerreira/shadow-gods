#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/ShadowGodsTestWorld.h"
#include "Core/ShadowGodsGameState.h"
#include "World/ShadowGodsWorldClock.h"

// The time of day and the weather: the clock's maths, the sun and moon, the seeded schedule, the
// blends and the HUD's clock string (World/ShadowGodsWorldClock.h, AShadowGodsGameState).

namespace ShadowGodsWorldClockTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsClockMathTest, "ShadowGods.World.ClockMathAndDayRollover", ShadowGodsWorldClockTests::Flags)
bool FShadowGodsClockMathTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsWorldClock;
	TestEqual(TEXT("08:00 on Day 1"), HourOfDay(8.0), 8.f);
	TestEqual(TEXT("Day 1 at 08:00"), DayNumber(8.0), 1);
	TestEqual(TEXT("A minute before midnight is still Day 1"), DayNumber(24.0 - 1.0 / 60.0), 1);
	TestEqual(TEXT("Midnight starts Day 2"), DayNumber(24.0), 2);
	TestEqual(TEXT("Midnight is 00:00"), HourOfDay(24.0), 0.f);
	TestEqual(TEXT("49.5 hours in is Day 3"), DayNumber(49.5), 3);
	TestTrue(TEXT("49.5 hours in is 01:30"), FMath::IsNearlyEqual(HourOfDay(49.5), 1.5f, 1e-4f));

	// The default day lasts 48 real minutes: 16 game hours after 08:00 on Day 1 is Day 2, 00:00.
	FShadowGodsClockAnchor Anchor;
	Anchor.ServerSeconds = 100.0;
	Anchor.TotalHours = DefaultStartHour;
	Anchor.HoursPerSecond = 24.f / (DefaultDayMinutes * 60.f);
	TestTrue(TEXT("A game day is 48 real minutes"), FMath::IsNearlyEqual(Anchor.TotalHoursAt(100.0 + DefaultDayMinutes * 60.0) - Anchor.TotalHours, 24.0, 1e-3));
	const double Midnight = Anchor.TotalHoursAt(100.0 + DefaultDayMinutes * 60.0 * 16.0 / 24.0);
	TestEqual(TEXT("Rolls over to Day 2"), DayNumber(Midnight + 1e-6), 2);
	TestTrue(TEXT("...at midnight"), HourOfDay(Midnight + 1e-6) < 0.01f);
	Anchor.HoursPerSecond = 0.f;
	TestEqual(TEXT("A stopped clock stays put"), Anchor.TotalHoursAt(5000.0), Anchor.TotalHours);

	// The server's game state: Day 1, 08:00, a 48-minute day; set the time, the speed, the day length.
	FShadowGodsTestWorld TestWorld;
	AShadowGodsGameState* GameState = TestWorld.World->GetGameState<AShadowGodsGameState>();
	if (!TestNotNull(TEXT("Game state"), GameState))
	{
		return false;
	}
	TestEqual(TEXT("Sessions start on Day 1"), GameState->GetDayNumber(), 1);
	TestTrue(TEXT("...at 08:00"), FMath::IsNearlyEqual(GameState->GetTimeOfDayHours(), 8.f, 0.01f));
	TestTrue(TEXT("...in the morning"), GameState->GetDayPhase() == EShadowGodsDayPhase::Morning && !GameState->IsNight());
	TestTrue(TEXT("A day lasts 48 minutes"), FMath::IsNearlyEqual(GameState->GetDayLengthMinutes(), 48.f, 0.01f));
	GameState->SetTimeOfDay(21.5f);
	TestTrue(TEXT("SetTimeOfDay moves the clock"), FMath::IsNearlyEqual(GameState->GetTimeOfDayHours(), 21.5f, 0.01f));
	TestEqual(TEXT("...within the same day"), GameState->GetDayNumber(), 1);
	TestTrue(TEXT("21:30 is night"), GameState->IsNight() && GameState->GetDayPhase() == EShadowGodsDayPhase::Night);
	GameState->SetTimeScale(0.f);
	TestEqual(TEXT("Time scale 0 stops the clock"), GameState->GetDayLengthMinutes(), 0.f);
	GameState->SetTimeScale(2.f);
	TestTrue(TEXT("Time scale 2 halves the day"), FMath::IsNearlyEqual(GameState->GetDayLengthMinutes(), 24.f, 0.01f));
	GameState->SetDayLengthMinutes(60.f);
	TestTrue(TEXT("Day length under a time scale"), FMath::IsNearlyEqual(GameState->GetDayLengthMinutes(), 30.f, 0.01f));
	TestTrue(TEXT("...keeps the time"), FMath::IsNearlyEqual(GameState->GetTimeOfDayHours(), 21.5f, 0.01f));

	// The console commands go through the same calls.
	FString Message;
	TestTrue(TEXT("sg.SetTime 06:15"), AShadowGodsGameState::ExecuteWorldCommand(TestWorld.World, TEXT("SetTime"), TEXT("06:15"), Message));
	TestTrue(TEXT("...sets 06:15"), FMath::IsNearlyEqual(GameState->GetTimeOfDayHours(), 6.25f, 0.01f));
	TestFalse(TEXT("sg.SetTime rejects 25:00"), AShadowGodsGameState::ExecuteWorldCommand(TestWorld.World, TEXT("SetTime"), TEXT("25:00"), Message));
	TestTrue(TEXT("sg.Weather Fog 0"), AShadowGodsGameState::ExecuteWorldCommand(TestWorld.World, TEXT("Weather"), TEXT("Fog 0"), Message));
	TestTrue(TEXT("...holds the fog"), GameState->GetWeather() == EShadowGodsWeather::Fog && GameState->IsWeatherHeld());
	TestTrue(TEXT("sg.Weather auto"), AShadowGodsGameState::ExecuteWorldCommand(TestWorld.World, TEXT("Weather"), TEXT("auto"), Message));
	TestFalse(TEXT("...resumes the schedule"), GameState->IsWeatherHeld());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsDayPhaseTest, "ShadowGods.World.DayPhaseBoundaries", ShadowGodsWorldClockTests::Flags)
bool FShadowGodsDayPhaseTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsWorldClock;
	struct FCase { float Hour; EShadowGodsDayPhase Phase; };
	const FCase Cases[] = {
		{ 0.f, EShadowGodsDayPhase::Night }, { 5.49f, EShadowGodsDayPhase::Night }, { 5.5f, EShadowGodsDayPhase::Dawn },
		{ 7.49f, EShadowGodsDayPhase::Dawn }, { 7.5f, EShadowGodsDayPhase::Morning }, { 11.49f, EShadowGodsDayPhase::Morning },
		{ 11.5f, EShadowGodsDayPhase::Noon }, { 13.49f, EShadowGodsDayPhase::Noon }, { 13.5f, EShadowGodsDayPhase::Afternoon },
		{ 17.49f, EShadowGodsDayPhase::Afternoon }, { 17.5f, EShadowGodsDayPhase::Dusk }, { 19.49f, EShadowGodsDayPhase::Dusk },
		{ 19.5f, EShadowGodsDayPhase::Night }, { 23.99f, EShadowGodsDayPhase::Night },
	};
	for (const FCase& Case : Cases)
	{
		TestTrue(FString::Printf(TEXT("%.2f h is %s"), Case.Hour, *PhaseDisplayName(Case.Phase).ToString()), PhaseAt(Case.Hour) == Case.Phase);
	}
	// Night is when the sun is down.
	TestTrue(TEXT("06:29 is night"), IsNightAt(6.49f));
	TestFalse(TEXT("06:30 is day"), IsNightAt(6.5f));
	TestFalse(TEXT("18:29 is day"), IsNightAt(18.49f));
	TestTrue(TEXT("18:30 is night"), IsNightAt(18.5f));

	TSet<FString> Names;
	for (int32 Phase = 0; Phase <= static_cast<int32>(EShadowGodsDayPhase::Night); ++Phase)
	{
		Names.Add(PhaseDisplayName(static_cast<EShadowGodsDayPhase>(Phase)).ToString());
	}
	TestEqual(TEXT("Six distinct phase names"), Names.Num(), 6);
	TestEqual(TEXT("Dusk's name"), PhaseDisplayName(EShadowGodsDayPhase::Dusk).ToString(), FString(TEXT("Dusk")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsSunPathTest, "ShadowGods.World.SunAndMoonPaths", ShadowGodsWorldClockTests::Flags)
bool FShadowGodsSunPathTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsWorldClock;
	const float Noon = ElevationDegrees(SunDirection(SolarNoonHour));
	TestTrue(FString::Printf(TEXT("The sun is up at noon (%.1f deg)"), Noon), Noon > 0.f);
	TestTrue(FString::Printf(TEXT("...about 38 degrees high (%.1f)"), Noon), FMath::IsNearlyEqual(Noon, 38.f, 1.f));
	TestTrue(TEXT("The sun is down at midnight"), ElevationDegrees(SunDirection(0.f)) < 0.f);
	TestTrue(TEXT("The sun rises at about 06:30"), ElevationDegrees(SunDirection(6.3f)) < 0.f && ElevationDegrees(SunDirection(6.7f)) > 0.f);
	TestTrue(TEXT("The sun sets at about 18:30"), ElevationDegrees(SunDirection(18.3f)) > 0.f && ElevationDegrees(SunDirection(18.7f)) < 0.f);
	// +X is north and +Y east: east at sunrise, south at noon, west at sunset.
	TestTrue(TEXT("It rises in the east"), SunDirection(SunriseHour).Y > 0.95f);
	const FVector AtNoon = SunDirection(SolarNoonHour);
	TestTrue(TEXT("It stands in the south at noon"), AtNoon.X < 0.f && FMath::Abs(AtNoon.Y) < 0.01f);
	TestTrue(TEXT("It sets in the west"), SunDirection(SunsetHour).Y < -0.95f);
	TestTrue(TEXT("Morning sun is south-east"), SunDirection(9.f).Y > 0.f && SunDirection(9.f).X < 0.f);
	// The moon rides high at night and is down at noon.
	TestTrue(TEXT("The moon is high after midnight"), ElevationDegrees(MoonDirection(MoonTransitHour)) > 40.f);
	TestTrue(TEXT("The moon is up all night"), ElevationDegrees(MoonDirection(20.f)) > 5.f && ElevationDegrees(MoonDirection(5.f)) > 5.f);
	TestTrue(TEXT("The moon is down at noon"), ElevationDegrees(MoonDirection(12.5f)) < 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsWeatherScheduleTest, "ShadowGods.World.WeatherScheduleIsSeeded", ShadowGodsWorldClockTests::Flags)
bool FShadowGodsWeatherScheduleTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsWeatherSchedule;
	auto Sequence = [](int32 Seed)
	{
		TArray<EShadowGodsWeather> Out;
		EShadowGodsWeather Previous = EShadowGodsWeather::Clear;
		float Hour = 8.f;
		for (int32 Slot = 0; Slot < 60; ++Slot)
		{
			Previous = PickWeather(Seed, Slot, Previous, Hour);
			Out.Add(Previous);
			Hour = FMath::Fmod(Hour + SlotHours(Seed, Slot), 24.f);
		}
		return Out;
	};
	TestTrue(TEXT("The same seed gives the same weather"), Sequence(7) == Sequence(7));
	TestTrue(TEXT("Different seeds give different weather"), Sequence(7) != Sequence(8));

	int32 Counts[6] = {};
	int32 FogAtDawn = 0;
	int32 FogInTheAfternoon = 0;
	for (int32 Seed = 1; Seed <= 40; ++Seed)
	{
		TestTrue(TEXT("The first slot is clear or cloudy"), PickWeather(Seed, 0, EShadowGodsWeather::Clear, 8.f) <= EShadowGodsWeather::Cloudy);
		for (int32 Slot = 1; Slot <= 100; ++Slot)
		{
			const float Hours = SlotHours(Seed, Slot);
			const float Blend = BlendSeconds(Seed, Slot);
			if (Hours < 2.f || Hours > 5.f || Blend < 60.f || Blend > 120.f)
			{
				AddError(FString::Printf(TEXT("Slot %d of seed %d lasts %.2f h with a %.1f s blend"), Slot, Seed, Hours, Blend));
			}
			++Counts[static_cast<int32>(PickWeather(Seed, Slot, EShadowGodsWeather::Cloudy, 13.f))];
			FogAtDawn += PickWeather(Seed, Slot, EShadowGodsWeather::Clear, 6.f) == EShadowGodsWeather::Fog ? 1 : 0;
			FogInTheAfternoon += PickWeather(Seed, Slot, EShadowGodsWeather::Clear, 15.f) == EShadowGodsWeather::Fog ? 1 : 0;
		}
	}
	for (int32 Index = 0; Index < 6; ++Index)
	{
		TestTrue(FString::Printf(TEXT("%s happens"), *ShadowGodsWorldClock::WeatherDisplayName(static_cast<EShadowGodsWeather>(Index)).ToString()), Counts[Index] > 0);
	}
	TestTrue(FString::Printf(TEXT("Storms (%d) are rarer than clear skies (%d)"), Counts[5], Counts[0]), Counts[5] * 4 < Counts[0]);
	TestTrue(FString::Printf(TEXT("Rain (%d) is rarer than clear skies (%d)"), Counts[4], Counts[0]), Counts[4] < Counts[0]);
	TestTrue(FString::Printf(TEXT("Fog is likelier at dawn (%d) than in the afternoon (%d)"), FogAtDawn, FogInTheAfternoon), FogAtDawn > FogInTheAfternoon * 3);

	// Lightning: the same strikes for the same seed, about one every ten seconds in a full storm, none without one.
	int32 Strikes = 0;
	for (int64 Window = 0; Window < 40000; ++Window)
	{
		const bool bStrike = IsStrikeWindow(3, Window, 1.f);
		Strikes += bStrike ? 1 : 0;
		if (bStrike != IsStrikeWindow(3, Window, 1.f) || IsStrikeWindow(3, Window, 0.f))
		{
			AddError(TEXT("Lightning is not deterministic, or strikes without a storm"));
			break;
		}
	}
	TestTrue(FString::Printf(TEXT("A storm strikes about every ten seconds (%d strikes in 10000 s)"), Strikes), Strikes > 600 && Strikes < 1600);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsWeatherBlendTest, "ShadowGods.World.WeatherBlendsReachTheirTargets", ShadowGodsWorldClockTests::Flags)
bool FShadowGodsWeatherBlendTest::RunTest(const FString& Parameters)
{
	FShadowGodsWeatherState State;
	State.From = EShadowGodsWeather::Clear;
	State.To = EShadowGodsWeather::Rain;
	State.BlendStartServerSeconds = 100.0;
	State.BlendSeconds = 90.f;
	const FShadowGodsWeatherBlend Clear = FShadowGodsWeatherBlend::For(EShadowGodsWeather::Clear);
	const FShadowGodsWeatherBlend Rain = FShadowGodsWeatherBlend::For(EShadowGodsWeather::Rain);

	TestEqual(TEXT("Starts at the old weather"), State.BlendAt(100.0).CloudCoverage, Clear.CloudCoverage);
	TestEqual(TEXT("...dry"), State.BlendAt(100.0).RainIntensity, 0.f);
	const FShadowGodsWeatherBlend Half = State.BlendAt(145.0);
	TestTrue(TEXT("Halfway is in between"), Half.RainIntensity > 0.1f && Half.RainIntensity < Rain.RainIntensity - 0.1f);
	TestTrue(TEXT("...and keeps rising"), State.BlendAt(160.0).Wetness > Half.Wetness);
	for (const double Seconds : { 190.0, 500.0 })
	{
		const FShadowGodsWeatherBlend End = State.BlendAt(Seconds);
		TestEqual(TEXT("Reaches the rain's clouds"), End.CloudCoverage, Rain.CloudCoverage);
		TestEqual(TEXT("...its fog"), End.FogDensity, Rain.FogDensity);
		TestEqual(TEXT("...its wetness"), End.Wetness, Rain.Wetness);
		TestEqual(TEXT("...its rain"), End.RainIntensity, Rain.RainIntensity);
	}
	TestTrue(TEXT("Named as the old weather early on"), State.DominantAt(130.0) == EShadowGodsWeather::Clear);
	TestTrue(TEXT("...and as the new one past halfway"), State.DominantAt(150.0) == EShadowGodsWeather::Rain);
	State.BlendSeconds = 0.f;
	TestEqual(TEXT("A zero-length blend switches at once"), State.BlendAt(100.0).RainIntensity, Rain.RainIntensity);

	// Only storms bring lightning; only rain and storms soak the ground.
	TestEqual(TEXT("Storms strike"), FShadowGodsWeatherBlend::For(EShadowGodsWeather::Storm).Lightning, 1.f);
	TestEqual(TEXT("Rain doesn't"), Rain.Lightning, 0.f);
	TestTrue(TEXT("Fog is the foggiest"), FShadowGodsWeatherBlend::For(EShadowGodsWeather::Fog).FogDensity >= 1.f);

	// On the server's game state.
	FShadowGodsTestWorld TestWorld;
	AShadowGodsGameState* GameState = TestWorld.World->GetGameState<AShadowGodsGameState>();
	if (!TestNotNull(TEXT("Game state"), GameState))
	{
		return false;
	}
	GameState->ForceWeather(EShadowGodsWeather::Storm, 0.f);
	TestTrue(TEXT("Forced weather holds"), GameState->GetWeather() == EShadowGodsWeather::Storm && GameState->IsWeatherHeld());
	TestEqual(TEXT("...with its look"), GameState->GetWeatherBlend().Lightning, 1.f);
	TestEqual(TEXT("...and its name"), GameState->GetWeatherDisplayName().ToString(), FString(TEXT("Storm")));
	GameState->ForceWeather(EShadowGodsWeather::Clear, 60.f);
	TestTrue(TEXT("A forced turn starts from the current weather"), GameState->GetWeatherState().From == EShadowGodsWeather::Storm && GameState->GetWeatherState().To == EShadowGodsWeather::Clear);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsClockStringTest, "ShadowGods.World.HUDClockString", ShadowGodsWorldClockTests::Flags)
bool FShadowGodsClockStringTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsWorldClock;
	TestEqual(TEXT("Day 1, 08:00"), FormatClock(1, 8.f), FString(TEXT("Day 1 · 08:00")));
	TestEqual(TEXT("Day 12, 21:30"), FormatClock(12, 21.5f), FString(TEXT("Day 12 · 21:30")));
	TestEqual(TEXT("Midnight"), FormatClock(2, 0.f), FString(TEXT("Day 2 · 00:00")));
	TestEqual(TEXT("Never 24:00"), FormatClock(3, 23.99999f), FString(TEXT("Day 3 · 23:59")));
	TestEqual(TEXT("Minutes round down"), FormatClock(1, 6.f + 59.9f / 60.f), FString(TEXT("Day 1 · 06:59")));

	float Hours = 0.f;
	TestTrue(TEXT("Parses 21:30"), ParseClockTime(TEXT("21:30"), Hours) && FMath::IsNearlyEqual(Hours, 21.5f));
	TestTrue(TEXT("Parses 6:05"), ParseClockTime(TEXT("6:05"), Hours) && FMath::IsNearlyEqual(Hours, 6.f + 5.f / 60.f));
	TestTrue(TEXT("Parses decimal hours"), ParseClockTime(TEXT("21.5"), Hours) && FMath::IsNearlyEqual(Hours, 21.5f));
	TestFalse(TEXT("Rejects 25:00"), ParseClockTime(TEXT("25:00"), Hours));
	TestFalse(TEXT("Rejects 12:60"), ParseClockTime(TEXT("12:60"), Hours));
	TestFalse(TEXT("Rejects 24"), ParseClockTime(TEXT("24"), Hours));
	TestFalse(TEXT("Rejects words"), ParseClockTime(TEXT("noon"), Hours));

	EShadowGodsWeather Weather = EShadowGodsWeather::Clear;
	TestTrue(TEXT("Parses storm in any case"), ParseWeather(TEXT("sToRm"), Weather) && Weather == EShadowGodsWeather::Storm);
	TestFalse(TEXT("Rejects snow"), ParseWeather(TEXT("Snow"), Weather));
	return true;
}

#endif
