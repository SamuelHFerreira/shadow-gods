#pragma once

#include "CoreMinimal.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "ShadowGodsEnemy_Undead.generated.h"

/**
 * Slow, high-poise undead - remnants of the last war against the gods (see GDD/bestiary.md).
 * Differentiation from other archetypes is otherwise data-driven (DefaultAttributesEffect on the
 * base class, BehaviorTreeAsset on its AI controller) rather than bespoke C++.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsEnemy_Undead : public AShadowGodsEnemyCharacterBase
{
	GENERATED_BODY()

public:
	AShadowGodsEnemy_Undead();
};
