#include "World/ShadowGodsWorldClock.h"
#include "Math/RandomStream.h"

#define LOCTEXT_NAMESPACE "ShadowGodsWorldClock"

// --- Weather looks ------------------------------------------------------------------------------

FShadowGodsWeatherBlend FShadowGodsWeatherBlend::For(EShadowGodsWeather Weather)
{
	FShadowGodsWeatherBlend Blend;
	switch (Weather)
	{
	case EShadowGodsWeather::Clear:
		Blend.CloudCoverage = 0.12f;
		Blend.CloudDensity = 0.1f;
		break;
	case EShadowGodsWeather::Cloudy:
		Blend.CloudCoverage = 0.45f;
		Blend.CloudDensity = 0.3f;
		Blend.FogDensity = 0.05f;
		break;
	case EShadowGodsWeather::Overcast:
		Blend.CloudCoverage = 0.95f;
		Blend.CloudDensity = 0.6f;
		Blend.FogDensity = 0.2f;
		break;
	case EShadowGodsWeather::Fog:
		Blend.CloudCoverage = 0.3f;
		Blend.CloudDensity = 0.2f;
		Blend.FogDensity = 1.f;
		Blend.Wetness = 0.15f;
		break;
	case EShadowGodsWeather::Rain:
		Blend.CloudCoverage = 1.f;
		Blend.CloudDensity = 0.8f;
		Blend.FogDensity = 0.4f;
		Blend.Wetness = 1.f;
		Blend.RainIntensity = 0.65f;
		break;
	case EShadowGodsWeather::Storm:
		Blend.CloudCoverage = 1.f;
		Blend.CloudDensity = 1.f;
		Blend.FogDensity = 0.35f;
		Blend.Wetness = 1.f;
		Blend.RainIntensity = 1.f;
		Blend.Lightning = 1.f;
		break;
	}
	return Blend;
}

FShadowGodsWeatherBlend FShadowGodsWeatherBlend::Lerp(const FShadowGodsWeatherBlend& A, const FShadowGodsWeatherBlend& B, float Alpha)
{
	FShadowGodsWeatherBlend Out;
	Out.CloudCoverage = FMath::Lerp(A.CloudCoverage, B.CloudCoverage, Alpha);
	Out.CloudDensity = FMath::Lerp(A.CloudDensity, B.CloudDensity, Alpha);
	Out.FogDensity = FMath::Lerp(A.FogDensity, B.FogDensity, Alpha);
	Out.Wetness = FMath::Lerp(A.Wetness, B.Wetness, Alpha);
	Out.RainIntensity = FMath::Lerp(A.RainIntensity, B.RainIntensity, Alpha);
	Out.Lightning = FMath::Lerp(A.Lightning, B.Lightning, Alpha);
	return Out;
}

float FShadowGodsWeatherState::AlphaAt(double ServerSecondsNow) const
{
	if (BlendSeconds <= 0.f || From == To)
	{
		return 1.f;
	}
	const float Linear = FMath::Clamp(static_cast<float>((ServerSecondsNow - BlendStartServerSeconds) / BlendSeconds), 0.f, 1.f);
	return FMath::SmoothStep(0.f, 1.f, Linear);
}

FShadowGodsWeatherBlend FShadowGodsWeatherState::BlendAt(double ServerSecondsNow) const
{
	return FShadowGodsWeatherBlend::Lerp(FShadowGodsWeatherBlend::For(From), FShadowGodsWeatherBlend::For(To), AlphaAt(ServerSecondsNow));
}

EShadowGodsWeather FShadowGodsWeatherState::DominantAt(double ServerSecondsNow) const
{
	return AlphaAt(ServerSecondsNow) >= 0.5f ? To : From;
}

// --- The clock ----------------------------------------------------------------------------------

namespace ShadowGodsWorldClock
{
	float HourOfDay(double TotalHours)
	{
		const double Hour = FMath::Fmod(TotalHours, 24.0);
		return static_cast<float>(Hour < 0.0 ? Hour + 24.0 : Hour);
	}

	int32 DayNumber(double TotalHours)
	{
		return FMath::FloorToInt32(TotalHours / 24.0) + 1;
	}

	EShadowGodsDayPhase PhaseAt(float Hour)
	{
		if (Hour < 5.5f || Hour >= 19.5f)
		{
			return EShadowGodsDayPhase::Night;
		}
		if (Hour < 7.5f)
		{
			return EShadowGodsDayPhase::Dawn;
		}
		if (Hour < 11.5f)
		{
			return EShadowGodsDayPhase::Morning;
		}
		if (Hour < 13.5f)
		{
			return EShadowGodsDayPhase::Noon;
		}
		if (Hour < 17.5f)
		{
			return EShadowGodsDayPhase::Afternoon;
		}
		return EShadowGodsDayPhase::Dusk;
	}

