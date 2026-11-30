#include "Net/ShadowGodsNpcDialogueProvider.h"

TArray<FString> ShadowGodsNpcDialogue::BuildWorldContextTags(const FGameplayTagContainer& CompletedQuests, const FGameplayTagContainer& WorldEvents)
{
	const TArray<FGameplayTag>& Quests = CompletedQuests.GetGameplayTagArray();
	const TArray<FGameplayTag>& Events = WorldEvents.GetGameplayTagArray();

	TArray<FString> Tags;
	Tags.Reserve(Quests.Num() + Events.Num());
	for (int32 Back = 1; Back <= FMath::Max(Quests.Num(), Events.Num()); ++Back)
	{
		if (Back <= Quests.Num())
		{
			Tags.Add(Quests[Quests.Num() - Back].ToString());
		}
		if (Back <= Events.Num())
		{
			Tags.Add(Events[Events.Num() - Back].ToString());
		}
	}
	return Tags;
}

int32 ShadowGodsNpcDialogue::FitWorldContextTags(TArray<FString>& Tags)
{
	const int32 Before = Tags.Num();
	Tags.RemoveAll([](const FString& Tag) { return Tag.IsEmpty() || Tag.Len() > MaxWorldContextTagLength; });
	if (Tags.Num() > MaxWorldContextTags)
	{
		Tags.SetNum(MaxWorldContextTags);
	}
	return Before - Tags.Num();
}
