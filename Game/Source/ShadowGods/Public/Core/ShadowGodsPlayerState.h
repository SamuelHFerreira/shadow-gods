#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "GameplayTagContainer.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "Quests/ShadowGodsQuestTypes.h"
#include "ShadowGodsPlayerState.generated.h"

class UShadowGodsInventoryComponent;

/**
 * Persistent per-player progression. Deliberately NOT holding the AbilitySystemComponent (that
 * lives on the pawn, see AShadowGodsCharacterBase) - this only holds what must survive
 * respawn/re-possession: race/class choice, unlocked talents, quest-completion flags, currency,
 * and inventory.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AShadowGodsPlayerState();

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Character")
	FName RaceID;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Character")
	FName ClassID;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Progression")
	TArray<FName> UnlockedTalentIDs;

	/** Minimal quest/event completion tracking for this phase - see GDD non-goals (no full quest graph). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Progression")
	FGameplayTagContainer CompletedQuestTags;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Progression")
	int32 TalentPoints = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Progression")
	int32 Currency = 0;

	/** Backs EShadowGodsUnlockConditionType::LevelReached checks. Raised by Experience - see UShadowGodsProgressionSubsystem::AddExperience. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Progression")
	int32 CharacterLevel = 1;

	/** Total experience earned. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Progression")
	int32 Experience = 0;

	/** Every quest's state for this player - see UShadowGodsQuestSubsystem. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Quests")
	TArray<FShadowGodsQuestProgress> QuestLog;

	/** Set once race and class have been chosen and applied. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Character")
	bool bCharacterInitialized = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Stats")
	int32 Deaths = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Stats")
	int32 EnemiesKilled = 0;

	/** Set when the quest flagged bEndsVerticalSlice completes. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Stats")
	bool bCompletedVerticalSlice = false;

	/** Server seconds from character creation to slice completion. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Stats")
	float CompletionTimeSeconds = 0.f;

	/** Server time the character was created. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Stats")
	float CharacterCreatedAtSeconds = 0.f;

	/** Point of interest (see UShadowGodsSliceWorldSubsystem) the player respawns at; set by resting at a shrine. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Progression")
	FName RespawnPointID;

	/**
	 * The moorings (their landings' points of interest - see UShadowGodsVoyageSubsystem) this player
	 * has found by talking to their keeper or arriving there: a ship of one's own sails to these.
	 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Progression")
	TArray<FName> DiscoveredMoorings;

	/**
	 * Server-only: the EncounterID and EnemyID of every kill this player was credited with. Enemies
	 * don't come back, so a kill quest that activates after its foes are already dead starts with
	 * these counted (see UShadowGodsQuestSubsystem::RefreshActivation).
	 */
	TArray<FName> KillCredits;

	const FShadowGodsQuestProgress* FindQuestProgress(FName QuestID) const;
	FShadowGodsQuestProgress* FindQuestProgressMutable(FName QuestID);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|Items")
	TObjectPtr<UShadowGodsInventoryComponent> InventoryComponent;

	UFUNCTION(BlueprintPure, Category = "ShadowGods|Progression")
	bool HasUnlockedTalent(FName TalentID) const { return UnlockedTalentIDs.Contains(TalentID); }

	UFUNCTION(BlueprintPure, Category = "ShadowGods|Progression")
	bool HasCompletedQuest(FGameplayTag QuestTag) const { return CompletedQuestTags.HasTagExact(QuestTag); }

	/** Server-only. */
	void MarkQuestComplete(FGameplayTag QuestTag);

	/** Server-only. Returns the next unused Ability1-4 slot, or None once all 4 are claimed. */
	EShadowGodsAbilityInputID ClaimNextFreeAbilitySlot();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UPROPERTY(Replicated)
	int32 NextFreeAbilitySlotIndex = 0;
};
