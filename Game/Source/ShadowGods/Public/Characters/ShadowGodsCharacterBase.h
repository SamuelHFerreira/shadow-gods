#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "GameplayTagContainer.h"
#include "ShadowGodsCharacterBase.generated.h"

class UAbilitySystemComponent;
class UShadowGodsCoreAttributeSet;
class UGameplayAbility;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UShadowGodsCharacterArtComponent;
class AShadowGodsCharacterBase;
struct FOnAttributeChangeData;

UENUM(BlueprintType)
enum class EShadowGodsTeam : uint8
{
	Neutral,
	Players,
	Monsters
};

/** How well a raised guard protects: decided by what the character holds (GetGuardTier). */
UENUM(BlueprintType)
enum class EShadowGodsGuardTier : uint8
{
	/** Parrying with a weapon or staff: half the damage still gets through. */
	Weapon,
	/** A small shield. */
	Buckler,
	/** A full shield: the best guard. */
	Shield
};

/** What happened when a hit reached a character, for sounds and impact effects on every client. */
UENUM(BlueprintType)
enum class EShadowGodsHitFeedback : uint8
{
	Hit,
	Blocked,
	/** The guard went up just before the hit: nothing gets through. */
	PerfectBlock,
	/** The guard was raised but stamina ran out: the hit lands in full. */
	GuardBreak
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FShadowGodsCharacterDiedSignature, AShadowGodsCharacterBase* /*Victim*/, AActor* /*Killer*/);
DECLARE_MULTICAST_DELEGATE_FourParams(FShadowGodsHitFeedbackSignature, AShadowGodsCharacterBase* /*Victim*/, EShadowGodsHitFeedback /*Kind*/, FVector /*From*/, AActor* /*Attacker, may be null*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FShadowGodsCharacterDamagedSignature, AShadowGodsCharacterBase* /*Victim*/, AActor* /*Instigator*/, float /*Damage*/);

/**
 * Base for every character in the game, player and enemy alike. Owns the UAbilitySystemComponent
 * directly (not the PlayerState) - a deliberate departure from the "Lyra minion pattern" because
 * Souls-like games don't recreate a pawn on death, so the usual justification for putting the ASC
 * on PlayerState doesn't apply here, and sharing one base lets enemies reuse the exact same
 * combat/attribute plumbing as players.
 *
 * Also owns the shared Souls-like resource loop (stamina/poise/mana regeneration, movement slowdown
 * while attacking or blocking) and placeholder blockout visuals built from engine basic shapes, so
 * the game is playable and readable before character art exists.
 */
