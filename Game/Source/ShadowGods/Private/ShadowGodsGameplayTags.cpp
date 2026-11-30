#include "ShadowGodsGameplayTags.h"

namespace ShadowGodsGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Invulnerable, "State.Invulnerable", "Applied while the character cannot take damage (e.g. dodge i-frames).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Staggered, "State.Staggered", "Applied when accumulated poise damage breaks the character's poise threshold.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dead, "State.Dead", "Applied when Health reaches zero.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Attacking, "State.Attacking", "Blocks stamina regen and most other actions while an attack ability is active.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Blocking, "State.Blocking", "Applied while a guard-stance ability is held.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dodging, "State.Dodging", "Applied for the duration of a dodge roll.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Casting, "State.Casting", "Applied while a channelled/cast-time ability is active.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Attacking_Windup, "State.Attacking.Windup", "Applied during an attack's telegraphed wind-up, before the hit lands - the window in which a player can react.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Stealth, "State.Stealth", "Applied while a character is hidden from AI perception (e.g. Shadow Step).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Sprinting, "State.Sprinting", "Applied while a sprint is held: faster movement, draining stamina.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Yielded, "State.Yielded", "Applied when an enemy yields at its YieldHealthFraction: neutral and out of the fight for good, counted as defeated.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Interruptible, "Ability.Interruptible", "Asset tag on abilities that a stagger cancels (attacks, casts, heals).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Sprint, "Ability.Sprint", "Asset tag of the sprint ability; every other ability cancels it on activation.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_AggroState_Idle, "Combat.AggroState.Idle", "AI has not noticed any target.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_AggroState_Suspicious, "Combat.AggroState.Suspicious", "AI has partially perceived a target.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_AggroState_Engaged, "Combat.AggroState.Engaged", "AI is actively fighting a target.");

	// Set-by-Caller magnitude tags. These must be registered: RequestGameplayTag on an unknown
	// tag returns an invalid tag (and ensures), which silently zeroed all damage and healing.
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage_Base, "Data.Damage.Base", "Set-by-Caller: base health damage passed from an ability to ExecCalc_Damage.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage_PoiseBase, "Data.Damage.PoiseBase", "Set-by-Caller: base poise damage passed from an ability to ExecCalc_Damage.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Heal_Base, "Data.Heal.Base", "Set-by-Caller: heal amount passed from GA_TargetedHeal to its heal GameplayEffect.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage_Multiplier, "Data.Damage.Multiplier", "Set-by-Caller: final damage multiplier (difficulty scaling), defaults to 1.");

	// Set-by-Caller stat bonuses of the generic item effects (DT_Items EquipStats, Buff UseStats).
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_MaxHealth, "Data.Stat.MaxHealth", "Set-by-Caller: MaxHealth bonus of UGE_Item_Stats / UGE_Consumable_Buff.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_MaxStamina, "Data.Stat.MaxStamina", "Set-by-Caller: MaxStamina bonus of UGE_Item_Stats / UGE_Consumable_Buff.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_MaxPoise, "Data.Stat.MaxPoise", "Set-by-Caller: MaxPoise bonus of UGE_Item_Stats / UGE_Consumable_Buff.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_MaxMana, "Data.Stat.MaxMana", "Set-by-Caller: MaxMana bonus of UGE_Item_Stats / UGE_Consumable_Buff.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_AttackPower, "Data.Stat.AttackPower", "Set-by-Caller: AttackPower bonus of UGE_Item_Stats / UGE_Consumable_Buff.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_Defense, "Data.Stat.Defense", "Set-by-Caller: Defense bonus of UGE_Item_Stats / UGE_Consumable_Buff.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_MoveSpeedMultiplier, "Data.Stat.MoveSpeedMultiplier", "Set-by-Caller: MoveSpeedMultiplier bonus of UGE_Item_Stats / UGE_Consumable_Buff.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(World_Eric_Cursed, "World.Eric.Cursed", "Set once the player learns King Eric carries a hidden curse from the last war against the gods.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(World_Eclipse_Approaching, "World.Eclipse.Approaching", "Set once the main-story eclipse countdown has been triggered.");
}
