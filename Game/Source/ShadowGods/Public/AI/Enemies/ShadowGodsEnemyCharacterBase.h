#pragma once

#include "CoreMinimal.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "GameplayTagContainer.h"
#include "ShadowGodsEnemyCharacterBase.generated.h"

class UGameplayEffect;

/**
 * Base for every enemy archetype. DefaultAttributesEffect is this enemy's equivalent of a
 * player's FST_ClassDefinition::StartingAttributesEffect - applied once at BeginPlay so each
 * archetype's HP/damage/poise come from a data-authored GameplayEffect, not hardcoded C++.
 */
UCLASS(Abstract)
class SHADOWGODS_API AShadowGodsEnemyCharacterBase : public AShadowGodsCharacterBase
{
	GENERATED_BODY()

public:
	AShadowGodsEnemyCharacterBase();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Enemy")
	FText EnemyDisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Enemy")
	TSubclassOf<UGameplayEffect> DefaultAttributesEffect;

protected:
	virtual void BeginPlay() override;

private:
	void HandleDeathTagChanged(const FGameplayTag Tag, int32 NewCount);
};
