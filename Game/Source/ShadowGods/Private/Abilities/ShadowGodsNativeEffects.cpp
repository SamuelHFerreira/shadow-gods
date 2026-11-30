#include "Abilities/ShadowGodsNativeEffects.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Abilities/ExecCalc_Damage.h"
#include "Items/ShadowGodsItemEffects.h"
#include "ShadowGodsGameplayTags.h"

using UAttrs = UShadowGodsCoreAttributeSet;

void UGE_ShadowGodsNativeBase::AddModifier(const FGameplayAttribute& Attribute, EGameplayModOp::Type Op, float Magnitude)
{
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = Attribute;
	Modifier.ModifierOp = Op;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(Magnitude));
}

void UGE_ShadowGodsNativeBase::AddSetByCallerModifier(const FGameplayAttribute& Attribute, EGameplayModOp::Type Op, const FGameplayTag& DataTag)
{
	FSetByCallerFloat SetByCaller;
	SetByCaller.DataTag = DataTag;

	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = Attribute;
	Modifier.ModifierOp = Op;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(SetByCaller);
}

void UGE_ShadowGodsNativeBase::MakeDuration(float Seconds)
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(Seconds));
}

void UGE_ShadowGodsNativeBase::MakeInfinite()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
}

UGE_ShadowGodsDamage::UGE_ShadowGodsDamage()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayEffectExecutionDefinition& Execution = Executions.AddDefaulted_GetRef();
	Execution.CalculationClass = UExecCalc_Damage::StaticClass();
}

UGE_ShadowGodsHeal::UGE_ShadowGodsHeal()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	AddSetByCallerModifier(UAttrs::GetHealthAttribute(), EGameplayModOp::Additive, ShadowGodsGameplayTags::Data_Heal_Base);
}

void UGE_ClassStartBase::SetBaseStats(float MaxHealth, float MaxStamina, float MaxPoise, float MaxMana, float AttackPower, float Defense)
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	// Max values first so the current-value overrides below are not clamped to the old maximum.
	AddModifier(UAttrs::GetMaxHealthAttribute(), EGameplayModOp::Override, MaxHealth);
	AddModifier(UAttrs::GetMaxStaminaAttribute(), EGameplayModOp::Override, MaxStamina);
	AddModifier(UAttrs::GetMaxPoiseAttribute(), EGameplayModOp::Override, MaxPoise);
	AddModifier(UAttrs::GetMaxManaAttribute(), EGameplayModOp::Override, MaxMana);
	AddModifier(UAttrs::GetHealthAttribute(), EGameplayModOp::Override, MaxHealth);
	AddModifier(UAttrs::GetStaminaAttribute(), EGameplayModOp::Override, MaxStamina);
	AddModifier(UAttrs::GetPoiseAttribute(), EGameplayModOp::Override, MaxPoise);
	AddModifier(UAttrs::GetManaAttribute(), EGameplayModOp::Override, MaxMana);
	AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Override, AttackPower);
	AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Override, Defense);
}

// Base stats per class (GDD/classes-and-talents.md): Warrior is the sturdy frontliner, Cleric
// trades some toughness for mana-fuelled healing, Sorcerer is fragile, Rogue has the most stamina.
// Base stats are the character *without* gear; each class's starting kit (DT_Classes.csv) adds its
// item effects on top, so a fresh character has: Warrior AP 8 / Def 6 / Poise 70, Cleric AP 6 /
// Def 5 / Mana 60, Sorcerer AP 6 / Def 2 / Mana 100, Rogue AP 7 / Def 4.
UGE_ClassStart_Warrior::UGE_ClassStart_Warrior() { SetBaseStats(160.f, 110.f, 60.f, 0.f, 5.f, 1.f); }
UGE_ClassStart_Cleric::UGE_ClassStart_Cleric() { SetBaseStats(135.f, 100.f, 55.f, 40.f, 3.f, 2.f); }
UGE_ClassStart_Sorcerer::UGE_ClassStart_Sorcerer() { SetBaseStats(100.f, 90.f, 35.f, 80.f, 3.f, 1.f); }
UGE_ClassStart_Rogue::UGE_ClassStart_Rogue() { SetBaseStats(125.f, 125.f, 55.f, 0.f, 4.f, 3.f); }
// Sailor: between the Rogue and the Warrior - a fresh Sailor has AP 8 / Def 4 with the cutlass,
// pistol and jacket.
UGE_ClassStart_Sailor::UGE_ClassStart_Sailor() { SetBaseStats(140.f, 120.f, 55.f, 0.f, 4.f, 2.f); }

