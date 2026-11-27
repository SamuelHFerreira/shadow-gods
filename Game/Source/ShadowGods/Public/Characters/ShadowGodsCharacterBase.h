#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "ShadowGodsCharacterBase.generated.h"

class UAbilitySystemComponent;
class UShadowGodsCoreAttributeSet;
class UGameplayAbility;

/**
 * Base for every character in the game, player and enemy alike. Owns the UAbilitySystemComponent
 * directly (not the PlayerState) - a deliberate departure from the "Lyra minion pattern" because
 * Souls-like games don't recreate a pawn on death, so the usual justification for putting the ASC
 * on PlayerState doesn't apply here, and sharing one base lets enemies reuse the exact same
 * combat/attribute plumbing as players.
 */
UCLASS(Abstract)
class SHADOWGODS_API AShadowGodsCharacterBase : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AShadowGodsCharacterBase();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UFUNCTION(BlueprintPure, Category = "ShadowGods|Combat")
	bool IsDead() const;

	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|Abilities")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|Abilities")
	TObjectPtr<UShadowGodsCoreAttributeSet> CoreAttributes;

	/** Granted to every character at spawn - see EShadowGodsAbilityInputID::Dodge. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Abilities")
	TSubclassOf<UGameplayAbility> DodgeAbilityClass;

	/** Safe to call more than once; only the first authoritative call grants startup abilities. */
	void InitializeAbilityActorInfo();

private:
	void GrantDodgeAbility();

	bool bAbilitiesInitialized = false;
};
