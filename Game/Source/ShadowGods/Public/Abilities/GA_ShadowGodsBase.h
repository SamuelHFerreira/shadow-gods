#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "GA_ShadowGodsBase.generated.h"

class AShadowGodsCharacterBase;

/**
 * Common base for every ShadowGods gameplay ability. InputID declares which local input slot
 * (see EShadowGodsAbilityInputID) this ability expects to be bound to when granted - read by
 * UShadowGodsProgressionSubsystem, not enforced here. ApplyDamageToTarget is the one shared
 * helper concrete attack abilities (UGA_MeleeStrike, UGA_RangedBolt) use to run damage through
 * UExecCalc_Damage via DamageEffectClass, so damage math lives in exactly one place.
 *
 * Costs and cooldowns are plain numbers rather than cost/cooldown GameplayEffects so the slice
 * needs no authored effect assets: stamina/mana are spent on commit, and the cooldown is tracked
 * per character and ability class.
 */
UCLASS(Abstract)
class SHADOWGODS_API UGA_ShadowGodsBase : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_ShadowGodsBase();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Input")
	EShadowGodsAbilityInputID InputID = EShadowGodsAbilityInputID::None;

	/** Spent on commit. Any positive stamina is enough to act (the Souls-like rule); the bar then empties. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Cost")
	float StaminaCost = 0.f;

	/** Spent on commit; the full amount must be available. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Cost")
	float ManaCost = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Cost")
	float CooldownSeconds = 0.f;

	/** AI selection hints. An AI only picks this ability when its target is within [AIMinRange, AIMaxRange]. AIMaxRange 0 = never picked by AI. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|AI")
	float AIMinRange = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|AI")
	float AIMaxRange = 0.f;

	/** Relative chance an AI picks this ability over its other in-range options. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|AI")
	float AIWeight = 1.f;

	/** Seconds until this ability is off cooldown for Character (0 when ready). */
	static float GetCooldownRemaining(const AShadowGodsCharacterBase* Character, TSubclassOf<UGameplayAbility> AbilityClass);

	virtual bool CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;
	virtual bool CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Combat")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	UFUNCTION(BlueprintCallable, Category = "ShadowGods|Combat")
	void ApplyDamageToTarget(AActor* TargetActor, float BaseDamage, float BasePoiseDamage) const;

	AShadowGodsCharacterBase* GetShadowGodsAvatar() const;

	/** True if the avatar is a player who has learned TalentID (passive talents that modify attacks). */
	bool AvatarHasTalent(FName TalentID) const;

	/**
	 * Picks what an attack should aim at: the AI controller's focus, the player's lock-on target,
	 * or else the nearest living hostile within MaxDistance and roughly in front (soft lock-on).
	 */
	AShadowGodsCharacterBase* FindAttackTarget(float MaxDistance, float MinFacingDot) const;

	/** Snaps the avatar's yaw towards Target. */
	void FaceActor(const AActor* Target) const;

	/** The avatar's difficulty-driven wind-up / recovery scales (1 for players). */
	float GetWindupScale() const;
	float GetRecoveryScale() const;

	/**
	 * Ends the ability - except on a predicting client. Timed abilities whose effect the server
	 * applies when a timer runs out (a potion, a heal cast, i-frames, a swing's hit) must not be
	 * ended by the client first: the client's replicated EndAbility would cancel the server's
	 * instance before the effect lands. The server's end replicates back to the client.
	 */
	UFUNCTION()
	void EndAbilityFromServer();

	/** Adds/removes State.Attacking.Windup (replicated) and the telegraph reach and duration on the avatar. */
	void SetTelegraph(bool bActive, float Reach, AActor* Target, float Duration = 0.f);

	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	bool bTelegraphActive = false;
};
