#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "ShadowGodsNativeEffects.generated.h"

/**
 * Native (C++) GameplayEffects for every effect the vertical slice needs. They are referenced
 * from the DataTable CSVs by class path (e.g. "/Script/ShadowGods.GE_ClassStart_Warrior"), so the
 * game runs without hand-authored Blueprint effect assets. A Blueprint child can still replace any
 * of them by pointing the CSV column at the Blueprint instead.
 */
UCLASS(Abstract)
class SHADOWGODS_API UGE_ShadowGodsNativeBase : public UGameplayEffect
{
	GENERATED_BODY()

protected:
	void AddModifier(const FGameplayAttribute& Attribute, EGameplayModOp::Type Op, float Magnitude);
	void AddSetByCallerModifier(const FGameplayAttribute& Attribute, EGameplayModOp::Type Op, const FGameplayTag& DataTag);
	void MakeDuration(float Seconds);
	void MakeInfinite();
};

/** Routes every hit through UExecCalc_Damage. The default DamageEffectClass of every attack ability. */
UCLASS()
class SHADOWGODS_API UGE_ShadowGodsDamage : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_ShadowGodsDamage();
};

/** Instant heal by the Data.Heal.Base set-by-caller magnitude. */
UCLASS()
class SHADOWGODS_API UGE_ShadowGodsHeal : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_ShadowGodsHeal();
};

/** Base for the per-class starting attribute effects (Instant, Override modifiers). */
UCLASS(Abstract)
class SHADOWGODS_API UGE_ClassStartBase : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
protected:
	void SetBaseStats(float MaxHealth, float MaxStamina, float MaxPoise, float MaxMana, float AttackPower, float Defense);
};

UCLASS()
class SHADOWGODS_API UGE_ClassStart_Warrior : public UGE_ClassStartBase
{
	GENERATED_BODY()
public:
	UGE_ClassStart_Warrior();
};
UCLASS()
class SHADOWGODS_API UGE_ClassStart_Cleric : public UGE_ClassStartBase
{
	GENERATED_BODY()
public:
	UGE_ClassStart_Cleric();
};
UCLASS()
class SHADOWGODS_API UGE_ClassStart_Sorcerer : public UGE_ClassStartBase
{
	GENERATED_BODY()
public:
	UGE_ClassStart_Sorcerer();
};
UCLASS()
class SHADOWGODS_API UGE_ClassStart_Rogue : public UGE_ClassStartBase
{
	GENERATED_BODY()
public:
	UGE_ClassStart_Rogue();
};

UCLASS()
class SHADOWGODS_API UGE_ClassStart_Sailor : public UGE_ClassStartBase
{
	GENERATED_BODY()
public:
	UGE_ClassStart_Sailor();
};

/**
 * Class_Captain's attribute effect, applied on promotion from Sailor (see
 * FST_ClassDefinition::PromotedFromClassID): an additive bonus on top of everything the Sailor
 * has earned, not a reset to base stats.
 */
UCLASS()
class SHADOWGODS_API UGE_Promotion_Captain : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Promotion_Captain();
};

/** Infinite-duration race stat modifiers (FST_RaceDefinition::StatModifierEffect). */
UCLASS()
class SHADOWGODS_API UGE_RaceMod_Human : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_RaceMod_Human();
};
UCLASS()
class SHADOWGODS_API UGE_RaceMod_Dwarf : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_RaceMod_Dwarf();
};
UCLASS()
class SHADOWGODS_API UGE_RaceMod_Halfling : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_RaceMod_Halfling();
};
UCLASS()
class SHADOWGODS_API UGE_RaceMod_Elf : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_RaceMod_Elf();
};

/** Timed buffs. Durations are overridden at runtime by the ability that applies them. */
UCLASS()
class SHADOWGODS_API UGE_Aura_Fire : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Aura_Fire();
};
UCLASS()
class SHADOWGODS_API UGE_Aura_Water : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Aura_Water();
};
UCLASS()
class SHADOWGODS_API UGE_Beastform_Buff : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Beastform_Buff();
};

/** Beastkin Alpha's "Fury Bestial" second phase. */
UCLASS()
class SHADOWGODS_API UGE_PhaseTwo_Beastkin : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_PhaseTwo_Beastkin();
};

