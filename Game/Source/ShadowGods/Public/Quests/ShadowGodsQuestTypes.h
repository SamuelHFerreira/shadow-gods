#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ShadowGodsQuestTypes.generated.h"

UENUM(BlueprintType)
enum class EShadowGodsQuestObjectiveType : uint8
{
	/** Interact with the NPC whose QuestNpcID matches ObjectiveTargetID. */
	TalkToNpc,
	/** Kill ObjectiveCount enemies spawned with EncounterID == ObjectiveTargetID. */
	KillEncounter,
	/** Kill ObjectiveCount enemies whose EnemyID == ObjectiveTargetID. */
	KillEnemyType,
	/** Walk within range of the point of interest ObjectiveTargetID. */
	ReachLocation
};

UENUM(BlueprintType)
enum class EShadowGodsQuestState : uint8
{
	Locked,
	Active,
	Completed
};

/**
 * Row of DT_Quests.csv. Deliberately one objective per quest: multi-step stories are chains of
 * quests linked through PrerequisiteQuestIDs, which keeps the data flat and easy to test. A quest
 * activates automatically once all its prerequisites are complete (and the player's class is
 * allowed). QuestID must also be a registered gameplay tag (Config/DefaultGameplayTags.ini) so
 * DT_UnlockConditions' QuestComplete conditions can see it.
 */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FST_QuestDefinition : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FName QuestID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FText DisplayName;

	/** Shown as the objective line on the HUD. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FText ObjectiveText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	TArray<FName> PrerequisiteQuestIDs;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	EShadowGodsQuestObjectiveType ObjectiveType = EShadowGodsQuestObjectiveType::TalkToNpc;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FName ObjectiveTargetID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	int32 ObjectiveCount = 1;

	/** Point of interest the HUD waypoint (and the autoplay bot) heads for. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FName ObjectiveLocationID;

	/** Empty = any class. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	TArray<FName> RestrictedToClassIDs;

	/** Optional quests are side content: not needed to finish the vertical slice. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	bool bOptional = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest|Reward")
	int32 RewardExperience = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest|Reward")
	int32 RewardCurrency = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest|Reward")
	int32 RewardTalentPoints = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest|Reward")
	FName RewardItemID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest|Reward")
	int32 RewardItemCount = 0;

	/** Granted for free on completion (still subject to its unlock condition). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest|Reward")
	FName RewardTalentID;

	/** Promotes the player to this class on completion, when their class is its PromotedFromClassID (Sailor -> Captain). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest|Reward")
	FName RewardClassID;

	/** Gameplay tag set in AShadowGodsGameState::WorldStateTags on completion, e.g. Event_ForbiddenTomeFound. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest|Reward")
	FName CompletionWorldEventID;

	/** Authored line shown when the quest completes (the LLM line, if any, follows it). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FText CompletionText;

	/** Completing this quest finishes the vertical slice. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	bool bEndsVerticalSlice = false;
};

/** One quest's runtime state for one player, replicated through AShadowGodsPlayerState::QuestLog. */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FShadowGodsQuestProgress
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName QuestID;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	EShadowGodsQuestState State = EShadowGodsQuestState::Locked;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 Progress = 0;

	/** Server time the quest completed (for playtest reports). */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	float CompletedAtSeconds = 0.f;
};
