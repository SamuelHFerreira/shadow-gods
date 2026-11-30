#include "Quests/ShadowGodsQuestSubsystem.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsMessages.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "Engine/DataTable.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameplayTagsManager.h"
#include "TimerManager.h"
#include "ShadowGods.h"

namespace ShadowGodsQuests
{
	/** Players this close to a kill share the credit (co-op: everyone in the fight progresses). */
	static constexpr float SharedKillCreditRadius = 4000.f;
}

bool UShadowGodsQuestSubsystem::IsWithinReach(const FVector& Point, const FVector& Location)
{
	const FVector Delta = Location - Point;
	return FVector2D(Delta.X, Delta.Y).SizeSquared() <= FMath::Square(ReachLocationRadius) && FMath::Abs(Delta.Z) < ReachLocationHeightTolerance;
}

UShadowGodsQuestSubsystem* UShadowGodsQuestSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UShadowGodsQuestSubsystem>() : nullptr;
}

void UShadowGodsQuestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (InWorld.GetNetMode() != NM_Client)
	{
		InWorld.GetTimerManager().SetTimer(LocationTimer, FTimerDelegate::CreateUObject(this, &UShadowGodsQuestSubsystem::TickLocationObjectives), 0.5f, true);
	}
}

void UShadowGodsQuestSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LocationTimer);
	}
	Super::Deinitialize();
}

UDataTable* UShadowGodsQuestSubsystem::GetQuestTable() const
{
	if (QuestTableOverride)
	{
		return QuestTableOverride;
	}
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(this);
	return Data ? Data->GetQuests() : nullptr;
}

const FST_QuestDefinition* UShadowGodsQuestSubsystem::FindQuest(FName QuestID) const
{
	const UDataTable* Table = GetQuestTable();
	return Table ? Table->FindRow<FST_QuestDefinition>(QuestID, TEXT("FindQuest"), false) : nullptr;
}

TArray<FName> UShadowGodsQuestSubsystem::GetQuestOrder() const
{
	const UDataTable* Table = GetQuestTable();
	return Table ? Table->GetRowNames() : TArray<FName>();
}

bool UShadowGodsQuestSubsystem::IsAvailableTo(const FST_QuestDefinition& Quest, const AShadowGodsPlayerState* PlayerState) const
{
	return PlayerState && (Quest.RestrictedToClassIDs.Num() == 0 || Quest.RestrictedToClassIDs.Contains(PlayerState->ClassID));
}

bool UShadowGodsQuestSubsystem::ArePrerequisitesMet(const FST_QuestDefinition& Quest, const AShadowGodsPlayerState* PlayerState) const
{
	// A closed quest was never done: it satisfies no prerequisite.
	auto IsCompleted = [PlayerState](FName QuestID)
	{
		const FShadowGodsQuestProgress* Entry = PlayerState->FindQuestProgress(QuestID);
		return Entry && Entry->State == EShadowGodsQuestState::Completed;
	};
	for (const FName& PrereqID : Quest.PrerequisiteQuestIDs)
	{
		if (!IsCompleted(PrereqID))
		{
			return false;
		}
	}
	return Quest.AnyPrerequisiteQuestIDs.Num() == 0 || Quest.AnyPrerequisiteQuestIDs.ContainsByPredicate(IsCompleted);
}

bool UShadowGodsQuestSubsystem::DoesCompletingClose(FName QuestA, const FST_QuestDefinition& A, FName QuestB) const
{
	if (QuestA == QuestB)
	{
		return false;
	}
	if (A.ExclusiveWithQuestIDs.Contains(QuestB) || A.ClosesQuestIDs.Contains(QuestB))
	{
		return true;
	}
	// An exclusion works both ways even where only one side of the data names it.
	const FST_QuestDefinition* B = FindQuest(QuestB);
	return B && B->ExclusiveWithQuestIDs.Contains(QuestA);
}