/** Passive talents (FST_TalentDefinition::GrantedPassiveEffect). */
UCLASS()
class SHADOWGODS_API UGE_Talent_Acceleration : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Talent_Acceleration();
};
UCLASS()
class SHADOWGODS_API UGE_Talent_SpecialWeapon : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Talent_SpecialWeapon();
};
UCLASS()
class SHADOWGODS_API UGE_Talent_Unstoppable : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Talent_Unstoppable();
};
UCLASS()
class SHADOWGODS_API UGE_Talent_ShadowMantle : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Talent_ShadowMantle();
};

UCLASS()
class SHADOWGODS_API UGE_Talent_SeaLegs : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Talent_SeaLegs();
};

UCLASS()
class SHADOWGODS_API UGE_Talent_CaptainsPresence : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Talent_CaptainsPresence();
};

UCLASS()
class SHADOWGODS_API UGE_Talent_CommodoresFortune : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Talent_CommodoresFortune();
};

/** Equipment (FST_ItemDefinition::EquipEffect): infinite effects applied while the item is equipped. */
UCLASS()
class SHADOWGODS_API UGE_Item_ShortSword : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_ShortSword();
};
UCLASS()
class SHADOWGODS_API UGE_Item_Longsword : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_Longsword();
};
UCLASS()
class SHADOWGODS_API UGE_Item_KiteShield : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_KiteShield();
};
UCLASS()
class SHADOWGODS_API UGE_Item_Buckler : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_Buckler();
};
UCLASS()
class SHADOWGODS_API UGE_Item_ClericMace : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_ClericMace();
};
UCLASS()
class SHADOWGODS_API UGE_Item_HolySymbol : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_HolySymbol();
};
UCLASS()
class SHADOWGODS_API UGE_Item_ApprenticeStaff : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_ApprenticeStaff();
};
UCLASS()
class SHADOWGODS_API UGE_Item_SpellbookTome : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_SpellbookTome();
};
UCLASS()
class SHADOWGODS_API UGE_Item_RogueDaggers : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_RogueDaggers();
};
UCLASS()
class SHADOWGODS_API UGE_Item_LeatherArmor : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_LeatherArmor();
};
UCLASS()
class SHADOWGODS_API UGE_Item_ChainmailArmor : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_ChainmailArmor();
};
UCLASS()
class SHADOWGODS_API UGE_Item_ClothArmor : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_ClothArmor();
};

UCLASS()
class SHADOWGODS_API UGE_Item_Cutlass : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_Cutlass();
};

UCLASS()
class SHADOWGODS_API UGE_Item_FlintlockPistol : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_FlintlockPistol();
};

UCLASS()
class SHADOWGODS_API UGE_Item_SailorsJacket : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_SailorsJacket();
};

UCLASS()
class SHADOWGODS_API UGE_Item_CaptainsGreatcoat : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_CaptainsGreatcoat();
};

UCLASS()
class SHADOWGODS_API UGE_Item_AetherCharm : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Item_AetherCharm();
};

/**
 * Base of the generic stat effects: one Additive SetByCaller modifier per stat
 * (ShadowGodsItemEffects::GetStats, tags Data.Stat.*). ShadowGodsItemEffects sets every magnitude.
 */
UCLASS(Abstract)
class SHADOWGODS_API UGE_StatModifiersBase : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_StatModifiersBase();
};

/** DT_Items EquipStats: the one equipment effect for data-driven gear, infinite while the item is worn. */
UCLASS()
class SHADOWGODS_API UGE_Item_Stats : public UGE_StatModifiersBase
{
	GENERATED_BODY()
public:
	UGE_Item_Stats();
};

/** UseEffect Buff: a consumable's UseStats for its UseDurationSeconds (set on the spec). */
UCLASS()
class SHADOWGODS_API UGE_Consumable_Buff : public UGE_StatModifiersBase
{
	GENERATED_BODY()
public:
	UGE_Consumable_Buff();
};

/**
 * UseEffect HealOverTime: Data.Heal.Base health every second for the item's UseDurationSeconds
 * (set on the spec). The last tick lands as the effect ends.
 */
UCLASS()
class SHADOWGODS_API UGE_HealOverTime : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_HealOverTime();
};

/** Talent_Rog_PoisonBlade: 3 damage per second for 4 seconds. UGA_MeleeStrike caps it at 3 concurrent applications per target. */
UCLASS()
class SHADOWGODS_API UGE_Rogue_Poison : public UGE_ShadowGodsNativeBase
{
	GENERATED_BODY()
public:
	UGE_Rogue_Poison();
};
