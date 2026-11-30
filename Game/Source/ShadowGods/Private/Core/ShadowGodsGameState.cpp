#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsPlayerController.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "ShadowGods.h"

AShadowGodsGameState::AShadowGodsGameState()
{
	Clock.TotalHours = ShadowGodsWorldClock::DefaultStartHour;
	Clock.HoursPerSecond = NormalHoursPerSecond();
}

void AShadowGodsGameState::SetWorldStateTag(FGameplayTag Tag, bool bActive)
{
	if (!HasAuthority())
	{
		return;
	}

	if (bActive == WorldStateTags.HasTagExact(Tag))
	{
		return;
	}
	if (bActive)
	{
		WorldStateTags.AddTag(Tag);
	}
	else
	{
		WorldStateTags.RemoveTag(Tag);
	}
	OnWorldStateTagsChanged.Broadcast(WorldStateTags);
}

void AShadowGodsGameState::OnRep_WorldStateTags()
{
	OnWorldStateTagsChanged.Broadcast(WorldStateTags);
}

void AShadowGodsGameState::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		StartClockAndWeather();
	}
}

// --- Time of day --------------------------------------------------------------------------------

float AShadowGodsGameState::NormalHoursPerSecond() const
{
	return DayLengthMinutes > 0.f ? 24.f / (DayLengthMinutes * 60.f) : 0.f;
}

double AShadowGodsGameState::GetTotalGameHours() const
{
	return Clock.TotalHoursAt(GetServerWorldTimeSeconds());
}

float AShadowGodsGameState::GetTimeOfDayHours() const
{
	return ShadowGodsWorldClock::HourOfDay(GetTotalGameHours());
}

int32 AShadowGodsGameState::GetDayNumber() const
{
	return ShadowGodsWorldClock::DayNumber(GetTotalGameHours());
}

bool AShadowGodsGameState::IsNight() const
{
	return ShadowGodsWorldClock::IsNightAt(GetTimeOfDayHours());
}

EShadowGodsDayPhase AShadowGodsGameState::GetDayPhase() const
{
	return ShadowGodsWorldClock::PhaseAt(GetTimeOfDayHours());
}

FText AShadowGodsGameState::GetDayPhaseDisplayName() const
{
	return ShadowGodsWorldClock::PhaseDisplayName(GetDayPhase());
}

float AShadowGodsGameState::GetDayLengthMinutes() const
{
	return Clock.HoursPerSecond > 0.f ? 24.f / Clock.HoursPerSecond / 60.f : 0.f;
}

void AShadowGodsGameState::OnRep_Clock()
{
	UE_LOG(LogShadowGods, Display, TEXT("World clock (from the server): %s, a day lasts %.1f real minutes."),
		*ShadowGodsWorldClock::FormatClock(GetDayNumber(), GetTimeOfDayHours()), GetDayLengthMinutes());
}

void AShadowGodsGameState::OnRep_WeatherState()
{
	UE_LOG(LogShadowGods, Display, TEXT("Weather (from the server): turning %s over %.0f s."),
		*ShadowGodsWorldClock::WeatherDisplayName(WeatherState.To).ToString(), WeatherState.BlendSeconds);
}

void AShadowGodsGameState::ReanchorClock(double TotalHours, float HoursPerSecond)
{
	Clock.ServerSeconds = GetServerWorldTimeSeconds();
	Clock.TotalHours = TotalHours;
	Clock.HoursPerSecond = FMath::Max(HoursPerSecond, 0.f);
}

void AShadowGodsGameState::SetTimeOfDay(float Hours)
{
	if (!HasAuthority())
	{
		return;
	}
	const double Now = GetTotalGameHours();
	const double DayStart = FMath::FloorToDouble(Now / 24.0) * 24.0;
	ReanchorClock(DayStart + FMath::Clamp(static_cast<double>(Hours), 0.0, 24.0 - 1e-6), Clock.HoursPerSecond);
	// The schedule runs on game hours: its next change counts from the new time.
	NextWeatherChangeHours = Clock.TotalHours + ShadowGodsWeatherSchedule::SlotHours(WeatherSeed, WeatherSlot);
	UE_LOG(LogShadowGods, Display, TEXT("World clock: set to %s."), *ShadowGodsWorldClock::FormatClock(GetDayNumber(), GetTimeOfDayHours()));
}

void AShadowGodsGameState::SetTimeScale(float Scale)
{
	if (!HasAuthority())
	{
		return;
	}
	TimeScale = FMath::Max(Scale, 0.f);
	ReanchorClock(GetTotalGameHours(), NormalHoursPerSecond() * TimeScale);
	UE_LOG(LogShadowGods, Display, TEXT("World clock: speed x%.2f (a day lasts %.1f real minutes)."), TimeScale, GetDayLengthMinutes());
}

