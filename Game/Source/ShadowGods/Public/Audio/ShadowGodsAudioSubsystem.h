#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ShadowGodsAudioSubsystem.generated.h"

class UAudioComponent;
class USceneComponent;
class USoundAttenuation;
class USoundBase;

/** Mix groups, each with its own volume console variable (sg.Audio.*Volume). */
enum class EShadowGodsAudioBus : uint8
{
	Music,
	Ambience,
	Effects,
	Interface
};

/**
 * The generated sound library (Game/Docs/art-pipeline.md, "Audio"): music, ambience, effects and
 * interface sounds imported into the ShadowGodsArt plugin under /ShadowGodsArt/Audio/<Folder>/,
 * loaded by name. A name may have numbered variants (<Name>_01, _02, ...); every play picks one at
 * random with a little pitch jitter, so repeated footsteps and swings never sound identical.
 *
 * Client-side only: nothing loads on a dedicated server, with -nosound, or with -NoArt / without
 * the plugin - the game is then silent, as before. -SGAudioLog logs every sound the game asks for
 * (also without an audio device, so headless autoplay runs can check that sounds fire when they
 * should).
 */
UCLASS()
class SHADOWGODS_API UShadowGodsAudioSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UShadowGodsAudioSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** True when the sounds are loaded and there is an audio device to play them. */
	bool IsAvailable() const { return bAvailable; }

	/** True when the game should run its sound triggers at all (available, or -SGAudioLog). */
	bool ShouldTrigger() const { return bAvailable || bLogOnly; }

	/** A random variant of Name (null when unknown). */
	USoundBase* GetSound(FName Name) const;

	/** Plays a one-shot at Location (3D). Volume multiplies the sound's and its bus's volume. */
	void PlayAt(const UObject* WorldContextObject, FName Name, const FVector& Location, float Volume = 1.f, float PitchJitter = 0.05f);

	/** Plays a one-shot without position (interface, stingers). */
	void Play2D(const UObject* WorldContextObject, FName Name, float Volume = 1.f, float PitchJitter = 0.f);

	/** Starts a looping 2D sound (music, ambience) at zero volume, for the caller to fade in. */
	UAudioComponent* CreateLoop2D(const UObject* WorldContextObject, FName Name);

	/** A looping positional sound attached to Parent (fires, braziers). */
	UAudioComponent* AttachLoop(USceneComponent* Parent, FName Name, float Volume = 1.f);

	/** The bus volume (console variables sg.Audio.MusicVolume, ...AmbienceVolume, ...EffectsVolume, ...InterfaceVolume). */
	static float GetBusVolume(EShadowGodsAudioBus Bus);

	/** Length in seconds of Name's first variant (0 when unknown). */
	float GetDuration(FName Name) const;

private:
	struct FEntry
	{
		TArray<TObjectPtr<USoundBase>> Variants;
		EShadowGodsAudioBus Bus = EShadowGodsAudioBus::Effects;
		float Volume = 1.f;
		/** Which attenuation a positional play uses (index into Attenuations). */
		int32 Attenuation = 0;
	};

	void LogPlay(const TCHAR* How, FName Name, const FVector* Location, float Volume) const;
	const FEntry* Find(FName Name) const;

	TMap<FName, FEntry> Library;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> LoadedSounds;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundAttenuation>> Attenuations;

	bool bAvailable = false;
	bool bLogOnly = false;
};
