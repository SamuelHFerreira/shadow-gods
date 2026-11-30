#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Quests/ShadowGodsQuestTypes.h"
#include "ShadowGodsQuestSubsystem.generated.h"

class AShadowGodsPlayerState;
class AShadowGodsEnemyCharacterBase;
class UDataTable;

/**
 * Drives DT_Quests.csv for every player. Server-authoritative: kills, NPC conversations and
 * location checks advance objectives, completions pay rewards (XP, currency, talent points,
 * items, free talents), set world-event tags and close the quests a choice rules out, and newly
 * satisfied quests activate. Choices are per player; the world events they set are global, so in
 * co-op the first player's choice decides a world variant. The read-only helpers (FindQuest,
 * GetTrackedQuest) also work on clients for the HUD.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsQuestSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UShadowGodsQuestSubsystem* Get(const UObject* WorldContextObject);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Server-only. Builds PlayerState's quest log and activates the opening quests. */
	void InitializeForPlayer(AShadowGodsPlayerState* PlayerState);

	/** Server-only. Credits the killer and every player near the kill. */
	void NotifyEnemyKilled(AShadowGodsEnemyCharacterBase* Enemy, AActor* Killer);

	/** Server-only. Completes matching talk objectives; fills OutLines with what the NPC says. */
	void NotifyTalkedTo(AShadowGodsPlayerState* PlayerState, FName NpcID, const FString& NpcName, TArray<FString>& OutLines);

	const FST_QuestDefinition* FindQuest(FName QuestID) const;

	/** Quest IDs in table order (the intended play order). */
	TArray<FName> GetQuestOrder() const;

	/** What the HUD tracks: the first active required quest, else the first active optional one. Closed quests are never tracked. */
	const FShadowGodsQuestProgress* GetTrackedQuest(const AShadowGodsPlayerState* PlayerState, bool bIncludeOptional = true) const;

	/**
	 * GetTrackedQuest for a player who has made their choices in advance (the autoplay bot's
	 * -AutoPlayChoose): an active quest in ChosenQuestIDs comes first, and an active quest that is
	 * exclusive with a chosen one that is still open is passed over. With no choices it is
	 * GetTrackedQuest, so the first quest of a choice in table order is the one taken.
	 */
	const FShadowGodsQuestProgress* GetTrackedQuest(const AShadowGodsPlayerState* PlayerState, bool bIncludeOptional, const TArray<FName>& ChosenQuestIDs) const;

	/** True when QuestID is exclusive (either direction) with a quest in ChosenQuestIDs that is still open, and is not chosen itself. */
	bool IsPassedOverByChoice(const AShadowGodsPlayerState* PlayerState, FName QuestID, const TArray<FName>& ChosenQuestIDs) const;

	/** True once every non-optional quest available to this player is complete or closed by a choice. */
	bool HasCompletedRequiredQuests(const AShadowGodsPlayerState* PlayerState) const;

	/** Server-only. Completes QuestID if active (debug console / tests). */
	void ForceCompleteQuest(AShadowGodsPlayerState* PlayerState, FName QuestID);

	/**
	 * Whether a player at Location has reached the point of interest at Point for a ReachLocation
	 * objective: within ReachLocationRadius across the ground and ReachLocationHeightTolerance up
	 * or down, so a point on a higher tier or ledge is not reached from the street below it.
	 */
	static bool IsWithinReach(const FVector& Point, const FVector& Location);

	static constexpr float ReachLocationRadius = 600.f;
	static constexpr float ReachLocationHeightTolerance = 400.f;

	/** Tests: drive this world's quests from Table instead of the data subsystem's DT_Quests (nullptr restores it). */
	void SetQuestTableOverride(UDataTable* Table) { QuestTableOverride = Table; }

private:
	UDataTable* GetQuestTable() const;
	bool IsAvailableTo(const FST_QuestDefinition& Quest, const AShadowGodsPlayerState* PlayerState) const;
	bool ArePrerequisitesMet(const FST_QuestDefinition& Quest, const AShadowGodsPlayerState* PlayerState) const;
	/** Whether completing A closes B: B is in A's ExclusiveWithQuestIDs or ClosesQuestIDs, or A is in B's ExclusiveWithQuestIDs. */
	bool DoesCompletingClose(FName QuestA, const FST_QuestDefinition& A, FName QuestB) const;
	void RefreshActivation(AShadowGodsPlayerState* PlayerState);
	void AddProgress(AShadowGodsPlayerState* PlayerState, FName QuestID, int32 Amount);
	void CompleteQuest(AShadowGodsPlayerState* PlayerState, FName QuestID);
	/** Closes, for good, every quest that completing QuestID closes and that is not complete already, then every locked quest that can no longer open. */
	void CloseQuestsAfter(AShadowGodsPlayerState* PlayerState, FName QuestID, const FST_QuestDefinition& Quest);
	void TickLocationObjectives();

	FTimerHandle LocationTimer;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> QuestTableOverride;
};
