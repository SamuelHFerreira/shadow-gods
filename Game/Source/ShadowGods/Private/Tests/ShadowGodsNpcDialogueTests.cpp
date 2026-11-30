#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/ShadowGodsTestWorld.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Net/ShadowGodsNPCActor.h"
#include "Net/ShadowGodsNpcDialogueProvider.h"
#include "Dom/JsonObject.h"
#include "GameplayTagsManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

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

	constexpr int32 QuestCount = 30;
	constexpr int32 EventCount = 5;
	const int32 Limit = ShadowGodsNpcDialogue::MaxWorldContextTags;

	const TArray<FGameplayTag> Quests = RegisteredTags(TEXT("Quest_"), QuestCount);
	const TArray<FGameplayTag> Events = RegisteredTags(TEXT("Event_"), EventCount);
	if (!TestEqual(*FString::Printf(TEXT("%d quest tags are registered"), QuestCount), Quests.Num(), QuestCount)
		|| !TestEqual(*FString::Printf(TEXT("%d world event tags are registered"), EventCount), Events.Num(), EventCount))
	{
		return false;
	}
	if (!TestTrue(TEXT("The tags here outnumber the limit (raise QuestCount when MaxWorldContextTags goes up)"), QuestCount + EventCount > Limit))
	{
		return false;
	}

	// Newest quest, newest event, the next newest of each, ... and on with the quests once the events run out.
	const TArray<FString> Tags = ShadowGodsNpcDialogue::BuildWorldContextTags(ToContainer(Quests), ToContainer(Events));
	if (!TestEqual(TEXT("Every tag is listed once"), Tags.Num(), QuestCount + EventCount))
	{
		return false; // everything below indexes into the list
	}
	for (int32 Back = 0; Back < EventCount; ++Back)
	{
		TestEqual(*FString::Printf(TEXT("Quest %d back from the newest"), Back), Tags[Back * 2], Quests[QuestCount - 1 - Back].ToString());
		TestEqual(*FString::Printf(TEXT("World event %d back from the newest"), Back), Tags[Back * 2 + 1], Events[EventCount - 1 - Back].ToString());
	}
	for (int32 Back = EventCount; Back < QuestCount; ++Back)
	{
		TestEqual(*FString::Printf(TEXT("Quest %d back from the newest"), Back), Tags[EventCount * 2 + Back - EventCount], Quests[QuestCount - 1 - Back].ToString());
	}

	// What goes to the Control Plane is the front of that list: the newest of both kinds, not the oldest quest.
	TArray<FString> Sent = Tags;
	TestEqual(TEXT("Fitting drops what is over the limit"), ShadowGodsNpcDialogue::FitWorldContextTags(Sent), Tags.Num() - Limit);
	TestEqual(TEXT("...leaving exactly the limit"), Sent.Num(), Limit);
	TArray<FString> Front;
	Front.Append(Tags.GetData(), Limit);
	TestTrue(TEXT("...the front of the list, in order"), Sent == Front);
	TestTrue(TEXT("...with the newest quest"), Sent.Contains(Quests.Last().ToString()));
	TestTrue(TEXT("...and the newest world event"), Sent.Contains(Events.Last().ToString()));
	TestFalse(TEXT("...but not the oldest quest"), Sent.Contains(Quests[0].ToString()));
	if (Limit >= EventCount * 2)
	{
		for (const FGameplayTag& Event : Events)
		{
			TestTrue(*FString::Printf(TEXT("...and every world event (%s)"), *Event.ToString()), Sent.Contains(Event.ToString()));
		}
	}

	// One kind alone is listed newest first, and nothing done means nothing to tell.
	const TArray<FString> OnlyQuests = ShadowGodsNpcDialogue::BuildWorldContextTags(ToContainer(Quests), FGameplayTagContainer::EmptyContainer);
	TestEqual(TEXT("Only quests: all of them"), OnlyQuests.Num(), QuestCount);
	TestTrue(TEXT("Only quests: the newest first"), OnlyQuests.Num() == QuestCount && OnlyQuests[0] == Quests.Last().ToString() && OnlyQuests.Last() == Quests[0].ToString());
	const TArray<FString> OnlyEvents = ShadowGodsNpcDialogue::BuildWorldContextTags(FGameplayTagContainer::EmptyContainer, ToContainer(Events));
	TestTrue(TEXT("Only world events: the newest first"), OnlyEvents.Num() == EventCount && OnlyEvents[0] == Events.Last().ToString() && OnlyEvents.Last() == Events[0].ToString());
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsDialogueRequestBodyTest, "ShadowGods.Net.DialogueRequestBodyFitsTheControlPlane", ShadowGodsNpcDialogueTests::Flags)
bool FShadowGodsDialogueRequestBodyTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsNpcDialogue;
	using namespace ShadowGodsNpcDialogueTests;

	auto Parse = [](const FString& Body)
	{
		TSharedPtr<FJsonObject> Json;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Json);
		return Json;
	};

	// A long history with an empty tag and an over-long one in it: what the Control Plane would answer with a 400.
	TArray<FString> Tags = Names(TEXT("Quest_"), MaxWorldContextTags * 15);
	Tags.Insert(FString(), 2);
	Tags.Insert(FString::ChrN(MaxWorldContextTagLength + 1, TEXT('x')), 4);

	const TSharedPtr<FJsonObject> Json = Parse(MakeDialogueRequestBody(TEXT("NULL:Player-1"), TEXT("Hello."), Tags));
	if (!TestTrue(TEXT("The body is a JSON object"), Json.IsValid()))
	{
		return false;
	}

	// The Control Plane's schema is strict: these three keys and no others.
	TestEqual(TEXT("Exactly three keys"), Json->Values.Num(), 3);
	TestTrue(TEXT("...playerId, playerLine and worldContextTags"), Json->HasField(TEXT("playerId")) && Json->HasField(TEXT("playerLine")) && Json->HasField(TEXT("worldContextTags")));
	TestEqual(TEXT("playerId"), Json->GetStringField(TEXT("playerId")), FString(TEXT("NULL:Player-1")));
	TestEqual(TEXT("playerLine"), Json->GetStringField(TEXT("playerLine")), FString(TEXT("Hello.")));

	const TArray<TSharedPtr<FJsonValue>>* Sent = nullptr;
	if (!TestTrue(TEXT("worldContextTags is an array"), Json->TryGetArrayField(TEXT("worldContextTags"), Sent)) || !Sent)
	{
		return false;
	}
	TestEqual(TEXT("At most the limit is sent"), Sent->Num(), MaxWorldContextTags);

	bool bAllFit = true;
	TArray<FString> SentNames;
	for (const TSharedPtr<FJsonValue>& Value : *Sent)
	{
		FString Tag;
		const bool bIsString = Value.IsValid() && Value->TryGetString(Tag);
		bAllFit &= bIsString && !Tag.IsEmpty() && Tag.Len() <= MaxWorldContextTagLength;
		SentNames.Add(Tag);
	}
	TestTrue(TEXT("Every tag sent is a string of 1 to the limit characters"), bAllFit);

	// The front of the list went: the first good tags, in order, with the bad ones skipped.
	TestTrue(TEXT("The first tags are the first good ones"), SentNames == Names(TEXT("Quest_"), MaxWorldContextTags));

	// No tags: still an (empty) array, which the schema accepts.
	const TSharedPtr<FJsonObject> NoTags = Parse(MakeDialogueRequestBody(TEXT("p"), TEXT("Hello."), {}));
	const TArray<TSharedPtr<FJsonValue>>* Empty = nullptr;
	TestTrue(TEXT("No tags: worldContextTags is an empty array"), NoTags.IsValid() && NoTags->TryGetArrayField(TEXT("worldContextTags"), Empty) && Empty && Empty->Num() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsNpcDialogueContextTest, "ShadowGods.Net.NpcDialogueContextFromThePlayerAndTheWorld", ShadowGodsNpcDialogueTests::Flags)
bool FShadowGodsNpcDialogueContextTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsNpcDialogueTests;

	const TArray<FGameplayTag> Quests = RegisteredTags(TEXT("Quest_"), 12);
	const TArray<FGameplayTag> Events = RegisteredTags(TEXT("Event_"), 4);
	if (!TestEqual(TEXT("12 quest tags are registered"), Quests.Num(), 12) || !TestEqual(TEXT("4 world event tags are registered"), Events.Num(), 4))
	{
		return false;
	}

	FShadowGodsTestWorld TestWorld;
	AShadowGodsGameState* GameState = TestWorld.World->GetGameState<AShadowGodsGameState>();
	AShadowGodsPlayerState* Player = TestWorld.Spawn<AShadowGodsPlayerState>();
	AShadowGodsPlayerState* Bystander = TestWorld.Spawn<AShadowGodsPlayerState>();
	AShadowGodsNPCActor* Npc = TestWorld.Spawn<AShadowGodsNPCActor>();
	if (!TestNotNull(TEXT("A game state"), GameState) || !TestNotNull(TEXT("A player"), Player) || !TestNotNull(TEXT("A bystander"), Bystander) || !TestNotNull(TEXT("An NPC"), Npc))
	{
		return false;
	}
	if (!TestTrue(TEXT("No world event has happened yet"), GameState->WorldStateTags.IsEmpty()))
	{
		return false;
	}

	// The player completes the quests and the world sets the events, each in this order.
	for (const FGameplayTag& Quest : Quests)
	{
		Player->MarkQuestComplete(Quest);
	}
	for (const FGameplayTag& Event : Events)
	{
		GameState->SetWorldStateTag(Event, true);
	}

	// The NPC tells the Control Plane about this player's quests and the world's events, newest of each first...
	const TArray<FString> Tags = Npc->GetWorldContextTags(Player);
	TestTrue(TEXT("The player's quests and the world's events, newest first"), Tags == ShadowGodsNpcDialogue::BuildWorldContextTags(ToContainer(Quests), ToContainer(Events)));
	TestTrue(TEXT("The newest quest leads, then the newest world event"), Tags.Num() > 1 && Tags[0] == Quests.Last().ToString() && Tags[1] == Events.Last().ToString());

	// ...and only that player's quests: someone who did nothing (or nobody) hears about the world alone.
	const TArray<FString> WorldOnly = ShadowGodsNpcDialogue::BuildWorldContextTags(FGameplayTagContainer::EmptyContainer, ToContainer(Events));
	TestTrue(TEXT("A bystander's tags are the world's events only"), Npc->GetWorldContextTags(Bystander) == WorldOnly);
	TestTrue(TEXT("Without a player the tags are the world's events only"), Npc->GetWorldContextTags(nullptr) == WorldOnly);
	return true;
}

#endif