UGE_Promotion_Captain::UGE_Promotion_Captain()
{
	MakeInfinite();
	AddModifier(UAttrs::GetMaxHealthAttribute(), EGameplayModOp::Additive, 25.f);
	AddModifier(UAttrs::GetMaxStaminaAttribute(), EGameplayModOp::Additive, 10.f);
	AddModifier(UAttrs::GetMaxPoiseAttribute(), EGameplayModOp::Additive, 15.f);
	AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 2.f);
	AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 1.f);
}

// Move-speed differences come from FST_RaceDefinition::BaseMoveSpeedMultiplier, not from here.
UGE_RaceMod_Human::UGE_RaceMod_Human()
{
	MakeInfinite();
}

UGE_RaceMod_Dwarf::UGE_RaceMod_Dwarf()
{
	MakeInfinite();
	AddModifier(UAttrs::GetMaxPoiseAttribute(), EGameplayModOp::Additive, 20.f);
	AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 2.f);
}

UGE_RaceMod_Halfling::UGE_RaceMod_Halfling()
{
	MakeInfinite();
	AddModifier(UAttrs::GetMaxHealthAttribute(), EGameplayModOp::Additive, -15.f);
	AddModifier(UAttrs::GetMaxStaminaAttribute(), EGameplayModOp::Additive, 10.f);
}

UGE_RaceMod_Elf::UGE_RaceMod_Elf()
{
	MakeInfinite();
	AddModifier(UAttrs::GetMaxManaAttribute(), EGameplayModOp::Additive, 20.f);
	AddModifier(UAttrs::GetMaxPoiseAttribute(), EGameplayModOp::Additive, -10.f);
}

UGE_Aura_Fire::UGE_Aura_Fire()
{
	MakeDuration(8.f);
	AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 10.f);
}

UGE_Aura_Water::UGE_Aura_Water()
{
	MakeDuration(10.f);
	Period = FScalableFloat(1.f);
	bExecutePeriodicEffectOnApplication = true;
	AddModifier(UAttrs::GetHealthAttribute(), EGameplayModOp::Additive, 5.f);
}

UGE_Beastform_Buff::UGE_Beastform_Buff()
{
	MakeDuration(12.f);
	AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 15.f);
	AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 4.f);
	AddModifier(UAttrs::GetMoveSpeedMultiplierAttribute(), EGameplayModOp::Additive, 0.2f);
}

UGE_PhaseTwo_Beastkin::UGE_PhaseTwo_Beastkin()
{
	MakeInfinite();
	AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 8.f);
	AddModifier(UAttrs::GetMoveSpeedMultiplierAttribute(), EGameplayModOp::Additive, 0.35f);
}

UGE_Talent_Acceleration::UGE_Talent_Acceleration()
{
	MakeInfinite();
	AddModifier(UAttrs::GetMoveSpeedMultiplierAttribute(), EGameplayModOp::Additive, 0.1f);
	AddModifier(UAttrs::GetMaxStaminaAttribute(), EGameplayModOp::Additive, 15.f);
}

UGE_Talent_SpecialWeapon::UGE_Talent_SpecialWeapon()
{
	MakeInfinite();
	AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 6.f);
}

UGE_Talent_Unstoppable::UGE_Talent_Unstoppable()
{
	MakeInfinite();
	AddModifier(UAttrs::GetMaxPoiseAttribute(), EGameplayModOp::Additive, 35.f);
}

UGE_Talent_ShadowMantle::UGE_Talent_ShadowMantle()
{
	MakeInfinite();
	AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 3.f);
}

UGE_Talent_SeaLegs::UGE_Talent_SeaLegs()
{
	MakeInfinite();
	AddModifier(UAttrs::GetMoveSpeedMultiplierAttribute(), EGameplayModOp::Additive, 0.08f);
	AddModifier(UAttrs::GetMaxStaminaAttribute(), EGameplayModOp::Additive, 20.f);
	AddModifier(UAttrs::GetMaxPoiseAttribute(), EGameplayModOp::Additive, 10.f);
}

UGE_Talent_CaptainsPresence::UGE_Talent_CaptainsPresence()
{
	MakeInfinite();
	AddModifier(UAttrs::GetMaxHealthAttribute(), EGameplayModOp::Additive, 20.f);
	AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 2.f);
}

UGE_Talent_CommodoresFortune::UGE_Talent_CommodoresFortune()
{
	MakeInfinite();
	AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 6.f);
	AddModifier(UAttrs::GetMaxStaminaAttribute(), EGameplayModOp::Additive, 15.f);
}

// --- Equipment ---------------------------------------------------------------------------------