UCLASS(Abstract)
class SHADOWGODS_API AShadowGodsCharacterBase : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AShadowGodsCharacterBase();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "ShadowGods|Combat")
	bool IsDead() const;

	UFUNCTION(BlueprintPure, Category = "ShadowGods|Combat")
	EShadowGodsTeam GetTeam() const { return Team; }

	/** True for living characters on an opposing team. Neutral actors are never hostile. */
	bool IsHostileTo(const AActor* Other) const;

	/** True while an attack is in its telegraphed wind-up (State.Attacking.Windup). */
	UFUNCTION(BlueprintPure, Category = "ShadowGods|Combat")
	bool IsWindingUpAttack() const;

	bool HasGameplayTag(const FGameplayTag& Tag) const;

	float GetHealth() const;
	float GetMaxHealth() const;
	float GetHealthFraction() const;
	float GetStamina() const;
	float GetMaxStamina() const;
	float GetPoise() const;
	float GetMaxPoise() const;
	float GetMana() const;
	float GetMaxMana() const;

	/** Server-only. Refills Health, Stamina, Poise and Mana to their maximums. */
	void RestoreVitals();

	/** Server-only. Called by UShadowGodsCoreAttributeSet when Health reaches zero. */
	virtual void HandleDeath(AActor* Killer);

	/** Server-only. Clears the dead state, restores vitals and re-enables movement/collision. */
	virtual void Revive();

	/** Server-only. Called by UShadowGodsCoreAttributeSet after health damage is applied. */
	virtual void HandleDamageTaken(AActor* DamageInstigator, float Damage);

	/** Server-only. Called by UShadowGodsCoreAttributeSet when poise breaks. */
	virtual void HandleStaggered();

	/** The guard this character raises (players: by the off-hand item they carry). */
	virtual EShadowGodsGuardTier GetGuardTier() const { return EShadowGodsGuardTier::Weapon; }

	/**
	 * Server-only, called by the guard ability. A guard raised after it has been down for a moment
	 * opens a perfect-block window (difficulty-dependent); re-raising it at once does not, so
	 * tapping block repeatedly is no substitute for timing.
	 */
	void NotifyGuardRaised();
	void NotifyGuardLowered();

	/** Server-only: true while a hit landing now would be a perfect block. */
	bool IsInPerfectBlockWindow() const;

	/**
	 * Server-only: tells every client how a hit from From resolved (block, perfect block, guard
	 * break, plain hit) so they can play the matching sound and spark. At most one report per frame.
	 */
	void ReportHitFeedback(EShadowGodsHitFeedback Kind, AActor* From);

	/** Client-side (and listen server / standalone): fired for every ReportHitFeedback. */
	FShadowGodsHitFeedbackSignature OnHitFeedback;

	bool IsSprinting() const;

	/** Multiplies the final damage of every hit this character deals (difficulty scaling for enemies). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Combat")
	float OutgoingDamageMultiplier = 1.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Combat")
	float OutgoingPoiseDamageMultiplier = 1.f;

	/** Scales attack wind-up / recovery durations (difficulty scaling for enemies). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Combat")
	float AttackWindupScale = 1.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Combat")
	float AttackRecoveryScale = 1.f;

	/** Reach of the attack currently winding up, so players (and the autoplay bot) can judge spacing. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Combat")
	float TelegraphReach = 0.f;

	/** How long the current wind-up lasts, so every client can time the attack animation's impact to the hit. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Combat")
	float TelegraphDuration = 0.f;

	/** Which look the art layer dresses this character in: a class or enemy id (UShadowGodsCharacterArtComponent). */
	virtual FName GetArtArchetype() const { return ArtArchetypeOverride; }
	virtual FName GetArtRace() const { return ArtRaceOverride; }

	/** Forces a look regardless of class/enemy id (the art review lineup). */
	FName ArtArchetypeOverride;
	FName ArtRaceOverride;

	/** True in an enraged second phase (tints the dressed look). */
	virtual bool IsEnraged() const { return false; }

	/** The actor the current attack is aimed at, if any. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Combat")
	TObjectPtr<AActor> TelegraphTarget;

	/** Extra movement speed multiplier set by AI (e.g. sprinting after a kiting target). */
	float AISpeedMultiplier = 1.f;

	/** Server time of the last hit this character received. Used for poise regeneration. */
	double LastPoiseDamageTime = -1000.0;

	FShadowGodsCharacterDiedSignature OnDied;
	FShadowGodsCharacterDamagedSignature OnDamaged;

	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|Abilities")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|Abilities")
	TObjectPtr<UShadowGodsCoreAttributeSet> CoreAttributes;

	/** Granted to every character at spawn - see EShadowGodsAbilityInputID::Dodge. Defaults to UGA_Dodge. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Abilities")
	TSubclassOf<UGameplayAbility> DodgeAbilityClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Combat")
	EShadowGodsTeam Team = EShadowGodsTeam::Neutral;

	/** Walk speed before MoveSpeedMultiplier and action slowdowns. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Movement")
	float BaseWalkSpeed = 500.f;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Regen")
	float StaminaRegenPerSecond = 40.f;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Regen")
	float StaminaRegenDelaySeconds = 0.7f;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Regen")
	float PoiseRegenPerSecond = 30.f;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Regen")
	float PoiseRegenDelaySeconds = 2.5f;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Regen")
	float ManaRegenPerSecond = 3.f;

	/** Sprinting (State.Sprinting) multiplies the walk speed by this and drains stamina while moving. */
	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Movement")
	float SprintSpeedMultiplier = 1.6f;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Movement")
	float SprintStaminaPerSecond = 16.f;

	/** Placeholder visuals (engine basic shapes) until character art exists - see GDD non-goals. */
	UPROPERTY(VisibleAnywhere, Category = "ShadowGods|Visual")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "ShadowGods|Visual")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	UPROPERTY(VisibleAnywhere, Category = "ShadowGods|Visual")
	TObjectPtr<UStaticMeshComponent> WeaponMesh;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Visual")
	FLinearColor BodyColor = FLinearColor(0.5f, 0.5f, 0.5f);

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Visual")
	FLinearColor WeaponColor = FLinearColor(0.7f, 0.7f, 0.75f);

	/** Safe to call more than once; only the first authoritative call grants startup abilities. */
	void InitializeAbilityActorInfo();

	/** Re-tints the placeholder body (e.g. the Beastkin's second phase). */
	void SetBodyColor(const FLinearColor& NewColor);

private:
	void GrantDodgeAbility();
	void TickRegeneration(float DeltaSeconds);
	void TickMovementSpeed();
	void TickVisuals();
	void SetupPlaceholderMaterials();
	void HandleStaminaChanged(const FOnAttributeChangeData& Data);

	bool bAbilitiesInitialized = false;
	double LastStaminaSpendTime = -1000.0;
	double GuardLoweredTime = -1000.0;
	double PerfectBlockUntil = -1.0;
	uint64 LastHitFeedbackFrame = 0;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastHitFeedback(EShadowGodsHitFeedback Kind, FVector_NetQuantize From, AActor* Attacker);

	UPROPERTY(Transient)
	TObjectPtr<UShadowGodsCharacterArtComponent> ArtComponent;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WeaponMaterial;

	FLinearColor CurrentBodyColor;
	float LastVisualHealth = -1.f;
	double HitFlashUntil = 0.0;
};