void AShadowGodsGameState::SetDayLengthMinutes(float Minutes)
{
	if (!HasAuthority() || Minutes <= 0.f)
	{
		return;
	}
	DayLengthMinutes = Minutes;
	ReanchorClock(GetTotalGameHours(), NormalHoursPerSecond() * TimeScale);
	UE_LOG(LogShadowGods, Display, TEXT("World clock: a day lasts %.1f real minutes."), GetDayLengthMinutes());
}

// --- Weather ------------------------------------------------------------------------------------

EShadowGodsWeather AShadowGodsGameState::GetWeather() const
{
	return WeatherState.DominantAt(GetServerWorldTimeSeconds());
}

FText AShadowGodsGameState::GetWeatherDisplayName() const
{
	return ShadowGodsWorldClock::WeatherDisplayName(GetWeather());
}

FShadowGodsWeatherBlend AShadowGodsGameState::GetWeatherBlend() const
{
	return WeatherState.BlendAt(GetServerWorldTimeSeconds());
}

void AShadowGodsGameState::StartClockAndWeather()
{
	if (bClockStarted)
	{
		return;
	}
	bClockStarted = true;
	const TCHAR* CommandLine = FCommandLine::Get();

	float Minutes = 0.f;
	if (FParse::Value(CommandLine, TEXT("SGDayMinutes="), Minutes) && Minutes > 0.f)
	{
		DayLengthMinutes = Minutes;
	}
	float StartHour = ShadowGodsWorldClock::DefaultStartHour;
	FString TimeText;
	if (FParse::Value(CommandLine, TEXT("SGTime="), TimeText) && !ShadowGodsWorldClock::ParseClockTime(TimeText, StartHour))
	{
		UE_LOG(LogShadowGods, Warning, TEXT("World clock: -SGTime=%s is not HH:MM; starting at 08:00."), *TimeText);
		StartHour = ShadowGodsWorldClock::DefaultStartHour;
	}
	ReanchorClock(StartHour, NormalHoursPerSecond() * TimeScale);

	// Seeded: -SGWeatherSeed, else derived from -seed (seeded test runs see the same weather), else
	// from the clock. Never drawn from FMath::Rand: that would shift every later roll of a seeded run.
	if (!FParse::Value(CommandLine, TEXT("SGWeatherSeed="), WeatherSeed))
	{
		int32 SessionSeed = 0;
		WeatherSeed = FParse::Value(CommandLine, TEXT("seed="), SessionSeed)
			? static_cast<int32>(HashCombine(GetTypeHash(SessionSeed), 0x5EA7u))
			: static_cast<int32>(FPlatformTime::Cycles());
	}
	WeatherSlot = 0;
	const EShadowGodsWeather First = ShadowGodsWeatherSchedule::PickWeather(WeatherSeed, 0, EShadowGodsWeather::Clear, StartHour);
	BeginWeatherTurn(First, 0.f);
	NextWeatherChangeHours = Clock.TotalHours + ShadowGodsWeatherSchedule::SlotHours(WeatherSeed, 0);

	FString WeatherText;
	EShadowGodsWeather Forced = EShadowGodsWeather::Clear;
	if (FParse::Value(CommandLine, TEXT("SGWeather="), WeatherText))
	{
		if (ShadowGodsWorldClock::ParseWeather(WeatherText, Forced))
		{
			ForceWeather(Forced, 0.f);
		}
		else
		{
			UE_LOG(LogShadowGods, Warning, TEXT("World clock: unknown -SGWeather=%s (Clear, Cloudy, Overcast, Fog, Rain, Storm)."), *WeatherText);
		}
	}

	UE_LOG(LogShadowGods, Display, TEXT("World clock: %s, a day lasts %.1f real minutes; weather %s (seed %d%s)."),
		*ShadowGodsWorldClock::FormatClock(GetDayNumber(), GetTimeOfDayHours()), GetDayLengthMinutes(),
		*GetWeatherDisplayName().ToString(), WeatherSeed, bWeatherHeld ? TEXT(", held") : TEXT(""));

	// The schedule only needs a look every few seconds: slots last game hours.
	GetWorldTimerManager().SetTimer(WeatherTimer, FTimerDelegate::CreateUObject(this, &AShadowGodsGameState::UpdateWeatherSchedule), 2.f, true);
}

