#include "Audio/ShadowGodsMusicDirector.h"
#include "Audio/ShadowGodsAudioSubsystem.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShadowGods.h"
#include "ShadowGodsGameplayTags.h"

namespace ShadowGodsMusic
{
	/** An engaged enemy this close counts as a fight (cm). */
	constexpr float CombatRadius = 2600.f;
	constexpr float BossRadius = 3800.f;
	/** The fight music outlasts the fight by this much, so it doesn't flap between swings. */
	constexpr double CombatHoldSeconds = 7.0;
	constexpr float DuckLevel = 0.35f;
}

UShadowGodsMusicDirector* UShadowGodsMusicDirector::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UShadowGodsMusicDirector>() : nullptr;
}

bool UShadowGodsMusicDirector::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UShadowGodsMusicDirector::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const UShadowGodsAudioSubsystem* Audio = UShadowGodsAudioSubsystem::Get(&InWorld);
	if (!Audio || !Audio->ShouldTrigger() || InWorld.GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	bStarted = true;
	SetMood(EMood::Explore);

	if (FParse::Value(FCommandLine::Get(), TEXT("SGAudioCapture="), CaptureSeconds) && CaptureSeconds > 0.f && Audio->IsAvailable())
	{
		CaptureStartAt = FPlatformTime::Seconds() + 3.0;
	}
}

void UShadowGodsMusicDirector::Deinitialize()
{
	if (CaptureStopAt > 0.0)
	{
		// Quitting mid-capture: keep what was recorded.
		TickCapture(TNumericLimits<double>::Max());
	}
	Super::Deinitialize();
}

TStatId UShadowGodsMusicDirector::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShadowGodsMusicDirector, STATGROUP_Tickables);
}

void UShadowGodsMusicDirector::SetMood(EMood NewMood)
{
	if (NewMood == Mood)
	{
		return;
	}
	const EMood OldMood = Mood;
	Mood = NewMood;
	UShadowGodsAudioSubsystem* Audio = UShadowGodsAudioSubsystem::Get(GetWorld());
	if (!Audio)
	{
		return;
	}

	if (Music)
	{
		Music->FadeOut(NewMood == EMood::Silent ? 1.5f : 3.f, 0.f);
		Music = nullptr;
	}
	FName Track;
	switch (NewMood)
	{
	case EMood::Explore: Track = TEXT("Music_Explore"); break;
	case EMood::Combat: Track = TEXT("Music_Combat"); break;
	case EMood::Boss: Track = TEXT("Music_Boss"); break;
	default: break;
	}
	if (!Track.IsNone())
	{
		Music = Audio->CreateLoop2D(GetWorld(), Track);
		if (Music)
		{
			Music->SetVolumeMultiplier(UShadowGodsAudioSubsystem::GetBusVolume(EShadowGodsAudioBus::Music) * Duck);
			// Fights cut in fast; calm returns slowly.
			Music->FadeIn(NewMood == EMood::Explore ? (OldMood == EMood::Silent ? 4.f : 5.f) : 1.2f, 1.f);
		}
	}
	UE_LOG(LogShadowGods, Log, TEXT("Music: %s"), Track.IsNone() ? TEXT("silence") : *Track.ToString());
}

void UShadowGodsMusicDirector::SetAmbience(ShadowGodsSliceLayout::EArea NewArea)
{
	if (bHasArea && NewArea == Area)
	{
		return;
	}
	bHasArea = true;
	Area = NewArea;
	UShadowGodsAudioSubsystem* Audio = UShadowGodsAudioSubsystem::Get(GetWorld());
	if (!Audio)
	{
		return;
	}
	using ShadowGodsSliceLayout::EArea;
	FName Bed = TEXT("Amb_Wind");
	switch (NewArea)
	{
	case EArea::Village: Bed = TEXT("Amb_Village"); break;
	case EArea::Forest: Bed = TEXT("Amb_Forest"); break;
	case EArea::Barrow: Bed = TEXT("Amb_Barrow"); break;
	default: break;
	}
	if (Ambience)
	{
		Ambience->FadeOut(3.f, 0.f);
	}
	Ambience = Audio->CreateLoop2D(GetWorld(), Bed);
	if (Ambience)
	{
		Ambience->SetVolumeMultiplier(UShadowGodsAudioSubsystem::GetBusVolume(EShadowGodsAudioBus::Ambience));
		Ambience->FadeIn(3.f, 1.f);
	}
}

void UShadowGodsMusicDirector::Stinger(FName Sound)
{
	UShadowGodsAudioSubsystem* Audio = UShadowGodsAudioSubsystem::Get(GetWorld());
	if (!Audio)
	{
		return;
	}
	Audio->Play2D(GetWorld(), Sound);
	DuckUntil = GetWorld()->GetTimeSeconds() + FMath::Max(1.5f, Audio->GetDuration(Sound) * 0.8f);
}

void UShadowGodsMusicDirector::PlayInterface(FName Sound)
{
	if (UShadowGodsAudioSubsystem* Audio = bStarted ? UShadowGodsAudioSubsystem::Get(GetWorld()) : nullptr)
	{
		Audio->Play2D(GetWorld(), Sound);
	}
}

