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

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_AggroState_Idle, "Combat.AggroState.Idle", "AI has not noticed any target.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_AggroState_Suspicious, "Combat.AggroState.Suspicious", "AI has partially perceived a target.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_AggroState_Engaged, "Combat.AggroState.Engaged", "AI is actively fighting a target.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(World_Eric_Cursed, "World.Eric.Cursed", "Set once the player learns King Eric carries a hidden curse from the last war against the gods.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(World_Eclipse_Approaching, "World.Eclipse.Approaching", "Set once the main-story eclipse countdown has been triggered.");
}
