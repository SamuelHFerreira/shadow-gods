#pragma once

#include "CoreMinimal.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "Items/ShadowGodsItemTypes.h"
#include "ActiveGameplayEffectHandle.h"
#include "ShadowGodsPlayerCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;

/**
 * The locally-controlled player pawn. Input is bound via the legacy Action/Axis system
 * (Config/DefaultInput.ini - see the comment there for why Enhanced Input was deliberately
 * skipped this phase) and forwarded to the ability system via
 * UAbilitySystemComponent::AbilityLocalInputPressed/Released, keyed by EShadowGodsAbilityInputID -
 * the same pattern GAS sample projects use so abilities don't need bespoke input-handling code.
 *
 * The public PressAbilityInput/ReleaseAbilityInput/TriggerInteract/ToggleLockOn functions are
 * the exact entry points the key bindings use, so the autoplay bot (UShadowGodsAutoPlayComponent)
 * plays through the same code paths as a human.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsPlayerCharacter : public AShadowGodsCharacterBase
{
	GENERATED_BODY()

public:
	AShadowGodsPlayerCharacter();

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void HandleDeath(AActor* Killer) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual FName GetArtArchetype() const override;
	virtual FName GetArtRace() const override;

	/** Shield (Kite Shield), Buckler (Buckler) or Weapon, from the replicated equipment. */
	virtual EShadowGodsGuardTier GetGuardTier() const override;

	/**
	 * Server-only. Equips the most valuable usable item per slot (DT_Items EquipSlot, class/race/
	 * level restrictions) and applies its EquipEffect and EquipStats (UGE_Item_Stats), removing the
	 * effects of whatever it replaces. Runs automatically whenever the inventory changes, so buying
	 * an upgrade equips it; it also keeps the consumable slot on a held consumable.
	 */
	void RefreshEquipment();

	/** What is equipped, for the HUD (replicated). */
	const TArray<FName>& GetEquippedItemIDs() const { return EquippedItemIDs; }

	/** The consumable the consumable slot uses (the UseConsumable key); None while none is held. Replicated to the owner. */
	FName GetSelectedConsumableID() const { return SelectedConsumableID; }

	/** The held consumables the slot can select (a UseEffect: not the potion or the tonic), in DT_Items order. */
	TArray<FName> GetSlotConsumables() const;

	/** Selects the next held consumable for the slot (the CycleConsumable key). Locally controlled; the server checks it. */
	void CycleConsumable();

	void PressAbilityInput(EShadowGodsAbilityInputID InputID);
	void ReleaseAbilityInput(EShadowGodsAbilityInputID InputID);

	/**
	 * Sprint while wanted and moving (locally controlled only): what holding the Dodge key does
	 * after SprintHoldSeconds. Keeps re-trying while wanted, so a sprint interrupted by an attack
	 * or an empty stamina bar resumes once possible; stops while standing still.
	 */
	void SetWantsToSprint(bool bWants);
	bool WantsToSprint() const { return bWantsSprint; }

	/** Interacts with the focused interactable (see GetFocusedInteractable). */
	void TriggerInteract();

	/** Locks onto the best hostile in view, or releases the current lock. */
	void ToggleLockOn();

	AActor* GetLockOnTarget() const { return LockOnTarget; }

	/** The interactable the player would use by pressing Interact right now (for the HUD prompt). */
	AActor* GetFocusedInteractable() const;

	/** True if this character has an ability granted on InputID. */
	bool HasAbilityForInput(EShadowGodsAbilityInputID InputID) const;

	/** The ability class granted on InputID (or null). */
	TSubclassOf<class UGameplayAbility> GetAbilityClassForInput(EShadowGodsAbilityInputID InputID) const;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Interaction")
	float InteractRange = 300.f;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Input")
	float BaseTurnRate = 90.f;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Input")
	float BaseLookUpRate = 90.f;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Combat")
	float LockOnRange = 1600.f;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Input")
	float SprintHoldSeconds = 0.22f;

	/** The camera widens by this many degrees at full sprint speed. */
	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Camera")
	float SprintFieldOfViewBoost = 8.f;

	void MoveForward(float Value);
	void MoveRight(float Value);
	void TurnAtRate(float Rate);
	void LookUpAtRate(float Rate);

	/** Dodge key: a tap (released within SprintHoldSeconds) rolls, holding it sprints. */
	void OnDodgePressed();
	void OnDodgeReleased();
	void OnLightAttackPressed();
	void OnBlockPressed();
	void OnBlockReleased();
	void OnAbility1Pressed(); void OnAbility1Released();
	void OnAbility2Pressed(); void OnAbility2Released();
	void OnAbility3Pressed(); void OnAbility3Released();
	void OnAbility4Pressed(); void OnAbility4Released();
	void OnUseItemPressed();
	void OnUseTonicPressed();
	void OnUseConsumablePressed();
	void OnTalentTreePressed();

	void AttemptInteract();

	/**
	 * The interact check runs on the owning client, but NPC dialogue and other interactions are
	 * server-authoritative, so the chosen actor is forwarded here. The server re-checks range
	 * before calling IShadowGodsInteractable::OnInteract.
	 */
	UFUNCTION(Server, Reliable)
	void ServerInteract(AActor* Target);

	UFUNCTION(Server, Reliable)
	void ServerSetLockOnTarget(AActor* NewTarget);

	UFUNCTION(Server, Reliable)
	void ServerSelectConsumable(FName ItemID);

	/** Placeholder hooks for the ShadowGodsUI module to bind widgets to. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ShadowGods|UI")
	void OnLockOnRequested();

	UFUNCTION(BlueprintImplementableEvent, Category = "ShadowGods|UI")
	void OnInventoryToggleRequested();

	UFUNCTION(BlueprintImplementableEvent, Category = "ShadowGods|UI")
	void OnTalentTreeToggleRequested();

private:
	void TickLockOn(float DeltaSeconds);
	void TickSprint(float DeltaSeconds);
	void ApplyClassColor();

	UPROPERTY(Replicated)
	TObjectPtr<AActor> LockOnTarget;

	UPROPERTY(Replicated)
	TArray<FName> EquippedItemIDs;

	UPROPERTY(Replicated)
	FName SelectedConsumableID;

	/** Server: keeps the consumable slot on a held consumable (the first one, once the selected one runs out). */
	void RefreshConsumableSelection();

	struct FEquippedItem
	{
		FName ItemID;
		FActiveGameplayEffectHandle Effect;
		/** UGE_Item_Stats for the item's EquipStats. */
		FActiveGameplayEffectHandle StatsEffect;
	};
	TMap<EShadowGodsEquipSlot, FEquippedItem> Equipment;
	FDelegateHandle InventoryChangedHandle;

	bool bClassColorApplied = false;

	bool bDodgeKeyDown = false;
	bool bDodgeKeyHeldForSprint = false;
	double DodgeKeyDownTime = 0.0;
	bool bWantsSprint = false;
	bool bWasSprinting = false;
	/** The last sprint ran the stamina bar dry: don't resume until it has refilled somewhat. */
	bool bSprintExhausted = false;
	double NextSprintAttemptTime = 0.0;
	float BaseFieldOfView = -1.f;
};
