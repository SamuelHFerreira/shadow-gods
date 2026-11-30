#pragma once

#include "CoreMinimal.h"
#include "ActiveGameplayEffectHandle.h"
#include "AttributeSet.h"
#include "GameplayTagContainer.h"

class UAbilitySystemComponent;
struct FST_ItemDefinition;

/**
 * The generic item effects behind DT_Items' EquipStats and UseEffect / UseStats /
 * UseDurationSeconds columns: one SetByCaller GameplayEffect per kind (UGE_Item_Stats while worn,
 * UGE_Consumable_Buff and UGE_HealOverTime when used) instead of a native effect class per item.
 */
namespace ShadowGodsItemEffects
{
	/** A stat an EquipStats or Buff UseStats cell may name, its attribute and its SetByCaller tag. */
	struct FStat
	{
		FName Name;
		FGameplayAttribute Attribute;
		FGameplayTag DataTag;
	};

	/** Every stat, spelled as UShadowGodsCoreAttributeSet's attributes (MaxHealth ... MoveSpeedMultiplier). */
	SHADOWGODS_API const TArray<FStat>& GetStats();

	/** The stats' names, for ParseStats. */
	SHADOWGODS_API TArray<FName> GetStatNames();

	/** The vitals Heal, Restore and HealOverTime restore by fractions of their maximum: Health, Stamina, Mana, Poise. */
	SHADOWGODS_API TArray<FName> GetVitalNames();

	/**
	 * Parses "Name=Value;Name=Value" (spaces allowed; empty text is no stats). Every name must be one
	 * of AllowedNames and appear once, and every value must be a number. Anything else fails with
	 * OutError and leaves OutValues empty: a typo is reported, never half-applied.
	 */
	SHADOWGODS_API bool ParseStats(const FString& Text, const TArray<FName>& AllowedNames, TMap<FName, float>& OutValues, FString* OutError = nullptr);

	/** Checks a DT_Items row's EquipStats and use columns; false, with the reason, when they can't work. */
	SHADOWGODS_API bool ValidateItem(const FST_ItemDefinition& Item, FString& OutError);

	/** Server-only: applies Item's EquipStats through UGE_Item_Stats. An invalid handle when it has none (or they are invalid). */
	SHADOWGODS_API FActiveGameplayEffectHandle ApplyEquipStats(UAbilitySystemComponent& ASC, const FST_ItemDefinition& Item);

	/**
	 * Server-only: what using the consumable Item does (its UseEffect). PotionHealFraction is the
	 * difficulty's potion strength, used by a Heal without UseStats. False when Item has no valid use.
	 */
	SHADOWGODS_API bool ApplyUseEffect(UAbilitySystemComponent& ASC, const FST_ItemDefinition& Item, float PotionHealFraction);
}
