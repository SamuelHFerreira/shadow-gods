#pragma once

#include "NativeGameplayTags.h"

/**
 * Native gameplay tags used by ShadowGods combat/AI/world-state logic. Declared module-private
 * (no _API export) on purpose: only ShadowGods' own .cpp files reference these symbols directly.
 * Other modules (ShadowGodsUI, ShadowGodsControlPlaneClient) that need to check a tag do so via
 * the ability system component's public tag-query API (e.g. HasMatchingGameplayTag) using
 * FGameplayTag::RequestGameplayTag(FName(...)), which works across modules without linking
 * against these symbols.
 */
namespace ShadowGodsGameplayTags
{
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Invulnerable);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Staggered);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Attacking);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Blocking);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dodging);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Casting);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Attacking_Windup);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Stealth);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Sprinting);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Yielded);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Interruptible);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Sprint);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_AggroState_Idle);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_AggroState_Suspicious);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_AggroState_Engaged);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage_Base);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage_PoiseBase);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Heal_Base);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage_Multiplier);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Stat_MaxHealth);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Stat_MaxStamina);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Stat_MaxPoise);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Stat_MaxMana);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Stat_AttackPower);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Stat_Defense);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Stat_MoveSpeedMultiplier);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(World_Eric_Cursed);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(World_Eclipse_Approaching);
}
