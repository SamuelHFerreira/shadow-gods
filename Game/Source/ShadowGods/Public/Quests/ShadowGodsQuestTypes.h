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
	/** Walk within range of the point of interest ObjectiveTargetID (see UShadowGodsQuestSubsystem::IsWithinReach). */
	ReachLocation,
	/**
	 * Reserved for P1-F: escort the NPC ObjectiveTargetID to ObjectiveLocationID. Nothing handles
	 * it yet, so no row may use it (validate_data.py refuses it); the GDD's escorts are written in
	 * their fallback form until then.
	 */
	EscortNpc
};

UENUM(BlueprintType)
enum class EShadowGodsQuestState : uint8
{
	Locked,
	Active,
	Completed,
	/**
	 * Closed for good by a choice: a quest it is exclusive with (ExclusiveWithQuestIDs), or one
	 * that closes it (ClosesQuestIDs), was completed - or it needs a closed quest, so it can never
	 * open (the branch behind the choice not taken). A closed quest never activates and is never
	 * tracked, and counts as done for HasCompletedRequiredQuests - but not as a prerequisite.
	 */
	Closed
};

/**
 * Row of DT_Quests.csv (and of each continent's Continents/<DataFolder>/Quests.csv part).
 * Deliberately one objective per quest: multi-step stories are chains of quests linked through
 * PrerequisiteQuestIDs, which keeps the data flat and easy to test. A quest activates
 * automatically once all its prerequisites are complete, at least one of its
 * AnyPrerequisiteQuestIDs is (when there are any), and the player's class is allowed. QuestID
 * must also be a registered gameplay tag (Config/DefaultGameplayTags.ini or
 * Config/Tags/<Continent>.ini) so DT_UnlockConditions' QuestComplete conditions can see it.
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

	/** AnyOf: when not empty, at least one of these must be complete too (on top of every PrerequisiteQuestIDs). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	TArray<FName> AnyPrerequisiteQuestIDs;

	/**
	 * Choice: completing this quest closes these quests, and completing any of them closes this
	 * one (EShadowGodsQuestState::Closed). Written on every member of the group (symmetric).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	TArray<FName> ExclusiveWithQuestIDs;

	/** One-way closing: completing this quest closes these quests (completing them closes nothing). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	TArray<FName> ClosesQuestIDs;

	/** Timer, reserved for P1-F: seconds to finish the objective once active (0 = no limit). Not enforced yet. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	float ObjectiveTimeLimitSeconds = 0.f;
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
