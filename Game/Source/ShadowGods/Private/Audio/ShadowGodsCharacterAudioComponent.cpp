#include "Audio/ShadowGodsCharacterAudioComponent.h"
#include "Audio/ShadowGodsAudioSubsystem.h"
#include "Abilities/ShadowGodsNativeAbilities.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "ShadowGodsGameplayTags.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"

UShadowGodsCharacterAudioComponent::UShadowGodsCharacterAudioComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UShadowGodsCharacterAudioComponent* UShadowGodsCharacterAudioComponent::AddTo(AShadowGodsCharacterBase* InCharacter)
{
	const UShadowGodsAudioSubsystem* Audio = UShadowGodsAudioSubsystem::Get(InCharacter);
	if (!InCharacter || !Audio || !Audio->ShouldTrigger() || InCharacter->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}
	UShadowGodsCharacterAudioComponent* Component = NewObject<UShadowGodsCharacterAudioComponent>(InCharacter, TEXT("CharacterAudio"));
	Component->Character = InCharacter;
	Component->LastLocation = InCharacter->GetActorLocation();
	Component->RegisterComponent();
	InCharacter->OnHitFeedback.AddUObject(Component, &UShadowGodsCharacterAudioComponent::HandleHitFeedback);
	return Component;
}

UShadowGodsCharacterAudioComponent::FVoice UShadowGodsCharacterAudioComponent::MakeVoice(FName Archetype)
{
	FVoice Voice;
	const FString Id = Archetype.ToString();
	if (Id == TEXT("Enemy_Undead_Wight"))
	{
		Voice.HitSound = TEXT("Hit_Bone");
		Voice.DeathSound = TEXT("Death_Undead");
		Voice.EngageSound = TEXT("Groan_Undead");
	}
	else if (Id == TEXT("Enemy_Beastkin_Alpha"))
	{
		Voice.DeathSound = TEXT("Death_Beast");
		Voice.EngageSound = TEXT("Growl_Beast");
		Voice.bHeavy = true;
	}
	else if (Id == TEXT("Enemy_Barrow_Warden"))
	{
		Voice.HitSound = TEXT("Hit_Armor");
		Voice.DeathSound = TEXT("Death_Warden");
		Voice.EngageSound = TEXT("Groan_Undead");
		Voice.bHeavy = true;
	}
	else if (Id == TEXT("Enemy_Cultist_Warlock") || Id == TEXT("Class_Sorcerer"))
	{
		Voice.bCaster = true;
	}
	else if (Id == TEXT("Class_Warrior") || Id == TEXT("Class_Cleric"))
	{
		Voice.HitSound = TEXT("Hit_Armor");
	}
	return Voice;
}

void UShadowGodsCharacterAudioComponent::Play(FName Sound, float Volume, float PitchJitter, const FVector* At)
{
	UShadowGodsAudioSubsystem* Audio = UShadowGodsAudioSubsystem::Get(GetOwner());
	const AShadowGodsCharacterBase* Owner = Character.Get();
	if (Audio && Owner && !Sound.IsNone())
	{
		Audio->PlayAt(Owner, Sound, At ? *At : Owner->GetActorLocation(), Volume, PitchJitter);
	}
}

void UShadowGodsCharacterAudioComponent::HandleHitFeedback(AShadowGodsCharacterBase* Victim, EShadowGodsHitFeedback Kind, FVector From, AActor* Attacker)
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (!Victim || Now - LastHitSoundTime < 0.06)
	{
		return;
	}
	LastHitSoundTime = Now;
	const FVector At = Victim->GetActorLocation() + (From - Victim->GetActorLocation()).GetSafeNormal() * 40.f + FVector(0.f, 0.f, 40.f);
	const bool bShield = Victim->GetGuardTier() != EShadowGodsGuardTier::Weapon;

	switch (Kind)
	{
	case EShadowGodsHitFeedback::Blocked:
		Play(bShield ? TEXT("Block_Shield") : TEXT("Block_Weapon"), 1.f, 0.06f, &At);
		break;
	case EShadowGodsHitFeedback::PerfectBlock:
		Play(TEXT("Block_Perfect"), 1.f, 0.02f, &At);
		break;
	case EShadowGodsHitFeedback::GuardBreak:
		Play(TEXT("Guard_Break"), 1.f, 0.04f, &At);
		break;
	case EShadowGodsHitFeedback::Hit:
	default:
	{
		const AShadowGodsCharacterBase* Source = Cast<AShadowGodsCharacterBase>(Attacker);
		const bool bSpell = Source && MakeVoice(Source->GetArtArchetype()).bCaster;
		Play(bSpell ? FName(TEXT("Bolt_Impact")) : Voice.HitSound, 1.f, 0.07f, &At);
		break;
	}
	}
}