void UShadowGodsQuestSubsystem::InitializeForPlayer(AShadowGodsPlayerState* PlayerState)
{
	if (!PlayerState || !PlayerState->HasAuthority())
	{
		return;
	}

	for (const FName& QuestID : GetQuestOrder())
	{
		if (!PlayerState->FindQuestProgress(QuestID))
		{
			FShadowGodsQuestProgress& Entry = PlayerState->QuestLog.AddDefaulted_GetRef();
			Entry.QuestID = QuestID;
		}
	}

	RefreshActivation(PlayerState);
}

void UShadowGodsQuestSubsystem::RefreshActivation(AShadowGodsPlayerState* PlayerState)
{
	TArray<FName> AlreadyDone;
	for (FShadowGodsQuestProgress& Entry : PlayerState->QuestLog)
	{
		if (Entry.State != EShadowGodsQuestState::Locked)
		{
			continue;
		}

		const FST_QuestDefinition* Quest = FindQuest(Entry.QuestID);
		if (!Quest || !IsAvailableTo(*Quest, PlayerState))
		{
			continue;
		}

		// Only Locked quests get this far: a closed quest never activates.
		if (ArePrerequisitesMet(*Quest, PlayerState))
		{
			Entry.State = EShadowGodsQuestState::Active;
			Entry.Progress = 0;
			ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Quest,
				Quest->bOptional ? TEXT("New side quest") : TEXT("New quest"),
				FString::Printf(TEXT("%s - %s"), *Quest->DisplayName.ToString(), *Quest->ObjectiveText.ToString()));

			// Foes this player already put down count (they won't be back).
			if (Quest->ObjectiveType == EShadowGodsQuestObjectiveType::KillEncounter || Quest->ObjectiveType == EShadowGodsQuestObjectiveType::KillEnemyType)
			{
				for (const FName& Credit : PlayerState->KillCredits)
				{
					Entry.Progress += Credit == Quest->ObjectiveTargetID ? 1 : 0;
				}
				Entry.Progress = FMath::Min(Entry.Progress, Quest->ObjectiveCount);
				if (Entry.Progress >= Quest->ObjectiveCount)
				{
					AlreadyDone.Add(Entry.QuestID);
				}
			}
		}
	}
	for (const FName& QuestID : AlreadyDone)
	{
		CompleteQuest(PlayerState, QuestID);
	}
}

void UShadowGodsQuestSubsystem::AddProgress(AShadowGodsPlayerState* PlayerState, FName QuestID, int32 Amount)
{
	FShadowGodsQuestProgress* Entry = PlayerState ? PlayerState->FindQuestProgressMutable(QuestID) : nullptr;
	const FST_QuestDefinition* Quest = FindQuest(QuestID);
	if (!Entry || !Quest || Entry->State != EShadowGodsQuestState::Active)
	{
		return;
	}

	Entry->Progress = FMath::Min(Entry->Progress + Amount, Quest->ObjectiveCount);
	if (Entry->Progress >= Quest->ObjectiveCount)
	{
		CompleteQuest(PlayerState, QuestID);
	}
	else
	{
		ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Quest, Quest->DisplayName.ToString(),
			FString::Printf(TEXT("%d / %d"), Entry->Progress, Quest->ObjectiveCount));
	}
}