	bool IsNightAt(float Hour)
	{
		return Hour < SunriseHour || Hour >= SunsetHour;
	}

	FText PhaseDisplayName(EShadowGodsDayPhase Phase)
	{
		switch (Phase)
		{
		case EShadowGodsDayPhase::Dawn: return LOCTEXT("Dawn", "Dawn");
		case EShadowGodsDayPhase::Morning: return LOCTEXT("Morning", "Morning");
		case EShadowGodsDayPhase::Noon: return LOCTEXT("Noon", "Noon");
		case EShadowGodsDayPhase::Afternoon: return LOCTEXT("Afternoon", "Afternoon");
		case EShadowGodsDayPhase::Dusk: return LOCTEXT("Dusk", "Dusk");
		default: return LOCTEXT("Night", "Night");
		}
	}

	FText WeatherDisplayName(EShadowGodsWeather Weather)
	{
		switch (Weather)
		{
		case EShadowGodsWeather::Cloudy: return LOCTEXT("Cloudy", "Cloudy");
		case EShadowGodsWeather::Overcast: return LOCTEXT("Overcast", "Overcast");
		case EShadowGodsWeather::Fog: return LOCTEXT("Fog", "Fog");
		case EShadowGodsWeather::Rain: return LOCTEXT("Rain", "Rain");
		case EShadowGodsWeather::Storm: return LOCTEXT("Storm", "Storm");
		default: return LOCTEXT("Clear", "Clear");
		}
	}

	bool ParseWeather(const FString& Text, EShadowGodsWeather& OutWeather)
	{
		static const TPair<const TCHAR*, EShadowGodsWeather> Names[] = {
			{ TEXT("Clear"), EShadowGodsWeather::Clear },
			{ TEXT("Cloudy"), EShadowGodsWeather::Cloudy },
			{ TEXT("Overcast"), EShadowGodsWeather::Overcast },
			{ TEXT("Fog"), EShadowGodsWeather::Fog },
			{ TEXT("Rain"), EShadowGodsWeather::Rain },
			{ TEXT("Storm"), EShadowGodsWeather::Storm },
		};
		const FString Trimmed = Text.TrimStartAndEnd();
		for (const TPair<const TCHAR*, EShadowGodsWeather>& Name : Names)
		{
			if (Trimmed.Equals(Name.Key, ESearchCase::IgnoreCase))
			{
				OutWeather = Name.Value;
				return true;
			}
		}
		return false;
	}

	bool ParseClockTime(const FString& Text, float& OutHours)
	{
		const FString Trimmed = Text.TrimStartAndEnd();
		FString HoursText, MinutesText;
		float Hours = 0.f;
		if (Trimmed.Split(TEXT(":"), &HoursText, &MinutesText))
		{
			if (!HoursText.IsNumeric() || !MinutesText.IsNumeric() || HoursText.Contains(TEXT(".")) || MinutesText.Contains(TEXT(".")))
			{
				return false;
			}
			const int32 H = FCString::Atoi(*HoursText);
			const int32 M = FCString::Atoi(*MinutesText);
			if (H < 0 || H > 23 || M < 0 || M > 59)
			{
				return false;
			}
			Hours = H + M / 60.f;
		}
		else
		{
			if (Trimmed.IsEmpty() || !Trimmed.IsNumeric())
			{
				return false;
			}
			Hours = FCString::Atof(*Trimmed);
		}
		if (Hours < 0.f || Hours >= 24.f)
		{
			return false;
		}
		OutHours = Hours;
		return true;
	}

	FString FormatClock(int32 Day, float Hour)
	{
		// Whole minutes, rounded down (23:59.9 must not read 24:00).
		const int32 Minutes = FMath::Clamp(FMath::FloorToInt32(HourOfDay(Hour) * 60.f + 1e-3f), 0, 24 * 60 - 1);
		return FString::Printf(TEXT("Day %d · %02d:%02d"), Day, Minutes / 60, Minutes % 60);
	}

	namespace
	{
		/**
		 * Direction to a body of declination Declination at hour angle HourAngle (both degrees) seen from
		 * LatitudeDegrees north: local east/north/up mapped to the slice's +Y/+X/+Z.
		 */
		FVector HorizonDirection(float HourAngleDegrees, float DeclinationDegrees)
		{
			const double H = FMath::DegreesToRadians(static_cast<double>(HourAngleDegrees));
			const double D = FMath::DegreesToRadians(static_cast<double>(DeclinationDegrees));
			const double Phi = FMath::DegreesToRadians(static_cast<double>(LatitudeDegrees));
			const double Up = FMath::Sin(Phi) * FMath::Sin(D) + FMath::Cos(Phi) * FMath::Cos(D) * FMath::Cos(H);
			const double East = -FMath::Cos(D) * FMath::Sin(H);
			const double North = FMath::Cos(Phi) * FMath::Sin(D) - FMath::Sin(Phi) * FMath::Cos(D) * FMath::Cos(H);
			return FVector(North, East, Up).GetSafeNormal();
		}
	}