void UShadowGodsCharacterAudioComponent::TickFootsteps(float DeltaTime)
{
	AShadowGodsCharacterBase* Owner = Character.Get();
	const UCharacterMovementComponent* Movement = Owner ? Owner->GetCharacterMovement() : nullptr;
	if (!Movement)
	{
		return;
	}
	const FVector Location = Owner->GetActorLocation();
	const double Now = GetWorld()->GetTimeSeconds();

	const bool bFalling = Movement->IsFalling();
	if (bFalling && !bWasFalling)
	{
		FallStartTime = Now;
		if (Owner->GetVelocity().Z > 200.f)
		{
			Play(TEXT("Jump"));
		}
	}
	else if (!bFalling && bWasFalling && Now - FallStartTime > 0.35)
	{
		Play(TEXT("Land"));
		StrideProgress = 0.f;
	}
	bWasFalling = bFalling;

	// One step per stride walked on the ground. Strides lengthen with speed up to a run; the sprint's
	// faster run cycle (see UShadowGodsCharacterArtComponent) keeps them at a run's length.
	const float Speed = Owner->GetVelocity().Size2D();
	if (Movement->IsMovingOnGround() && Speed > 60.f && !Owner->HasGameplayTag(ShadowGodsGameplayTags::State_Dodging))
	{
		StrideProgress += FVector::Dist2D(Location, LastLocation);
		const float Stride = FMath::Clamp(Speed * 0.32f, 110.f, 170.f);
		if (StrideProgress >= Stride)
		{
			StrideProgress = FMath::Fmod(StrideProgress, Stride);
			const UShadowGodsSliceWorldSubsystem* Sites = UShadowGodsSliceWorldSubsystem::Get(Owner);
			const bool bStone = Sites && Sites->IsStoneUnderfoot(Location);
			const float Volume = Owner->IsSprinting() ? 1.25f : (Speed < 300.f ? 0.7f : 1.f);
			const FVector Foot = Location - FVector(0.f, 0.f, Owner->GetSimpleCollisionHalfHeight() * 0.9f);
			Play(bStone ? TEXT("Footstep_Stone") : TEXT("Footstep_Dirt"), Volume * (Voice.bHeavy ? 1.3f : 1.f), 0.08f, &Foot);
		}
	}
	else
	{
		StrideProgress = FMath::Min(StrideProgress, 60.f);
	}
	LastLocation = Location;
}

void UShadowGodsCharacterAudioComponent::TickPotions()
{
	// The local player's potions: the inventory count drops when one is drunk.
	const AShadowGodsCharacterBase* Owner = Character.Get();
	const AShadowGodsPlayerState* PlayerState = Owner && Owner->IsLocallyControlled() ? Owner->GetPlayerState<AShadowGodsPlayerState>() : nullptr;
	const UShadowGodsInventoryComponent* Inventory = PlayerState ? PlayerState->InventoryComponent : nullptr;
	if (!Inventory)
	{
		return;
	}
	const int32 Potions = Inventory->GetItemQuantity(UGA_DrinkPotion::PotionItemID);
	const int32 Tonics = Inventory->GetItemQuantity(TEXT("Item_StaminaTonic"));
	if ((LastPotions >= 0 && Potions < LastPotions) || (LastTonics >= 0 && Tonics < LastTonics))
	{
		Play(TEXT("Potion_Drink"), 1.f, 0.04f);
	}
	LastPotions = Potions;
	LastTonics = Tonics;
}

void UShadowGodsCharacterAudioComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AShadowGodsCharacterBase* Owner = Character.Get();
	if (!Owner || !GetWorld())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();

	const FName Archetype = Owner->GetArtArchetype();
	if (Archetype != VoiceArchetype)
	{
		VoiceArchetype = Archetype;
		Voice = MakeVoice(Archetype);
	}

	const bool bDead = Owner->IsDead();
	if (bDead != bWasDead)
	{
		bWasDead = bDead;
		if (bDead)
		{
			Play(Voice.DeathSound, 1.f, 0.03f);
		}
		LastHealth = Owner->GetHealth();
		LastLocation = Owner->GetActorLocation();
	}
	if (bDead)
	{
		return;
	}

	TickFootsteps(DeltaTime);
	TickPotions();

	// The swing sounds as the wind-up releases - when the blow actually lands. Casters charge
	// audibly during the wind-up instead and release a bolt.
	const bool bWindingUp = Owner->IsWindingUpAttack();
	if (bWindingUp && !bWasWindingUp && Voice.bCaster)
	{
		Play(TEXT("Cast_Charge"), 1.f, 0.04f);
	}
	else if (!bWindingUp && bWasWindingUp && Owner->HasGameplayTag(ShadowGodsGameplayTags::State_Attacking))
	{
		const bool bHeavy = Voice.bHeavy || Owner->TelegraphDuration >= 0.9f;
		Play(Voice.bCaster ? TEXT("Cast_Release") : (bHeavy ? TEXT("Swing_Heavy") : TEXT("Swing_Light")), 1.f, 0.06f);
	}
	bWasWindingUp = bWindingUp;

	const bool bDodging = Owner->HasGameplayTag(ShadowGodsGameplayTags::State_Dodging);
	if (bDodging && !bWasDodging)
	{
		Play(TEXT("Dodge"), 1.f, 0.06f);
	}
	bWasDodging = bDodging;

	const bool bStaggered = Owner->HasGameplayTag(ShadowGodsGameplayTags::State_Staggered);
	if (bStaggered && !bWasStaggered)
	{
		Play(TEXT("Stagger"), 1.f, 0.05f);
	}
	bWasStaggered = bStaggered;

	const bool bStealth = Owner->HasGameplayTag(ShadowGodsGameplayTags::State_Stealth);
	if (bStealth != bWasStealth)
	{
		Play(TEXT("ShadowStep"), bStealth ? 1.f : 0.6f, 0.04f);
	}
	bWasStealth = bStealth;

	if (Owner->IsEnraged() && !bWasEnraged)
	{
		Play(TEXT("Roar_Beast"), 1.f, 0.f);
		NextVoiceTime = Now + 8.0;
	}
	bWasEnraged = Owner->IsEnraged();

	// Creature voices: on noticing the player, then now and again while fighting.
	const bool bEngaged = Owner->HasGameplayTag(ShadowGodsGameplayTags::Combat_AggroState_Engaged);
	if (!Voice.EngageSound.IsNone())
	{
		if ((bEngaged && !bWasEngaged && Now >= NextVoiceTime - 4.0) || (bEngaged && Now >= NextVoiceTime))
		{
			Play(Voice.EngageSound, 1.f, 0.f);
			NextVoiceTime = Now + FMath::FRandRange(7.f, 14.f);
		}
	}
	bWasEngaged = bEngaged;

	// A heal (potion, prayer, shrine) of a tenth of the bar or more.
	const float Health = Owner->GetHealth();
	if (LastHealth >= 0.f && Health - LastHealth >= FMath::Max(8.f, Owner->GetMaxHealth() * 0.1f))
	{
		Play(TEXT("Heal"), 1.f, 0.03f);
	}
	LastHealth = Health;
}