void UShadowGodsQuestSubsystem::CompleteQuest(AShadowGodsPlayerState* PlayerState, FName QuestID)
{
	FShadowGodsQuestProgress* Entry = PlayerState ? PlayerState->FindQuestProgressMutable(QuestID) : nullptr;
	const FST_QuestDefinition* Quest = FindQuest(QuestID);
	UWorld* World = GetWorld();
	if (!Entry || !Quest || !World || Entry->State == EShadowGodsQuestState::Completed || Entry->State == EShadowGodsQuestState::Closed)
	{
		return;
	}

	Entry->State = EShadowGodsQuestState::Completed;
	Entry->Progress = Quest->ObjectiveCount;
	Entry->CompletedAtSeconds = World->GetTimeSeconds();

	// A choice: what this quest rules out closes before anything else can complete it.
	CloseQuestsAfter(PlayerState, QuestID, *Quest);

	// Quest IDs double as gameplay tags so DT_UnlockConditions' QuestComplete conditions see them.
	const FGameplayTag QuestTag = FGameplayTag::RequestGameplayTag(QuestID, false);
	if (QuestTag.IsValid())
	{
		PlayerState->MarkQuestComplete(QuestTag);
	}
	else
	{
		UE_LOG(LogShadowGods, Warning, TEXT("Quest '%s' completed but it is not a registered gameplay tag - add it to Config/DefaultGameplayTags.ini."), *QuestID.ToString());
	}

	ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Quest, TEXT("Quest complete"), Quest->DisplayName.ToString());

	if (!Quest->CompletionWorldEventID.IsNone())
	{
		const FGameplayTag EventTag = FGameplayTag::RequestGameplayTag(Quest->CompletionWorldEventID, false);
		if (AShadowGodsGameState* GameState = World->GetGameState<AShadowGodsGameState>(); GameState && EventTag.IsValid())
		{
			GameState->SetWorldStateTag(EventTag, true);
		}
	}

	UShadowGodsProgressionSubsystem* Progression = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UShadowGodsProgressionSubsystem>() : nullptr;
	AShadowGodsCharacterBase* Pawn = PlayerState->GetPawn<AShadowGodsCharacterBase>();

	if (Quest->RewardCurrency > 0)
	{
		PlayerState->Currency += Quest->RewardCurrency;
		ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Reward, TEXT("Reward"), FString::Printf(TEXT("+%d gold"), Quest->RewardCurrency));
	}
	if (Quest->RewardTalentPoints > 0)
	{
		PlayerState->TalentPoints += Quest->RewardTalentPoints;
		ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Reward, TEXT("Reward"), FString::Printf(TEXT("+%d talent point(s) - press T"), Quest->RewardTalentPoints));
	}
	if (!Quest->RewardItemID.IsNone() && Quest->RewardItemCount > 0 && PlayerState->InventoryComponent)
	{
		PlayerState->InventoryComponent->AddItem(Quest->RewardItemID, Quest->RewardItemCount);
		ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Reward, TEXT("Reward"), FString::Printf(TEXT("+%d %s"), Quest->RewardItemCount, *ShadowGodsItems::GetDisplayName(this, Quest->RewardItemID)));
	}
	if (Progression)
	{
		if (!Quest->RewardTalentID.IsNone() && Pawn && Progression->GrantTalentFree(PlayerState, Pawn, Quest->RewardTalentID))
		{
			const FST_TalentDefinition* Talent = Progression->FindTalent(Quest->RewardTalentID);
			ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Reward, TEXT("Talent unlocked"), Talent ? Talent->DisplayName.ToString() : Quest->RewardTalentID.ToString());
		}
		if (Quest->RewardExperience > 0)
		{
			Progression->AddExperience(PlayerState, Quest->RewardExperience);
		}
		if (!Quest->RewardClassID.IsNone() && Pawn)
		{
			Progression->PromoteClass(PlayerState, Pawn, Quest->RewardClassID);
		}
	}

	if (Quest->bEndsVerticalSlice && !PlayerState->bCompletedVerticalSlice)
	{
		PlayerState->bCompletedVerticalSlice = true;
		PlayerState->CompletionTimeSeconds = World->GetTimeSeconds() - PlayerState->CharacterCreatedAtSeconds;
		ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Quest, TEXT("Vertical slice complete"),
			TEXT("You have earned an audience with King Eric. The path of the Shadow God is open to you."));
		UE_LOG(LogShadowGods, Display, TEXT("Player '%s' completed the vertical slice in %.0fs with %d death(s)."),
			*PlayerState->GetPlayerName(), PlayerState->CompletionTimeSeconds, PlayerState->Deaths);
	}

	RefreshActivation(PlayerState);
}

