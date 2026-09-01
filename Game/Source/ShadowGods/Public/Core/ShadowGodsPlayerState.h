#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "GameplayTagContainer.h"
#include "Data/ShadowGodsCoreTypes.h"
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

	/** Backs EShadowGodsUnlockConditionType::LevelReached checks. No XP curve implemented this phase (see GDD non-goals) - set directly by design/debug tooling for now. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|Progression")
	int32 CharacterLevel = 1;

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
