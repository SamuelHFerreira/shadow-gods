#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Net/ShadowGodsNpcDialogueProvider.h"
#include "GameplayTagsManager.h"

// What an NPC's dialogue request tells the Control Plane about the player, and the limits that
// request must stay inside (ShadowGodsNpcDialogue in Net/ShadowGodsNpcDialogueProvider.h). A request
// over a limit is rejected with a 400 and the player only hears the canned line.

namespace ShadowGodsNpcDialogueTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** The first Count registered tags whose name starts with Prefix. */
	TArray<FGameplayTag> RegisteredTags(const TCHAR* Prefix, int32 Count)
	{
		FGameplayTagContainer All;
		UGameplayTagsManager::Get().RequestAllGameplayTags(All, true);

		TArray<FGameplayTag> Found;
		for (const FGameplayTag& Tag : All)
		{
			if (Found.Num() < Count && Tag.ToString().StartsWith(Prefix))
			{
				Found.Add(Tag);
			}
		}
		return Found;
	}

	/** The tags in a container, added in the order given (a container keeps its tags in that order). */
	FGameplayTagContainer ToContainer(const TArray<FGameplayTag>& Tags)
	{
		FGameplayTagContainer Container;
		for (const FGameplayTag& Tag : Tags)
		{
			Container.AddTag(Tag);
		}
		return Container;
	}

	TArray<FString> Names(const TCHAR* Prefix, int32 Count)
	{
		TArray<FString> Result;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Result.Add(FString::Printf(TEXT("%s%d"), Prefix, Index));
		}
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsDialogueContextOrderTest, "ShadowGods.Net.DialogueContextTagsNewestFirst", ShadowGodsNpcDialogueTests::Flags)
bool FShadowGodsDialogueContextOrderTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsNpcDialogueTests;

	const TArray<FGameplayTag> Quests = RegisteredTags(TEXT("Quest_"), 30);
	const TArray<FGameplayTag> Events = RegisteredTags(TEXT("Event_"), 5);
	if (!TestEqual(TEXT("30 quest tags are registered"), Quests.Num(), 30) || !TestEqual(TEXT("5 world event tags are registered"), Events.Num(), 5))
	{
		return false;
	}

	// Newest quest, newest event, the next newest of each, ... and on with the quests once the events run out.
	const TArray<FString> Tags = ShadowGodsNpcDialogue::BuildWorldContextTags(ToContainer(Quests), ToContainer(Events));
	TestEqual(TEXT("Every tag is listed once"), Tags.Num(), 35);
	if (Tags.Num() == 35)
	{
		for (int32 Back = 0; Back < 5; ++Back)
		{
			TestEqual(*FString::Printf(TEXT("Quest %d back from the newest"), Back), Tags[Back * 2], Quests[29 - Back].ToString());
			TestEqual(*FString::Printf(TEXT("World event %d back from the newest"), Back), Tags[Back * 2 + 1], Events[4 - Back].ToString());
		}
		for (int32 Back = 5; Back < 30; ++Back)
		{
			TestEqual(*FString::Printf(TEXT("Quest %d back from the newest"), Back), Tags[10 + Back - 5], Quests[29 - Back].ToString());
		}
	}

	// What goes to the Control Plane is the front of that list: every world event and the newest quests, not the oldest.
	TArray<FString> Sent = Tags;
	TestEqual(TEXT("Fitting drops what is over the limit"), ShadowGodsNpcDialogue::FitWorldContextTags(Sent), 15);
	TestEqual(TEXT("...leaving exactly the limit"), Sent.Num(), ShadowGodsNpcDialogue::MaxWorldContextTags);
	TestTrue(TEXT("...with the newest quest"), Sent.Contains(Quests[29].ToString()));
	TestTrue(TEXT("...and the oldest quest that fits"), Sent.Contains(Quests[15].ToString()));
	TestFalse(TEXT("...but not the one before it"), Sent.Contains(Quests[14].ToString()));
	for (const FGameplayTag& Event : Events)
	{
		TestTrue(*FString::Printf(TEXT("...and every world event (%s)"), *Event.ToString()), Sent.Contains(Event.ToString()));
	}

	// One kind alone is listed newest first, and nothing done means nothing to tell.
	const TArray<FString> OnlyQuests = ShadowGodsNpcDialogue::BuildWorldContextTags(ToContainer(Quests), FGameplayTagContainer::EmptyContainer);
	TestEqual(TEXT("Only quests: all of them"), OnlyQuests.Num(), 30);
	TestTrue(TEXT("Only quests: the newest first"), OnlyQuests.Num() == 30 && OnlyQuests[0] == Quests[29].ToString() && OnlyQuests[29] == Quests[0].ToString());
	const TArray<FString> OnlyEvents = ShadowGodsNpcDialogue::BuildWorldContextTags(FGameplayTagContainer::EmptyContainer, ToContainer(Events));
	TestTrue(TEXT("Only world events: the newest first"), OnlyEvents.Num() == 5 && OnlyEvents[0] == Events[4].ToString() && OnlyEvents[4] == Events[0].ToString());
	TestEqual(TEXT("Nothing done: no tags"), ShadowGodsNpcDialogue::BuildWorldContextTags(FGameplayTagContainer::EmptyContainer, FGameplayTagContainer::EmptyContainer).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsDialogueContextFitTest, "ShadowGods.Net.DialogueContextTagsFitTheControlPlane", ShadowGodsNpcDialogueTests::Flags)
bool FShadowGodsDialogueContextFitTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsNpcDialogue;
	using namespace ShadowGodsNpcDialogueTests;

	// Too many: the front is kept, in order.
	const TArray<FString> Many = Names(TEXT("Tag_"), MaxWorldContextTags + 7);
	TArray<FString> Sent = Many;
	TestEqual(TEXT("Seven too many are dropped"), FitWorldContextTags(Sent), 7);
	TArray<FString> Front;
	Front.Append(Many.GetData(), MaxWorldContextTags);
	TestTrue(TEXT("...from the back of the list"), Sent == Front);

	// Exactly at the limits is sent untouched.
	TArray<FString> AtLimit = Names(TEXT("Tag_"), MaxWorldContextTags);
	AtLimit.Last() = FString::ChrN(MaxWorldContextTagLength, TEXT('x'));
	const TArray<FString> AtLimitBefore = AtLimit;
	TestEqual(TEXT("At the limits nothing is dropped"), FitWorldContextTags(AtLimit), 0);
	TestTrue(TEXT("...and nothing changes"), AtLimit == AtLimitBefore);

	// Empty and over-long tags are rejected by the Control Plane, so they go - and don't cost a real tag its place.
	TArray<FString> Odd = { TEXT("Quest_A"), FString(), FString::ChrN(MaxWorldContextTagLength + 1, TEXT('x')), TEXT("Event_B") };
	TestEqual(TEXT("An empty and an over-long tag are dropped"), FitWorldContextTags(Odd), 2);
	TestTrue(TEXT("...the rest stay in order"), Odd == TArray<FString>({ TEXT("Quest_A"), TEXT("Event_B") }));

	TArray<FString> BadFirst = Names(TEXT("Tag_"), MaxWorldContextTags);
	BadFirst.Insert(FString(), 0);
	TestEqual(TEXT("A bad tag ahead of a full list is dropped"), FitWorldContextTags(BadFirst), 1);
	TestTrue(TEXT("...and the full list is still sent"), BadFirst == Names(TEXT("Tag_"), MaxWorldContextTags));

	TArray<FString> None;
	TestEqual(TEXT("No tags: nothing to drop"), FitWorldContextTags(None), 0);
	return true;
}

#endif