void UShadowGodsQuestSubsystem::CloseQuestsAfter(AShadowGodsPlayerState* PlayerState, FName QuestID, const FST_QuestDefinition& Quest)
{
	for (FShadowGodsQuestProgress& Entry : PlayerState->QuestLog)
	{
		if (Entry.State == EShadowGodsQuestState::Completed || Entry.State == EShadowGodsQuestState::Closed
			|| !DoesCompletingClose(QuestID, Quest, Entry.QuestID))
		{
			continue;
		}

		const bool bWasActive = Entry.State == EShadowGodsQuestState::Active;
		Entry.State = EShadowGodsQuestState::Closed;
		const FST_QuestDefinition* ClosedQuest = FindQuest(Entry.QuestID);
		if (bWasActive && ClosedQuest)
		{
			ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Quest, TEXT("Quest closed"), ClosedQuest->DisplayName.ToString());
		}
	}

	// The branch behind a choice not taken closes with it: a locked quest that needs a closed
	// quest, or whose any-of list is all closed, can never open (Quest_SW_KingsBite once
	// Quest_SW_Refusal is closed). Repeat until nothing more closes.
	auto IsClosed = [PlayerState](FName PrereqID)
	{
		const FShadowGodsQuestProgress* Prereq = PlayerState->FindQuestProgress(PrereqID);
		return Prereq && Prereq->State == EShadowGodsQuestState::Closed;
	};
	for (bool bClosedAny = true; bClosedAny;)
	{
		bClosedAny = false;
		for (FShadowGodsQuestProgress& Entry : PlayerState->QuestLog)
		{
			const FST_QuestDefinition* LockedQuest = Entry.State == EShadowGodsQuestState::Locked ? FindQuest(Entry.QuestID) : nullptr;
			if (LockedQuest && (LockedQuest->PrerequisiteQuestIDs.ContainsByPredicate(IsClosed)
				|| (LockedQuest->AnyPrerequisiteQuestIDs.Num() > 0 && LockedQuest->AnyPrerequisiteQuestIDs.FilterByPredicate(IsClosed).Num() == LockedQuest->AnyPrerequisiteQuestIDs.Num())))
			{
				Entry.State = EShadowGodsQuestState::Closed;
				bClosedAny = true;
			}
		}
	}
}

void UShadowGodsQuestSubsystem::NotifyEnemyKilled(AShadowGodsEnemyCharacterBase* Enemy, AActor* Killer)
{
	UWorld* World = GetWorld();
	AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!Enemy || !GameState)
	{
		return;
	}

	const APawn* KillerPawn = Cast<APawn>(Killer);
	for (APlayerState* BasePlayerState : GameState->PlayerArray)
	{
		AShadowGodsPlayerState* PlayerState = Cast<AShadowGodsPlayerState>(BasePlayerState);
		const APawn* PlayerPawn = PlayerState ? PlayerState->GetPawn() : nullptr;
		if (!PlayerPawn)
		{
			continue;
		}

		const bool bIsKiller = PlayerPawn == KillerPawn;
		const bool bIsNearby = FVector::Dist(PlayerPawn->GetActorLocation(), Enemy->GetActorLocation()) <= ShadowGodsQuests::SharedKillCreditRadius;
		if (!bIsKiller && !bIsNearby)
		{
			continue;
		}

		if (bIsKiller)
		{
			++PlayerState->EnemiesKilled;
		}
		if (!Enemy->EncounterID.IsNone())
		{
			PlayerState->KillCredits.Add(Enemy->EncounterID);
		}
		PlayerState->KillCredits.Add(Enemy->EnemyID);

		// Copy: completing a quest can activate others and reallocate the log.
		const TArray<FShadowGodsQuestProgress> Snapshot = PlayerState->QuestLog;
		for (const FShadowGodsQuestProgress& Entry : Snapshot)
		{
			if (Entry.State != EShadowGodsQuestState::Active)
			{
				continue;
			}
			const FST_QuestDefinition* Quest = FindQuest(Entry.QuestID);
			if (!Quest)
			{
				continue;
			}

			const bool bEncounterMatch = Quest->ObjectiveType == EShadowGodsQuestObjectiveType::KillEncounter && Quest->ObjectiveTargetID == Enemy->EncounterID;
			const bool bTypeMatch = Quest->ObjectiveType == EShadowGodsQuestObjectiveType::KillEnemyType && Quest->ObjectiveTargetID == Enemy->EnemyID;
			if (bEncounterMatch || bTypeMatch)
			{
				AddProgress(PlayerState, Entry.QuestID, 1);
			}
		}
	}
}