void AShadowGodsGameState::BeginWeatherTurn(EShadowGodsWeather Weather, float BlendSeconds)
{
	const double Now = GetServerWorldTimeSeconds();
	WeatherState.From = BlendSeconds > 0.f ? WeatherState.DominantAt(Now) : Weather;
	WeatherState.To = Weather;
	WeatherState.BlendStartServerSeconds = Now;
	WeatherState.BlendSeconds = BlendSeconds;
	WeatherState.Seed = WeatherSeed;
}

void AShadowGodsGameState::UpdateWeatherSchedule()
{
	if (bWeatherHeld || GetTotalGameHours() < NextWeatherChangeHours)
	{
		return;
	}
	++WeatherSlot;
	const EShadowGodsWeather Next = ShadowGodsWeatherSchedule::PickWeather(WeatherSeed, WeatherSlot, WeatherState.To, GetTimeOfDayHours());
	BeginWeatherTurn(Next, ShadowGodsWeatherSchedule::BlendSeconds(WeatherSeed, WeatherSlot));
	NextWeatherChangeHours = GetTotalGameHours() + ShadowGodsWeatherSchedule::SlotHours(WeatherSeed, WeatherSlot);
	UE_LOG(LogShadowGods, Display, TEXT("Weather: turning %s at %s (over %.0f s)."), *ShadowGodsWorldClock::WeatherDisplayName(Next).ToString(),
		*ShadowGodsWorldClock::FormatClock(GetDayNumber(), GetTimeOfDayHours()), WeatherState.BlendSeconds);
}

void AShadowGodsGameState::ForceWeather(EShadowGodsWeather Weather, float BlendSeconds)
{
	if (!HasAuthority())
	{
		return;
	}
	bWeatherHeld = true;
	BeginWeatherTurn(Weather, FMath::Max(BlendSeconds, 0.f));
	UE_LOG(LogShadowGods, Display, TEXT("Weather: held at %s."), *ShadowGodsWorldClock::WeatherDisplayName(Weather).ToString());
}

void AShadowGodsGameState::ResumeWeatherSchedule()
{
	if (!HasAuthority())
	{
		return;
	}
	bWeatherHeld = false;
	NextWeatherChangeHours = GetTotalGameHours() + ShadowGodsWeatherSchedule::SlotHours(WeatherSeed, WeatherSlot);
	UE_LOG(LogShadowGods, Display, TEXT("Weather: back on the schedule (seed %d)."), WeatherSeed);
}

void AShadowGodsGameState::SetWeatherSeed(int32 Seed)
{
	if (!HasAuthority())
	{
		return;
	}
	WeatherSeed = Seed;
	WeatherSlot = 0;
	NextWeatherChangeHours = GetTotalGameHours();
	UE_LOG(LogShadowGods, Display, TEXT("Weather: seed %d."), WeatherSeed);
	UpdateWeatherSchedule();
}

void AShadowGodsGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AShadowGodsGameState, WorldStateTags);
	DOREPLIFETIME(AShadowGodsGameState, EclipseTimerSeconds);
	DOREPLIFETIME(AShadowGodsGameState, Difficulty);
	DOREPLIFETIME(AShadowGodsGameState, Clock);
	DOREPLIFETIME(AShadowGodsGameState, WeatherState);
}

// --- Console commands ---------------------------------------------------------------------------