void UShadowGodsMusicDirector::OnMessage(EShadowGodsMessageKind Kind, const FString& Speaker, const FString& Text)
{
	if (!bStarted)
	{
		return;
	}
	// Keyed to the server's message speakers (ShadowGodsMessages::Send call sites). Deaths and boss
	// kills are taken from the characters themselves, see Tick.
	if (Speaker == TEXT("Quest complete"))
	{
		Stinger(TEXT("Stinger_Quest"));
	}
	else if (Speaker == TEXT("Vertical slice complete"))
	{
		Stinger(TEXT("Stinger_Victory"));
	}
	else if (Speaker == TEXT("Level up"))
	{
		Stinger(TEXT("Stinger_LevelUp"));
	}
	else if (Speaker == TEXT("Talent learned") || Speaker == TEXT("Talent unlocked"))
	{
		PlayInterface(TEXT("Talent_Unlock"));
	}
	else if (Speaker == TEXT("Rested"))
	{
		PlayInterface(TEXT("Shrine_Rest"));
	}
	else if (Kind == EShadowGodsMessageKind::Reward && (Text.StartsWith(TEXT("Bought")) || Text.Contains(TEXT("gold"))))
	{
		PlayInterface(TEXT("Coins"));
	}
	else if (Kind == EShadowGodsMessageKind::Warning && Speaker != TEXT("You died"))
	{
		PlayInterface(TEXT("UI_Error"));
	}
	else if (Kind == EShadowGodsMessageKind::Quest)
	{
		PlayInterface(TEXT("UI_Confirm"));
	}
}

void UShadowGodsMusicDirector::ScanThreats(double Now, const FVector& Center)
{
	using namespace ShadowGodsMusic;
	for (TActorIterator<AShadowGodsEnemyCharacterBase> It(GetWorld()); It; ++It)
	{
		AShadowGodsEnemyCharacterBase* Enemy = *It;
		if (Enemy->IsDead() || !Enemy->HasGameplayTag(ShadowGodsGameplayTags::Combat_AggroState_Engaged))
		{
			continue;
		}
		const float Distance = FVector::Dist(Enemy->GetActorLocation(), Center);
		if (Enemy->bIsBoss && Distance < BossRadius)
		{
			LastBossTime = Now;
			EngagedBosses.AddUnique(Enemy);
		}
		else if (Distance < CombatRadius)
		{
			LastCombatTime = Now;
		}
	}

	// A boss we fought has fallen.
	for (int32 Index = EngagedBosses.Num() - 1; Index >= 0; --Index)
	{
		const AShadowGodsEnemyCharacterBase* Boss = EngagedBosses[Index].Get();
		if (!Boss || Boss->IsDead())
		{
			if (Boss)
			{
				LastBossTime = -100.0;
				LastCombatTime = FMath::Min(LastCombatTime, Now - ShadowGodsMusic::CombatHoldSeconds + 2.0);
				Stinger(TEXT("Stinger_Victory"));
			}
			EngagedBosses.RemoveAt(Index);
		}
	}
}

void UShadowGodsMusicDirector::TickCapture(double RealNow)
{
	if (CaptureStartAt > 0.0 && RealNow >= CaptureStartAt)
	{
		CaptureStartAt = -1.0;
		CaptureStopAt = RealNow + CaptureSeconds;
		UAudioMixerBlueprintLibrary::StartRecordingOutput(GetWorld(), CaptureSeconds);
		UE_LOG(LogShadowGods, Display, TEXT("Audio capture: recording %.0f s."), CaptureSeconds);
	}
	else if (CaptureStopAt > 0.0 && RealNow >= CaptureStopAt)
	{
		CaptureStopAt = -1.0;
		FString Name = TEXT("capture");
		FParse::Value(FCommandLine::Get(), TEXT("SGAudioCaptureName="), Name);
		const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AudioCaptures"));
		UAudioMixerBlueprintLibrary::StopRecordingOutput(GetWorld(), EAudioRecordingExportType::WavFile, Name, Folder);
		UE_LOG(LogShadowGods, Display, TEXT("Audio capture: written to %s/%s.wav."), *Folder, *Name);
	}
}

void UShadowGodsMusicDirector::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!bStarted || !World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	TickCapture(FPlatformTime::Seconds());

	const APlayerController* Controller = World->GetFirstPlayerController();
	const AShadowGodsCharacterBase* Pawn = Controller ? Cast<AShadowGodsCharacterBase>(Controller->GetPawn()) : nullptr;
	if (Pawn)
	{
		SetAmbience(ShadowGodsSliceLayout::GetAreaAt(Pawn->GetActorLocation()));

		const bool bDead = Pawn->IsDead();
		if (bDead && !bLocalDead)
		{
			Stinger(TEXT("Stinger_Death"));
			SetMood(EMood::Silent);
			EngagedBosses.Reset();
		}
		bLocalDead = bDead;

		if (!bDead)
		{
			if (Now >= NextScanTime)
			{
				NextScanTime = Now + 0.5;
				ScanThreats(Now, Pawn->GetActorLocation());
			}
			if (Now - LastBossTime < ShadowGodsMusic::CombatHoldSeconds)
			{
				SetMood(EMood::Boss);
			}
			else if (Now - LastCombatTime < ShadowGodsMusic::CombatHoldSeconds)
			{
				SetMood(EMood::Combat);
			}
			else
			{
				SetMood(EMood::Explore);
			}
		}
	}

	// Stingers duck the music; buses follow their console variables.
	Duck = FMath::FInterpTo(Duck, Now < DuckUntil ? ShadowGodsMusic::DuckLevel : 1.f, DeltaTime, 3.f);
	if (Music)
	{
		Music->SetVolumeMultiplier(UShadowGodsAudioSubsystem::GetBusVolume(EShadowGodsAudioBus::Music) * Duck);
	}
	if (Ambience)
	{
		Ambience->SetVolumeMultiplier(UShadowGodsAudioSubsystem::GetBusVolume(EShadowGodsAudioBus::Ambience));
	}
}