void UShadowGodsQuestSubsystem::NotifyTalkedTo(AShadowGodsPlayerState* PlayerState, FName NpcID, const FString& NpcName, TArray<FString>& OutLines)
{
	if (!PlayerState || NpcID.IsNone())
	{
		return;
	}

	bool bCompletedAny = false;
	// The quests that were active when the conversation started, in log order. Each is re-read
	// before it completes: completing one can close another (two choices handed in to the same
	// NPC: the first in table order wins), and the quests it opens wait for the next conversation.
	const TArray<FShadowGodsQuestProgress> Snapshot = PlayerState->QuestLog;
	for (const FShadowGodsQuestProgress& Entry : Snapshot)
	{
		const FST_QuestDefinition* Quest = FindQuest(Entry.QuestID);
		const FShadowGodsQuestProgress* Live = PlayerState->FindQuestProgress(Entry.QuestID);
		if (Entry.State == EShadowGodsQuestState::Active && Live && Live->State == EShadowGodsQuestState::Active && Quest
			&& Quest->ObjectiveType == EShadowGodsQuestObjectiveType::TalkToNpc && Quest->ObjectiveTargetID == NpcID)
		{
			if (!Quest->CompletionText.IsEmpty())
			{
				OutLines.Add(Quest->CompletionText.ToString());
			}
			CompleteQuest(PlayerState, Entry.QuestID);
			bCompletedAny = true;
		}
	}

	if (!bCompletedAny)
	{
		// Nothing to hand in: point the player at whatever they should be doing.
		if (const FShadowGodsQuestProgress* Tracked = GetTrackedQuest(PlayerState, false))
		{
			if (const FST_QuestDefinition* Quest = FindQuest(Tracked->QuestID))
			{
				OutLines.Add(FString::Printf(TEXT("Your task is not yet done. %s"), *Quest->ObjectiveText.ToString()));
			}
		}
		else if (PlayerState->bCompletedVerticalSlice)
		{
			OutLines.Add(TEXT("The king awaits you at Corvane Keep. Go with whatever gods still listen."));
		}
	}
}

const FShadowGodsQuestProgress* UShadowGodsQuestSubsystem::GetTrackedQuest(const AShadowGodsPlayerState* PlayerState, bool bIncludeOptional) const
{
	if (!PlayerState)
	{
		return nullptr;
	}

	const FShadowGodsQuestProgress* FirstOptional = nullptr;
	for (const FName& QuestID : GetQuestOrder())
	{
		const FShadowGodsQuestProgress* Entry = PlayerState->FindQuestProgress(QuestID);
		const FST_QuestDefinition* Quest = FindQuest(QuestID);
		if (!Entry || !Quest || Entry->State != EShadowGodsQuestState::Active)
		{
			continue;
		}
		if (!Quest->bOptional)
		{
			return Entry;
		}
		if (!FirstOptional)
		{
			FirstOptional = Entry;
		}
	}
	return bIncludeOptional ? FirstOptional : nullptr;
}

const FShadowGodsQuestProgress* UShadowGodsQuestSubsystem::GetTrackedQuest(const AShadowGodsPlayerState* PlayerState, bool bIncludeOptional, const TArray<FName>& ChosenQuestIDs) const
{
	if (!PlayerState || ChosenQuestIDs.Num() == 0)
	{
		return GetTrackedQuest(PlayerState, bIncludeOptional);
	}

	const TArray<FName> Order = GetQuestOrder();
	// A chosen quest, once open, comes before anything that could close it.
	for (const FName& QuestID : Order)
	{
		const FShadowGodsQuestProgress* Entry = PlayerState->FindQuestProgress(QuestID);
		if (Entry && Entry->State == EShadowGodsQuestState::Active && ChosenQuestIDs.Contains(QuestID))
		{
			return Entry;
		}
	}

	const FShadowGodsQuestProgress* FirstOptional = nullptr;
	for (const FName& QuestID : Order)
	{
		const FShadowGodsQuestProgress* Entry = PlayerState->FindQuestProgress(QuestID);
		const FST_QuestDefinition* Quest = FindQuest(QuestID);
		if (!Entry || !Quest || Entry->State != EShadowGodsQuestState::Active || IsPassedOverByChoice(PlayerState, QuestID, ChosenQuestIDs))
		{
			continue;
		}
		if (!Quest->bOptional)
		{
			return Entry;
		}
		if (!FirstOptional)
		{
			FirstOptional = Entry;
		}
	}
	return bIncludeOptional ? FirstOptional : nullptr;
}

