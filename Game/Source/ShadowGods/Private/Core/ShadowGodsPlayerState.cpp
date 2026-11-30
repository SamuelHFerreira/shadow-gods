#include "Core/ShadowGodsPlayerState.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Net/UnrealNetwork.h"

AShadowGodsPlayerState::AShadowGodsPlayerState()
{
	InventoryComponent = CreateDefaultSubobject<UShadowGodsInventoryComponent>(TEXT("InventoryComponent"));
}

void AShadowGodsPlayerState::MarkQuestComplete(FGameplayTag QuestTag)
{
	if (HasAuthority())
	{
		CompletedQuestTags.AddTag(QuestTag);
	}
}

const FShadowGodsQuestProgress* AShadowGodsPlayerState::FindQuestProgress(FName QuestID) const
{
	return QuestLog.FindByPredicate([QuestID](const FShadowGodsQuestProgress& Entry) { return Entry.QuestID == QuestID; });
}

FShadowGodsQuestProgress* AShadowGodsPlayerState::FindQuestProgressMutable(FName QuestID)
{
	return QuestLog.FindByPredicate([QuestID](const FShadowGodsQuestProgress& Entry) { return Entry.QuestID == QuestID; });
}

EShadowGodsAbilityInputID AShadowGodsPlayerState::ClaimNextFreeAbilitySlot()
{
	static const EShadowGodsAbilityInputID Slots[4] = {
		EShadowGodsAbilityInputID::Ability1, EShadowGodsAbilityInputID::Ability2,
		EShadowGodsAbilityInputID::Ability3, EShadowGodsAbilityInputID::Ability4
	};

	if (!HasAuthority() || NextFreeAbilitySlotIndex >= 4)
	{
		return EShadowGodsAbilityInputID::None;
	}

	return Slots[NextFreeAbilitySlotIndex++];
}

void AShadowGodsPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AShadowGodsPlayerState, RaceID);
	DOREPLIFETIME(AShadowGodsPlayerState, ClassID);
	DOREPLIFETIME(AShadowGodsPlayerState, UnlockedTalentIDs);
	DOREPLIFETIME(AShadowGodsPlayerState, CompletedQuestTags);
	DOREPLIFETIME(AShadowGodsPlayerState, TalentPoints);
	DOREPLIFETIME(AShadowGodsPlayerState, Currency);
	DOREPLIFETIME(AShadowGodsPlayerState, CharacterLevel);
	DOREPLIFETIME(AShadowGodsPlayerState, NextFreeAbilitySlotIndex);
	DOREPLIFETIME(AShadowGodsPlayerState, Experience);
	DOREPLIFETIME(AShadowGodsPlayerState, QuestLog);
	DOREPLIFETIME(AShadowGodsPlayerState, bCharacterInitialized);
	DOREPLIFETIME(AShadowGodsPlayerState, Deaths);
	DOREPLIFETIME(AShadowGodsPlayerState, EnemiesKilled);
	DOREPLIFETIME(AShadowGodsPlayerState, bCompletedVerticalSlice);
	DOREPLIFETIME(AShadowGodsPlayerState, CompletionTimeSeconds);
	DOREPLIFETIME(AShadowGodsPlayerState, CharacterCreatedAtSeconds);
	DOREPLIFETIME(AShadowGodsPlayerState, RespawnPointID);
	DOREPLIFETIME(AShadowGodsPlayerState, DiscoveredMoorings);
}