UGE_Item_ShortSword::UGE_Item_ShortSword() { MakeInfinite(); AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 2.f); }
UGE_Item_Longsword::UGE_Item_Longsword() { MakeInfinite(); AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 3.f); }
UGE_Item_ClericMace::UGE_Item_ClericMace() { MakeInfinite(); AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 3.f); }
UGE_Item_ApprenticeStaff::UGE_Item_ApprenticeStaff() { MakeInfinite(); AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 3.f); }
UGE_Item_RogueDaggers::UGE_Item_RogueDaggers() { MakeInfinite(); AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 3.f); }

UGE_Item_KiteShield::UGE_Item_KiteShield()
{
	MakeInfinite();
	AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 2.f);
	AddModifier(UAttrs::GetMaxPoiseAttribute(), EGameplayModOp::Additive, 10.f);
}

UGE_Item_Buckler::UGE_Item_Buckler()
{
	MakeInfinite();
	AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 1.f);
	AddModifier(UAttrs::GetMaxPoiseAttribute(), EGameplayModOp::Additive, 5.f);
}

UGE_Item_HolySymbol::UGE_Item_HolySymbol() { MakeInfinite(); AddModifier(UAttrs::GetMaxManaAttribute(), EGameplayModOp::Additive, 20.f); }
UGE_Item_SpellbookTome::UGE_Item_SpellbookTome() { MakeInfinite(); AddModifier(UAttrs::GetMaxManaAttribute(), EGameplayModOp::Additive, 20.f); }

UGE_Item_ClothArmor::UGE_Item_ClothArmor() { MakeInfinite(); AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 1.f); }
UGE_Item_LeatherArmor::UGE_Item_LeatherArmor() { MakeInfinite(); AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 2.f); }
UGE_Item_ChainmailArmor::UGE_Item_ChainmailArmor() { MakeInfinite(); AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 3.f); }

UGE_Item_Cutlass::UGE_Item_Cutlass() { MakeInfinite(); AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 3.f); }
UGE_Item_FlintlockPistol::UGE_Item_FlintlockPistol()
{
	MakeInfinite();
	AddModifier(UAttrs::GetAttackPowerAttribute(), EGameplayModOp::Additive, 1.f);
	AddModifier(UAttrs::GetMaxStaminaAttribute(), EGameplayModOp::Additive, 5.f);
}
UGE_Item_SailorsJacket::UGE_Item_SailorsJacket() { MakeInfinite(); AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 2.f); }
UGE_Item_CaptainsGreatcoat::UGE_Item_CaptainsGreatcoat()
{
	MakeInfinite();
	AddModifier(UAttrs::GetDefenseAttribute(), EGameplayModOp::Additive, 4.f);
	AddModifier(UAttrs::GetMaxHealthAttribute(), EGameplayModOp::Additive, 10.f);
}
UGE_Item_AetherCharm::UGE_Item_AetherCharm()
{
	MakeInfinite();
	AddModifier(UAttrs::GetMaxStaminaAttribute(), EGameplayModOp::Additive, 15.f);
	AddModifier(UAttrs::GetMaxPoiseAttribute(), EGameplayModOp::Additive, 5.f);
}

// --- Generic item effects (ShadowGodsItemEffects) ---------------------------------------------

UGE_StatModifiersBase::UGE_StatModifiersBase()
{
	for (const ShadowGodsItemEffects::FStat& Stat : ShadowGodsItemEffects::GetStats())
	{
		AddSetByCallerModifier(Stat.Attribute, EGameplayModOp::Additive, Stat.DataTag);
	}
}

UGE_Item_Stats::UGE_Item_Stats()
{
	MakeInfinite();
}

UGE_Consumable_Buff::UGE_Consumable_Buff()
{
	MakeDuration(1.f);
}

UGE_HealOverTime::UGE_HealOverTime()
{
	MakeDuration(1.f);
	Period = FScalableFloat(1.f);
	bExecutePeriodicEffectOnApplication = false;
	AddSetByCallerModifier(UAttrs::GetHealthAttribute(), EGameplayModOp::Additive, ShadowGodsGameplayTags::Data_Heal_Base);
}

UGE_Rogue_Poison::UGE_Rogue_Poison()
{
	MakeDuration(4.f);
	Period = FScalableFloat(1.f);
	bExecutePeriodicEffectOnApplication = false;
	// Through the IncomingDamage meta attribute, so poison kills credit the Rogue like any hit.
	AddModifier(UAttrs::GetIncomingDamageAttribute(), EGameplayModOp::Additive, 3.f);
}
