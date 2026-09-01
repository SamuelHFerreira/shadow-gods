#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "ShadowGodsCoreAttributeSet.generated.h"

#define SHADOWGODS_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

/**
 * Shared attribute set for players and enemies (kept as ONE set for the vertical slice rather
 * than splitting Core/Combat - see GDD non-goals). Health/Stamina/Poise/Mana implement the
 * Souls-like combat loop described in the approved plan; AttackPower/Defense feed
 * UExecCalc_Damage; IncomingDamage/IncomingPoiseDamage are meta attributes, never replicated,
 * used only as the execution calculation's output target.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsCoreAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UShadowGodsCoreAttributeSet();

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Health, Category = "Health")
	FGameplayAttributeData Health;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "Health")
	FGameplayAttributeData MaxHealth;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, MaxHealth)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Stamina, Category = "Stamina")
	FGameplayAttributeData Stamina;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, Stamina)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxStamina, Category = "Stamina")
	FGameplayAttributeData MaxStamina;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, MaxStamina)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Poise, Category = "Poise")
	FGameplayAttributeData Poise;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, Poise)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxPoise, Category = "Poise")
	FGameplayAttributeData MaxPoise;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, MaxPoise)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Mana, Category = "Mana")
	FGameplayAttributeData Mana;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, Mana)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxMana, Category = "Mana")
	FGameplayAttributeData MaxMana;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, MaxMana)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MoveSpeedMultiplier, Category = "Movement")
	FGameplayAttributeData MoveSpeedMultiplier;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, MoveSpeedMultiplier)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_AttackPower, Category = "Combat")
	FGameplayAttributeData AttackPower;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, AttackPower)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Defense, Category = "Combat")
	FGameplayAttributeData Defense;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, Defense)

	/** Meta attribute: transient target of UExecCalc_Damage, never replicated, never read outside PostGameplayEffectExecute. */
	UPROPERTY(BlueprintReadOnly, Category = "Meta")
	FGameplayAttributeData IncomingDamage;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, IncomingDamage)

	UPROPERTY(BlueprintReadOnly, Category = "Meta")
	FGameplayAttributeData IncomingPoiseDamage;
	SHADOWGODS_ATTRIBUTE_ACCESSORS(UShadowGodsCoreAttributeSet, IncomingPoiseDamage)

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

protected:
	UFUNCTION() void OnRep_Health(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_Stamina(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MaxStamina(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_Poise(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MaxPoise(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_Mana(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MaxMana(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MoveSpeedMultiplier(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_AttackPower(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_Defense(const FGameplayAttributeData& OldValue);
};