bool AShadowGodsGameState::ExecuteWorldCommand(UWorld* World, const FString& Command, const FString& Argument, FString& OutMessage)
{
	AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
	if (!GameState || !GameState->HasAuthority())
	{
		OutMessage = TEXT("no authoritative game state");
		return false;
	}
	if (Command.Equals(TEXT("SetTime"), ESearchCase::IgnoreCase))
	{
		float Hours = 0.f;
		if (!ShadowGodsWorldClock::ParseClockTime(Argument, Hours))
		{
			OutMessage = TEXT("usage: sg.SetTime <HH:MM | hours, e.g. 21.5>");
			return false;
		}
		GameState->SetTimeOfDay(Hours);
	}
	else if (Command.Equals(TEXT("TimeScale"), ESearchCase::IgnoreCase))
	{
		if (Argument.IsEmpty() || !Argument.IsNumeric())
		{
			OutMessage = TEXT("usage: sg.TimeScale <multiplier; 0 stops the clock, 60 makes a day last under a minute>");
			return false;
		}
		GameState->SetTimeScale(FCString::Atof(*Argument));
	}
	else if (Command.Equals(TEXT("DayMinutes"), ESearchCase::IgnoreCase))
	{
		if (Argument.IsEmpty() || !Argument.IsNumeric() || FCString::Atof(*Argument) <= 0.f)
		{
			OutMessage = TEXT("usage: sg.DayMinutes <real minutes per game day>");
			return false;
		}
		GameState->SetDayLengthMinutes(FCString::Atof(*Argument));
	}
	else if (Command.Equals(TEXT("Weather"), ESearchCase::IgnoreCase))
	{
		TArray<FString> Parts;
		Argument.ParseIntoArrayWS(Parts);
		EShadowGodsWeather Weather = EShadowGodsWeather::Clear;
		if (Parts.Num() > 0 && Parts[0].Equals(TEXT("auto"), ESearchCase::IgnoreCase))
		{
			GameState->ResumeWeatherSchedule();
		}
		else if (Parts.Num() > 0 && ShadowGodsWorldClock::ParseWeather(Parts[0], Weather))
		{
			const float Blend = Parts.Num() > 1 && Parts[1].IsNumeric() ? FCString::Atof(*Parts[1]) : 5.f;
			GameState->ForceWeather(Weather, Blend);
		}
		else
		{
			OutMessage = TEXT("usage: sg.Weather <Clear|Cloudy|Overcast|Fog|Rain|Storm> [blend seconds, default 5] | sg.Weather auto");
			return false;
		}
	}
	else if (Command.Equals(TEXT("WeatherSeed"), ESearchCase::IgnoreCase))
	{
		if (Argument.IsEmpty() || !Argument.IsNumeric())
		{
			OutMessage = TEXT("usage: sg.WeatherSeed <integer>");
			return false;
		}
		GameState->SetWeatherSeed(FCString::Atoi(*Argument));
	}
	else
	{
		OutMessage = FString::Printf(TEXT("unknown world command %s"), *Command);
		return false;
	}
	OutMessage = FString::Printf(TEXT("%s, %s"), *ShadowGodsWorldClock::FormatClock(GameState->GetDayNumber(), GameState->GetTimeOfDayHours()),
		*GameState->GetWeatherDisplayName().ToString());
	return true;
}

#if !UE_BUILD_SHIPPING
namespace ShadowGodsWorldCommands
{
	/** Runs on the server's game state; a client sends it there through its player controller. */
	void Run(const TCHAR* Command, const TArray<FString>& Args, UWorld* World)
	{
		const FString Argument = FString::Join(Args, TEXT(" "));
		if (World && World->GetNetMode() == NM_Client)
		{
			if (AShadowGodsPlayerController* Controller = Cast<AShadowGodsPlayerController>(World->GetFirstPlayerController()))
			{
				Controller->SendServerDebugCommand(FString::Printf(TEXT("World.%s"), Command), Argument);
				UE_LOG(LogShadowGods, Display, TEXT("sg.%s %s: sent to the server."), Command, *Argument);
			}
			return;
		}
		FString Message;
		const bool bOk = AShadowGodsGameState::ExecuteWorldCommand(World, Command, Argument, Message);
		UE_LOG(LogShadowGods, Display, TEXT("sg.%s %s: %s"), Command, *Argument, *Message);
		(void)bOk;
	}

	static FAutoConsoleCommandWithWorldAndArgs SetTime(TEXT("sg.SetTime"),
		TEXT("Moves the world clock to a time of the current day: sg.SetTime 21:30 (or 21.5)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { Run(TEXT("SetTime"), Args, World); }));
	static FAutoConsoleCommandWithWorldAndArgs TimeScale(TEXT("sg.TimeScale"),
		TEXT("Runs the world clock N times its normal speed: sg.TimeScale 0 stops it, sg.TimeScale 60 makes a day last 48 seconds."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { Run(TEXT("TimeScale"), Args, World); }));
	static FAutoConsoleCommandWithWorldAndArgs DayMinutes(TEXT("sg.DayMinutes"),
		TEXT("Sets how many real minutes a game day lasts at normal speed: sg.DayMinutes 48."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { Run(TEXT("DayMinutes"), Args, World); }));
	static FAutoConsoleCommandWithWorldAndArgs Weather(TEXT("sg.Weather"),
		TEXT("Turns the weather and holds it: sg.Weather Rain [blend seconds]; sg.Weather auto resumes the schedule."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { Run(TEXT("Weather"), Args, World); }));
	static FAutoConsoleCommandWithWorldAndArgs WeatherSeed(TEXT("sg.WeatherSeed"),
		TEXT("Restarts the weather schedule with a seed: sg.WeatherSeed 7."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { Run(TEXT("WeatherSeed"), Args, World); }));
}
#endif
