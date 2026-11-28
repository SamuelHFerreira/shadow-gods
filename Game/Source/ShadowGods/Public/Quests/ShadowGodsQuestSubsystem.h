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
 * items, free talents) and set world-event tags, and newly satisfied quests activate. The
 * read-only helpers (FindQuest, GetTrackedQuest) also work on clients for the HUD.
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

	/** What the HUD tracks: the first active required quest, else the first active optional one. */
	const FShadowGodsQuestProgress* GetTrackedQuest(const AShadowGodsPlayerState* PlayerState, bool bIncludeOptional = true) const;

	/** True once every non-optional quest available to this player is complete. */
	bool HasCompletedRequiredQuests(const AShadowGodsPlayerState* PlayerState) const;

	/** Server-only. Completes QuestID if active (debug console / tests). */
	void ForceCompleteQuest(AShadowGodsPlayerState* PlayerState, FName QuestID);

private:
	UDataTable* GetQuestTable() const;
	bool IsAvailableTo(const FST_QuestDefinition& Quest, const AShadowGodsPlayerState* PlayerState) const;
	void RefreshActivation(AShadowGodsPlayerState* PlayerState);
	void AddProgress(AShadowGodsPlayerState* PlayerState, FName QuestID, int32 Amount);
	void CompleteQuest(AShadowGodsPlayerState* PlayerState, FName QuestID);
	void TickLocationObjectives();

	FTimerHandle LocationTimer;
};
