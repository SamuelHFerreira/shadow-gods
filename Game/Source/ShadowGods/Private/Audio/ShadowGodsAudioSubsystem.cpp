#include "Audio/ShadowGodsAudioSubsystem.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "ShadowGods.h"

namespace ShadowGodsAudio
{
	static TAutoConsoleVariable<float> CVarMusicVolume(TEXT("sg.Audio.MusicVolume"), 0.75f, TEXT("Music volume (0..1)."));
	static TAutoConsoleVariable<float> CVarAmbienceVolume(TEXT("sg.Audio.AmbienceVolume"), 0.8f, TEXT("Ambience volume (0..1)."));
	static TAutoConsoleVariable<float> CVarEffectsVolume(TEXT("sg.Audio.EffectsVolume"), 1.f, TEXT("Combat and world effects volume (0..1)."));
	static TAutoConsoleVariable<float> CVarInterfaceVolume(TEXT("sg.Audio.InterfaceVolume"), 0.8f, TEXT("Interface volume (0..1)."));

	const TCHAR* const Root = TEXT("/ShadowGodsArt/Audio/");

	/** Attenuation presets (indices into UShadowGodsAudioSubsystem::Attenuations). */
	enum EAttenuation : int32 { Combat, Steps, Fire, Voice, Count };

	struct FSoundDef
	{
		const TCHAR* Name;
		const TCHAR* Folder;
		EShadowGodsAudioBus Bus;
		float Volume;
		int32 Attenuation;
	};