bool UShadowGodsQuestSubsystem::IsPassedOverByChoice(const AShadowGodsPlayerState* PlayerState, FName QuestID, const TArray<FName>& ChosenQuestIDs) const
{
	const FST_QuestDefinition* Quest = FindQuest(QuestID);
	if (!PlayerState || !Quest || ChosenQuestIDs.Contains(QuestID))
	{
		return false;
	}
	for (const FName& ChosenID : ChosenQuestIDs)
	{
		const FST_QuestDefinition* Chosen = FindQuest(ChosenID);
		const FShadowGodsQuestProgress* ChosenEntry = PlayerState->FindQuestProgress(ChosenID);
		const bool bStillOpen = ChosenEntry && ChosenEntry->State != EShadowGodsQuestState::Closed;
		const bool bExclusive = Quest->ExclusiveWithQuestIDs.Contains(ChosenID) || (Chosen && Chosen->ExclusiveWithQuestIDs.Contains(QuestID));
		if (bStillOpen && bExclusive)
		{
			return true;
		}
	}
	return false;
}

bool UShadowGodsQuestSubsystem::HasCompletedRequiredQuests(const AShadowGodsPlayerState* PlayerState) const
{
	if (!PlayerState)
	{
		return false;
	}

	for (const FName& QuestID : GetQuestOrder())
	{
		const FST_QuestDefinition* Quest = FindQuest(QuestID);
		if (!Quest || Quest->bOptional || !IsAvailableTo(*Quest, PlayerState))
		{
			continue;
		}
		// A required quest a choice closed is done with (the Sunwound's bargain: sworn or refused).
		const FShadowGodsQuestProgress* Entry = PlayerState->FindQuestProgress(QuestID);
		if (!Entry || (Entry->State != EShadowGodsQuestState::Completed && Entry->State != EShadowGodsQuestState::Closed))
		{
			return false;
		}
	}
	return true;
}

void UShadowGodsQuestSubsystem::ForceCompleteQuest(AShadowGodsPlayerState* PlayerState, FName QuestID)
{
	const FShadowGodsQuestProgress* Entry = PlayerState ? PlayerState->FindQuestProgress(QuestID) : nullptr;
	if (Entry && Entry->State == EShadowGodsQuestState::Active)
	{
		CompleteQuest(PlayerState, QuestID);
	}
}

void UShadowGodsQuestSubsystem::TickLocationObjectives()
{
	UWorld* World = GetWorld();
	AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	const UShadowGodsSliceWorldSubsystem* Slice = World ? World->GetSubsystem<UShadowGodsSliceWorldSubsystem>() : nullptr;
	if (!GameState || !Slice)
	{
		return;
	}

	for (APlayerState* BasePlayerState : GameState->PlayerArray)
	{
		AShadowGodsPlayerState* PlayerState = Cast<AShadowGodsPlayerState>(BasePlayerState);
		const APawn* Pawn = PlayerState ? PlayerState->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}

		const TArray<FShadowGodsQuestProgress> Snapshot = PlayerState->QuestLog;
		for (const FShadowGodsQuestProgress& Entry : Snapshot)
		{
			// Re-read: completing one quest can close another in the same pass.
			const FShadowGodsQuestProgress* Live = PlayerState->FindQuestProgress(Entry.QuestID);
			const FST_QuestDefinition* Quest = FindQuest(Entry.QuestID);
			FVector Location;
			if (Live && Live->State == EShadowGodsQuestState::Active && Quest
				&& Quest->ObjectiveType == EShadowGodsQuestObjectiveType::ReachLocation
				&& Slice->GetPointOfInterest(Quest->ObjectiveTargetID, Location)
				&& IsWithinReach(Location, Pawn->GetActorLocation()))
			{
				CompleteQuest(PlayerState, Entry.QuestID);
			}
		}
	}
}
