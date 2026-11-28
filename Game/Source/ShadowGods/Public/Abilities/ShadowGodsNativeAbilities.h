#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_MeleeStrike.h"
#include "Abilities/GA_RangedBolt.h"
#include "Abilities/GA_GuardStance.h"
#include "Abilities/GA_TargetedHeal.h"
#include "Abilities/GA_CombatAura.h"
#include "Abilities/GA_DivineWard.h"
#include "Abilities/GA_BeastformTransform.h"
#include "Abilities/GA_TemporaryFlight.h"
#include "Abilities/GA_ShortTeleportStealth.h"
#include "ShadowGodsNativeAbilities.generated.h"

/**
 * Native, pre-tuned subclasses of the generic ability classes - one per talent row in
 * DT_Talents.csv plus the enemy movesets. DT_Talents.csv references these by class path
 * (e.g. "/Script/ShadowGods.GA_War_HeavySlash"), so every talent works without Blueprint assets.
 * Numbers here are the balance baseline; see Game/Docs/balance-and-difficulty.md.
 */

// --- Warrior ---------------------------------------------------------------------------------

UCLASS()
class SHADOWGODS_API UGA_War_HeavySlash : public UGA_MeleeStrike
{
	GENERATED_BODY()
public:
	UGA_War_HeavySlash();
};

UCLASS()
class SHADOWGODS_API UGA_War_ShieldBlock : public UGA_GuardStance
{
	GENERATED_BODY()
public:
	UGA_War_ShieldBlock();
};

UCLASS()
class SHADOWGODS_API UGA_War_ShieldBash : public UGA_MeleeStrike
{
	GENERATED_BODY()
public:
	UGA_War_ShieldBash();
};

UCLASS()
class SHADOWGODS_API UGA_War_AuraOfFire : public UGA_CombatAura
{
	GENERATED_BODY()
public:
	UGA_War_AuraOfFire();
};

UCLASS()
class SHADOWGODS_API UGA_War_BeastformShift : public UGA_BeastformTransform
{
	GENERATED_BODY()
public:
	UGA_War_BeastformShift();
};

// --- Cleric ----------------------------------------------------------------------------------

UCLASS()
class SHADOWGODS_API UGA_Cle_SmiteEcho : public UGA_MeleeStrike
{
	GENERATED_BODY()
public:
	UGA_Cle_SmiteEcho();
};

UCLASS()
class SHADOWGODS_API UGA_Cle_LayOnHands : public UGA_TargetedHeal
{
	GENERATED_BODY()
public:
	UGA_Cle_LayOnHands();
};

UCLASS()
class SHADOWGODS_API UGA_Cle_AuraOfWater : public UGA_CombatAura
{
	GENERATED_BODY()
public:
	UGA_Cle_AuraOfWater();
};

UCLASS()
class SHADOWGODS_API UGA_Cle_Wings : public UGA_TemporaryFlight
{
	GENERATED_BODY()
public:
	UGA_Cle_Wings();
};

UCLASS()
class SHADOWGODS_API UGA_Cle_DivineIntervention : public UGA_DivineWard
{
	GENERATED_BODY()
public:
	UGA_Cle_DivineIntervention();
};

// --- Sorcerer / Rogue ------------------------------------------------------------------------

UCLASS()
class SHADOWGODS_API UGA_Sor_ArcaneBolt : public UGA_RangedBolt
{
	GENERATED_BODY()
public:
	UGA_Sor_ArcaneBolt();
};

UCLASS()
class SHADOWGODS_API UGA_Rog_TwinFang : public UGA_MeleeStrike
{
	GENERATED_BODY()
public:
	UGA_Rog_TwinFang();
};

UCLASS()
class SHADOWGODS_API UGA_Rog_ShadowStep : public UGA_ShortTeleportStealth
{
	GENERATED_BODY()
public:
	UGA_Rog_ShadowStep();
};

// --- Enemies ---------------------------------------------------------------------------------

/** Undead Wight: a slow, heavily telegraphed overhead slam. */
UCLASS()
class SHADOWGODS_API UGA_Enemy_WightSlam : public UGA_MeleeStrike
{
	GENERATED_BODY()
public:
	UGA_Enemy_WightSlam();
};

/** Beastkin Alpha: quick claw swipe. */
UCLASS()
class SHADOWGODS_API UGA_Enemy_BeastkinClaw : public UGA_MeleeStrike
{
	GENERATED_BODY()
public:
	UGA_Enemy_BeastkinClaw();
};

/** Beastkin Alpha: a long-reach lunging pounce, used to close distance. */
UCLASS()
class SHADOWGODS_API UGA_Enemy_BeastkinPounce : public UGA_MeleeStrike
{
	GENERATED_BODY()
public:
	UGA_Enemy_BeastkinPounce();
};

/** Cultist Warlock: the forbidden bolt (cast, then a sidesteppable sweep). */
UCLASS()
class SHADOWGODS_API UGA_Enemy_ForbiddenBolt : public UGA_RangedBolt
{
	GENERATED_BODY()
public:
	UGA_Enemy_ForbiddenBolt();
};

/** Cultist Warlock: a weak shove when cornered. */
UCLASS()
class SHADOWGODS_API UGA_Enemy_CultistShove : public UGA_MeleeStrike
{
	GENERATED_BODY()
public:
	UGA_Enemy_CultistShove();
};

/** Barrow Warden (Ashgrave Barrow's climax): a wide, slow cleave that can hit several targets. */
UCLASS()
class SHADOWGODS_API UGA_Enemy_WardenCleave : public UGA_MeleeStrike
{
	GENERATED_BODY()
public:
	UGA_Enemy_WardenCleave();
};

/** Barrow Warden: a faster stab to punish players who stay at mid range. */
UCLASS()
class SHADOWGODS_API UGA_Enemy_WardenThrust : public UGA_MeleeStrike
{
	GENERATED_BODY()
public:
	UGA_Enemy_WardenThrust();
};

// --- Shared ----------------------------------------------------------------------------------

/**
 * Drink a Healing Potion from the inventory. Takes PotionDrinkSeconds (interruptible by a
 * stagger, so healing mid-combo is a risk), then restores the difficulty's PotionHealFraction of
 * MaxHealth. Granted to every player character.
 */
UCLASS()
class SHADOWGODS_API UGA_DrinkPotion : public UGA_ShadowGodsBase
{
	GENERATED_BODY()
public:
	UGA_DrinkPotion();

	static const FName PotionItemID;

	virtual bool CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Potion")
	float PotionDrinkSeconds = 0.9f;

	/** The inventory item one use consumes. */
	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Potion")
	FName ConsumedItemID;

	/** Health restored as a fraction of MaxHealth; negative = the difficulty's potion strength. */
	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Potion")
	float HealthFraction = -1.f;

	/** Stamina restored as a fraction of MaxStamina. */
	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Potion")
	float StaminaFraction = 0.f;

private:
	UFUNCTION()
	void OnDrinkFinished();
};

/** Drink a Stamina Tonic: a quick swig that refills the stamina bar. Granted to every player. */
UCLASS()
class SHADOWGODS_API UGA_DrinkTonic : public UGA_DrinkPotion
{
	GENERATED_BODY()
public:
	UGA_DrinkTonic();

	static const FName TonicItemID;
};
