#pragma once

#include "CoreMinimal.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "ShadowGodsEnemy_CultistCaster.generated.h"

/**
 * Ranged caster practising forbidden magic (see GDD/bestiary.md and the source lore's "Magias
 * proibidas"). Its attack is BP_GA_Enemy_ForbiddenBolt, a Blueprint child of the shared
 * UGA_RangedBolt - kiting/telegraphing behaviour lives in its Behavior Tree
 * (Game/Docs/behavior-trees-spec.md: BT_CultistCaster's BTTask_MaintainRange), not in C++.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsEnemy_CultistCaster : public AShadowGodsEnemyCharacterBase
{
	GENERATED_BODY()

public:
	AShadowGodsEnemy_CultistCaster();
};
