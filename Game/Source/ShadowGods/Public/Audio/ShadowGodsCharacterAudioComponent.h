#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "ShadowGodsCharacterAudioComponent.generated.h"

/**
 * A character's sounds (UShadowGodsAudioSubsystem), driven like the art layer by replicated state,
 * so every client hears the same fight: footsteps by distance walked (stone or dirt by area),
 * jumps and landings, the swing (or a caster's charge and release) timed to the attack's release,
 * dodges, staggers, deaths, the replicated hit outcome (flesh, armour or bone; shield or weapon
 * block; perfect block; guard break), creature voices when an enemy engages or enrages, heals, and
 * the local player's potions. Client-side only.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsCharacterAudioComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShadowGodsCharacterAudioComponent();

	/** Adds the component when sound is available (or -SGAudioLog); returns null otherwise. */
	static UShadowGodsCharacterAudioComponent* AddTo(AShadowGodsCharacterBase* Character);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** How this character sounds, from its class or enemy id. */
	struct FVoice
	{
		FName HitSound = TEXT("Hit_Flesh");
		FName DeathSound = TEXT("BodyFall");
		FName EngageSound;
		bool bCaster = false;
		bool bHeavy = false;
	};
	static FVoice MakeVoice(FName Archetype);

	void HandleHitFeedback(AShadowGodsCharacterBase* Victim, EShadowGodsHitFeedback Kind, FVector From, AActor* Attacker);
	void Play(FName Sound, float Volume = 1.f, float PitchJitter = 0.05f, const FVector* At = nullptr);
	void TickFootsteps(float DeltaTime);
	void TickPotions();

	TWeakObjectPtr<AShadowGodsCharacterBase> Character;
	FVoice Voice;
	FName VoiceArchetype;

	FVector LastLocation = FVector::ZeroVector;
	float StrideProgress = 0.f;
	bool bWasFalling = false;
	double FallStartTime = 0.0;
	bool bWasWindingUp = false;
	bool bWasDodging = false;
	bool bWasStaggered = false;
	bool bWasDead = false;
	bool bWasEnraged = false;
	bool bWasEngaged = false;
	bool bWasStealth = false;
	float LastHealth = -1.f;
	double LastHitSoundTime = -10.0;
	double NextVoiceTime = 0.0;
	int32 LastPotions = -1;
	int32 LastTonics = -1;
};