	FVector SunDirection(float Hour)
	{
		// 15 degrees of hour angle per hour, zero at solar noon; an equinox sun (declination 0).
		return HorizonDirection((HourOfDay(Hour) - SolarNoonHour) * 15.f, 0.f);
	}

	FVector MoonDirection(float Hour)
	{
		float FromTransit = HourOfDay(Hour) - MoonTransitHour;
		if (FromTransit > 12.f)
		{
			FromTransit -= 24.f;
		}
		return HorizonDirection(FromTransit * 15.f, MoonDeclinationDegrees);
	}

	float ElevationDegrees(const FVector& Direction)
	{
		return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(Direction.GetSafeNormal().Z), -1.f, 1.f)));
	}
}

// --- The weather schedule -----------------------------------------------------------------------

namespace ShadowGodsWeatherSchedule
{
	namespace
	{
		FRandomStream SlotStream(int32 Seed, int32 SlotIndex, uint32 Salt)
		{
			return FRandomStream(static_cast<int32>(HashCombine(HashCombine(GetTypeHash(Seed), GetTypeHash(SlotIndex)), Salt)));
		}
	}

	EShadowGodsWeather PickWeather(int32 Seed, int32 SlotIndex, EShadowGodsWeather Previous, float HourOfDay)
	{
		FRandomStream Random = SlotStream(Seed, SlotIndex, 0x5EA7u);
		if (SlotIndex == 0)
		{
			return Random.FRand() < 0.5f ? EShadowGodsWeather::Clear : EShadowGodsWeather::Cloudy;
		}

		const float Hour = ShadowGodsWorldClock::HourOfDay(HourOfDay);
		// Fog gathers in the small hours and burns off by midday.
		const bool bDawn = Hour >= 3.5f && Hour < 9.f;
		const bool bAfternoon = Hour >= 12.f && Hour < 18.f;
		const bool bWet = Previous == EShadowGodsWeather::Overcast || Previous == EShadowGodsWeather::Rain || Previous == EShadowGodsWeather::Storm;

		float Weights[6];
		Weights[static_cast<int32>(EShadowGodsWeather::Clear)] = 30.f;
		Weights[static_cast<int32>(EShadowGodsWeather::Cloudy)] = 28.f;
		Weights[static_cast<int32>(EShadowGodsWeather::Overcast)] = 15.f;
		Weights[static_cast<int32>(EShadowGodsWeather::Fog)] = bDawn ? 30.f : (bAfternoon ? 2.f : 6.f);
		Weights[static_cast<int32>(EShadowGodsWeather::Rain)] = bWet ? 14.f : 7.f;
		Weights[static_cast<int32>(EShadowGodsWeather::Storm)] = bWet ? 7.f : 1.5f;
		// The same weather again is less likely: the sky keeps changing.
		Weights[static_cast<int32>(Previous)] *= 0.5f;

		float Total = 0.f;
		for (const float Weight : Weights)
		{
			Total += Weight;
		}
		float Roll = Random.FRand() * Total;
		for (int32 Index = 0; Index < 6; ++Index)
		{
			Roll -= Weights[Index];
			if (Roll < 0.f)
			{
				return static_cast<EShadowGodsWeather>(Index);
			}
		}
		return EShadowGodsWeather::Clear;
	}

	float SlotHours(int32 Seed, int32 SlotIndex)
	{
		return SlotStream(Seed, SlotIndex, 0x5107u).FRandRange(2.f, 5.f);
	}

	float BlendSeconds(int32 Seed, int32 SlotIndex)
	{
		return SlotStream(Seed, SlotIndex, 0xB1E2u).FRandRange(60.f, 120.f);
	}

	bool IsStrikeWindow(int32 Seed, int64 Window, float Lightning)
	{
		if (Lightning <= 0.f)
		{
			return false;
		}
		const uint32 Hash = HashCombine(GetTypeHash(Seed), GetTypeHash(Window));
		const float Roll = static_cast<float>(Hash % 100000u) / 100000.f;
		// A full storm strikes about every 10 seconds (40 windows of a quarter second).
		return Roll < Lightning / 40.f;
	}
}

#undef LOCTEXT_NAMESPACE