	// Every sound the game plays, as Game/Tools/audio/generate_audio.py names them. Volumes balance
	// the generator's levels against each other: impacts come peak-normalised (natural transients,
	// quieter on average), sustained sounds loudness-normalised; footsteps sit well under the fight.
	const FSoundDef Sounds[] = {
		{ TEXT("Music_Explore"), TEXT("Music"), EShadowGodsAudioBus::Music, 1.f, Combat },
		{ TEXT("Music_Combat"), TEXT("Music"), EShadowGodsAudioBus::Music, 0.9f, Combat },
		{ TEXT("Music_Boss"), TEXT("Music"), EShadowGodsAudioBus::Music, 0.9f, Combat },
		{ TEXT("Stinger_Death"), TEXT("Music"), EShadowGodsAudioBus::Music, 0.9f, Combat },
		{ TEXT("Stinger_Victory"), TEXT("Music"), EShadowGodsAudioBus::Music, 0.9f, Combat },
		{ TEXT("Stinger_Quest"), TEXT("Music"), EShadowGodsAudioBus::Music, 0.8f, Combat },
		{ TEXT("Stinger_LevelUp"), TEXT("Music"), EShadowGodsAudioBus::Music, 0.8f, Combat },
		{ TEXT("Amb_Wind"), TEXT("Ambience"), EShadowGodsAudioBus::Ambience, 1.f, Combat },
		{ TEXT("Amb_Village"), TEXT("Ambience"), EShadowGodsAudioBus::Ambience, 1.f, Combat },
		{ TEXT("Amb_Forest"), TEXT("Ambience"), EShadowGodsAudioBus::Ambience, 1.f, Combat },
		{ TEXT("Amb_Barrow"), TEXT("Ambience"), EShadowGodsAudioBus::Ambience, 1.f, Combat },
		{ TEXT("Loop_Fire"), TEXT("Ambience"), EShadowGodsAudioBus::Ambience, 1.f, Fire },
		{ TEXT("Swing_Light"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.65f, Combat },
		{ TEXT("Swing_Heavy"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.75f, Combat },
		{ TEXT("Hit_Flesh"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Combat },
		{ TEXT("Hit_Armor"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Combat },
		{ TEXT("Hit_Bone"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Combat },
		{ TEXT("Block_Shield"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Combat },
		{ TEXT("Block_Weapon"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Combat },
		{ TEXT("Block_Perfect"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Combat },
		{ TEXT("Guard_Break"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Combat },
		{ TEXT("Dodge"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.75f, Combat },
		{ TEXT("Footstep_Dirt"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.55f, Steps },
		{ TEXT("Footstep_Stone"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.55f, Steps },
		{ TEXT("Jump"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.6f, Steps },
		{ TEXT("Land"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.75f, Steps },
		{ TEXT("BodyFall"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.95f, Combat },
		{ TEXT("Stagger"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.9f, Combat },
		{ TEXT("Roar_Beast"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Voice },
		{ TEXT("Growl_Beast"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.75f, Voice },
		{ TEXT("Groan_Undead"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.6f, Voice },
		{ TEXT("Death_Undead"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Combat },
		{ TEXT("Death_Beast"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Voice },
		{ TEXT("Death_Warden"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Voice },
		{ TEXT("Cast_Charge"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.6f, Combat },
		{ TEXT("Cast_Release"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.75f, Combat },
		{ TEXT("Bolt_Impact"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 1.f, Combat },
		{ TEXT("Heal"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.7f, Combat },
		{ TEXT("Ward"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.75f, Combat },
		{ TEXT("ShadowStep"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.75f, Combat },
		{ TEXT("Potion_Drink"), TEXT("SFX"), EShadowGodsAudioBus::Effects, 0.85f, Steps },
		{ TEXT("Shrine_Rest"), TEXT("SFX"), EShadowGodsAudioBus::Interface, 0.8f, Combat },
		{ TEXT("Coins"), TEXT("SFX"), EShadowGodsAudioBus::Interface, 0.7f, Combat },
		{ TEXT("UI_Click"), TEXT("UI"), EShadowGodsAudioBus::Interface, 0.9f, Combat },
		{ TEXT("UI_Confirm"), TEXT("UI"), EShadowGodsAudioBus::Interface, 0.7f, Combat },
		{ TEXT("UI_Error"), TEXT("UI"), EShadowGodsAudioBus::Interface, 0.9f, Combat },
		{ TEXT("Talent_Unlock"), TEXT("UI"), EShadowGodsAudioBus::Interface, 0.8f, Combat },
	};

	USoundAttenuation* MakeAttenuation(UObject* Outer, float InnerRadius, float Falloff)
	{
		USoundAttenuation* Attenuation = NewObject<USoundAttenuation>(Outer);
		FSoundAttenuationSettings& Settings = Attenuation->Attenuation;
		Settings.bAttenuate = true;
		Settings.bSpatialize = true;
		Settings.AttenuationShape = EAttenuationShape::Sphere;
		Settings.AttenuationShapeExtents = FVector(InnerRadius, 0.f, 0.f);
		Settings.FalloffDistance = Falloff;
		Settings.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		Settings.dBAttenuationAtMax = -50.f;
		// Distant sounds lose their highs, as in air.
		Settings.bAttenuateWithLPF = true;
		Settings.LPFRadiusMin = InnerRadius + Falloff * 0.25f;
		Settings.LPFRadiusMax = InnerRadius + Falloff;
		Settings.LPFFrequencyAtMin = 20000.f;
		Settings.LPFFrequencyAtMax = 3500.f;
		return Attenuation;
	}
}

UShadowGodsAudioSubsystem* UShadowGodsAudioSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UShadowGodsAudioSubsystem>() : nullptr;
}

void UShadowGodsAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	using namespace ShadowGodsAudio;

	bLogOnly = FParse::Param(FCommandLine::Get(), TEXT("SGAudioLog"));
	const bool bCanPlay = !IsRunningDedicatedServer() && FApp::CanEverRenderAudio();
	if (!bCanPlay && !bLogOnly)
	{
		return;
	}

	Attenuations.SetNum(Count);
	Attenuations[Combat] = MakeAttenuation(this, 700.f, 3500.f);
	Attenuations[Steps] = MakeAttenuation(this, 500.f, 1500.f);
	Attenuations[Fire] = MakeAttenuation(this, 150.f, 1400.f);
	Attenuations[Voice] = MakeAttenuation(this, 900.f, 5500.f);

	int32 Files = 0;
	for (const FSoundDef& Def : Sounds)
	{
		FEntry Entry;
		Entry.Bus = Def.Bus;
		Entry.Volume = Def.Volume;
		Entry.Attenuation = Def.Attenuation;

		const FString Base = FString(Root) + Def.Folder + TEXT("/") + Def.Name;
		TArray<FString> Paths;
		if (FPackageName::DoesPackageExist(Base))
		{
			Paths.Add(Base);
		}
		else
		{
			for (int32 Variant = 1; Variant <= 16; ++Variant)
			{
				const FString Path = FString::Printf(TEXT("%s_%02d"), *Base, Variant);
				if (!FPackageName::DoesPackageExist(Path))
				{
					break;
				}
				Paths.Add(Path);
			}
		}
		for (const FString& Path : Paths)
		{
			const FString ObjectPath = Path + TEXT(".") + FPackageName::GetShortName(Path);
			if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				Entry.Variants.Add(Sound);
				LoadedSounds.Add(Sound);
				++Files;
			}
		}
		Library.Add(FName(Def.Name), MoveTemp(Entry));
	}

	bAvailable = bCanPlay && Files > 0;
	UE_LOG(LogShadowGods, Display, TEXT("Audio: %d sound files for %d sounds%s."), Files, Library.Num(),
		bAvailable ? TEXT("") : (Files == 0 ? TEXT(" - none found under /ShadowGodsArt/Audio, the game stays silent") : TEXT(" - no audio device, logging only")));
}

const UShadowGodsAudioSubsystem::FEntry* UShadowGodsAudioSubsystem::Find(FName Name) const
{
	const FEntry* Entry = Library.Find(Name);
	if (!Entry && ShouldTrigger())
	{
		UE_LOG(LogShadowGods, Warning, TEXT("Audio: unknown sound %s."), *Name.ToString());
	}
	return Entry;
}

USoundBase* UShadowGodsAudioSubsystem::GetSound(FName Name) const
{
	const FEntry* Entry = Library.Find(Name);
	return Entry && Entry->Variants.Num() > 0 ? Entry->Variants[FMath::RandRange(0, Entry->Variants.Num() - 1)].Get() : nullptr;
}

float UShadowGodsAudioSubsystem::GetBusVolume(EShadowGodsAudioBus Bus)
{
	using namespace ShadowGodsAudio;
	switch (Bus)
	{
	case EShadowGodsAudioBus::Music: return FMath::Clamp(CVarMusicVolume.GetValueOnGameThread(), 0.f, 1.f);
	case EShadowGodsAudioBus::Ambience: return FMath::Clamp(CVarAmbienceVolume.GetValueOnGameThread(), 0.f, 1.f);
	case EShadowGodsAudioBus::Interface: return FMath::Clamp(CVarInterfaceVolume.GetValueOnGameThread(), 0.f, 1.f);
	case EShadowGodsAudioBus::Effects:
	default: return FMath::Clamp(CVarEffectsVolume.GetValueOnGameThread(), 0.f, 1.f);
	}
}

float UShadowGodsAudioSubsystem::GetDuration(FName Name) const
{
	const FEntry* Entry = Library.Find(Name);
	return Entry && Entry->Variants.Num() > 0 && Entry->Variants[0] ? Entry->Variants[0]->GetDuration() : 0.f;
}

void UShadowGodsAudioSubsystem::LogPlay(const TCHAR* How, FName Name, const FVector* Location, float Volume) const
{
	if (Location)
	{
		UE_LOG(LogShadowGods, Display, TEXT("[Audio] %s %s at (%.0f, %.0f, %.0f) x%.2f"), How, *Name.ToString(), Location->X, Location->Y, Location->Z, Volume);
	}
	else
	{
		UE_LOG(LogShadowGods, Display, TEXT("[Audio] %s %s x%.2f"), How, *Name.ToString(), Volume);
	}
}

void UShadowGodsAudioSubsystem::PlayAt(const UObject* WorldContextObject, FName Name, const FVector& Location, float Volume, float PitchJitter)
{
	const FEntry* Entry = Find(Name);
	if (bLogOnly)
	{
		LogPlay(TEXT("play"), Name, &Location, Volume);
	}
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!bAvailable || !Entry || Entry->Variants.Num() == 0 || !World)
	{
		return;
	}
	USoundBase* Sound = Entry->Variants[FMath::RandRange(0, Entry->Variants.Num() - 1)];
	const float Pitch = 1.f + FMath::FRandRange(-PitchJitter, PitchJitter);
	UGameplayStatics::PlaySoundAtLocation(World, Sound, Location, FRotator::ZeroRotator, Entry->Volume * Volume * GetBusVolume(Entry->Bus), Pitch, 0.f, Attenuations[Entry->Attenuation]);
}

void UShadowGodsAudioSubsystem::Play2D(const UObject* WorldContextObject, FName Name, float Volume, float PitchJitter)
{
	const FEntry* Entry = Find(Name);
	if (bLogOnly)
	{
		LogPlay(TEXT("play2d"), Name, nullptr, Volume);
	}
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!bAvailable || !Entry || Entry->Variants.Num() == 0 || !World)
	{
		return;
	}
	USoundBase* Sound = Entry->Variants[FMath::RandRange(0, Entry->Variants.Num() - 1)];
	UGameplayStatics::PlaySound2D(World, Sound, Entry->Volume * Volume * GetBusVolume(Entry->Bus), 1.f + FMath::FRandRange(-PitchJitter, PitchJitter));
}

UAudioComponent* UShadowGodsAudioSubsystem::CreateLoop2D(const UObject* WorldContextObject, FName Name)
{
	const FEntry* Entry = Find(Name);
	if (bLogOnly)
	{
		LogPlay(TEXT("loop2d"), Name, nullptr, 1.f);
	}
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!bAvailable || !Entry || Entry->Variants.Num() == 0 || !World)
	{
		return nullptr;
	}
	UAudioComponent* Component = UGameplayStatics::CreateSound2D(World, Entry->Variants[0], Entry->Volume, 1.f, 0.f, nullptr, false, false);
	if (Component)
	{
		Component->bIsUISound = false;
		Component->bAllowSpatialization = false;
	}
	return Component;
}

UAudioComponent* UShadowGodsAudioSubsystem::AttachLoop(USceneComponent* Parent, FName Name, float Volume)
{
	const FEntry* Entry = Find(Name);
	if (bLogOnly && Parent)
	{
		const FVector Location = Parent->GetComponentLocation();
		LogPlay(TEXT("attach"), Name, &Location, Volume);
	}
	if (!bAvailable || !Entry || Entry->Variants.Num() == 0 || !Parent)
	{
		return nullptr;
	}
	USoundBase* Sound = Entry->Variants[0];
	// A random start point, so neighbouring fires don't crackle in unison.
	const float StartTime = FMath::FRandRange(0.f, FMath::Max(0.f, Sound->GetDuration() - 0.5f));
	return UGameplayStatics::SpawnSoundAttached(Sound, Parent, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, false,
		Entry->Volume * Volume * GetBusVolume(Entry->Bus), 1.f, StartTime, Attenuations[Entry->Attenuation], nullptr, true);
}
