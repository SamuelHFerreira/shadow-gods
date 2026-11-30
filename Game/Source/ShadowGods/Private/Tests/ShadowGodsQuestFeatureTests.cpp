#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/ShadowGodsTestWorld.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "Quests/ShadowGodsQuestSubsystem.h"
#include "Quests/ShadowGodsQuestTypes.h"
#include "World/ShadowGodsContinentTypes.h"
#include "Engine/DataTable.h"
#include "GameplayTagsManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// The quest features the four kingdoms need (AnyOf, Choice, one-way closing, 3D reach, the level
// cap) on small made-up quest tables, and the data-part merge and tag files on the real data.

namespace ShadowGodsQuestFeatureTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	const TCHAR* Header = TEXT("Name,QuestID,DisplayName,ObjectiveText,PrerequisiteQuestIDs,ObjectiveType,ObjectiveTargetID,ObjectiveCount,ObjectiveLocationID,")
		TEXT("RestrictedToClassIDs,bOptional,RewardExperience,RewardCurrency,RewardTalentPoints,RewardItemID,RewardItemCount,RewardTalentID,RewardClassID,")
		TEXT("CompletionWorldEventID,CompletionText,bEndsVerticalSlice,AnyPrerequisiteQuestIDs,ExclusiveWithQuestIDs,ClosesQuestIDs,ObjectiveTimeLimitSeconds\n");

	/** One made-up quest: talk to Npc (npc_<ID> when empty); arrays are written "A,B". */
	struct FTestQuest
	{
		const TCHAR* ID;
		const TCHAR* Prerequisites = TEXT("");
		const TCHAR* AnyOf = TEXT("");
		const TCHAR* ExclusiveWith = TEXT("");
		const TCHAR* Closes = TEXT("");
		const TCHAR* Npc = TEXT("");
		bool bOptional = true;
	};

	FString Array(const TCHAR* IDs)
	{
		return FCString::Strlen(IDs) > 0 ? FString::Printf(TEXT("\"(%s)\""), IDs) : FString();
	}

	FString ToCsv(const TArray<FTestQuest>& Quests)
	{
		FString Csv = Header;
		for (const FTestQuest& Quest : Quests)
		{
			const FString Npc = FCString::Strlen(Quest.Npc) > 0 ? FString(Quest.Npc) : FString::Printf(TEXT("npc_%s"), Quest.ID);
			Csv += FString::Printf(TEXT("%s,%s,Test %s,Do %s.,%s,TalkToNpc,%s,1,POI_Test,,%s,0,0,0,,0,,,,Line of %s.,False,%s,%s,%s,0\n"),
				Quest.ID, Quest.ID, Quest.ID, Quest.ID, *Array(Quest.Prerequisites), *Npc, Quest.bOptional ? TEXT("True") : TEXT("False"),
				Quest.ID, *Array(Quest.AnyOf), *Array(Quest.ExclusiveWith), *Array(Quest.Closes));
		}
		return Csv;
	}

	UDataTable* MakeQuestTable(FAutomationTestBase& Test, const TArray<FTestQuest>& Quests)
	{
		UDataTable* Table = NewObject<UDataTable>(GetTransientPackage(), NAME_None, RF_Transient);
		Table->RowStruct = FST_QuestDefinition::StaticStruct();
		for (const FString& Problem : Table->CreateTableFromCSVString(ToCsv(Quests)))
		{
			Test.AddError(FString::Printf(TEXT("Test quest table: %s"), *Problem));
		}
		return Table;
	}

	/** A test world whose quests come from Quests, and players to put through them. */
	struct FQuestWorld
	{
		FShadowGodsTestWorld TestWorld;
		UShadowGodsQuestSubsystem* Quests = nullptr;

		FQuestWorld(FAutomationTestBase& Test, const TArray<FTestQuest>& Rows)
		{
			// Made-up quests are not gameplay tags; completing one says so in the log.
			Test.AddExpectedMessagePlain(TEXT("is not a registered gameplay tag"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1);
			Quests = UShadowGodsQuestSubsystem::Get(TestWorld.World);
			if (Quests)
			{
				Quests->SetQuestTableOverride(MakeQuestTable(Test, Rows));
			}
		}

		AShadowGodsPlayerState* NewPlayer()
		{
			AShadowGodsPlayerState* PlayerState = TestWorld.Spawn<AShadowGodsPlayerState>();
			if (Quests && PlayerState)
			{
				Quests->InitializeForPlayer(PlayerState);
			}
			return PlayerState;
		}

		TArray<FString> Talk(AShadowGodsPlayerState* PlayerState, const TCHAR* Npc)
		{
			TArray<FString> Lines;
			Quests->NotifyTalkedTo(PlayerState, Npc, Npc, Lines);
			return Lines;
		}
	};

	EShadowGodsQuestState StateOf(const AShadowGodsPlayerState* PlayerState, const TCHAR* QuestID)
	{
		const FShadowGodsQuestProgress* Entry = PlayerState->FindQuestProgress(QuestID);
		return Entry ? Entry->State : EShadowGodsQuestState::Locked;
	}

	/** Quests whose ExclusiveWithQuestIDs name a quest that does not name them back (or is missing, or is themselves). */
	TArray<FString> FindAsymmetricExclusions(const UDataTable& Quests)
	{
		TArray<FString> Problems;
		for (const TPair<FName, uint8*>& Row : Quests.GetRowMap())
		{
			const FST_QuestDefinition& Quest = *reinterpret_cast<const FST_QuestDefinition*>(Row.Value);
			for (const FName& Other : Quest.ExclusiveWithQuestIDs)
			{
				const FST_QuestDefinition* OtherQuest = Quests.FindRow<FST_QuestDefinition>(Other, TEXT("Test"), false);
				if (Other == Row.Key)
				{
					Problems.Add(FString::Printf(TEXT("%s is exclusive with itself"), *Row.Key.ToString()));
				}
				else if (!OtherQuest)
				{
					Problems.Add(FString::Printf(TEXT("%s is exclusive with %s, which is not a quest"), *Row.Key.ToString(), *Other.ToString()));
				}
				else if (!OtherQuest->ExclusiveWithQuestIDs.Contains(Row.Key))
				{
					Problems.Add(FString::Printf(TEXT("%s is exclusive with %s, but %s does not name %s back"), *Row.Key.ToString(), *Other.ToString(), *Other.ToString(), *Row.Key.ToString()));
				}
			}
		}
		return Problems;
	}

	/** The tag names a tag ini declares (+GameplayTagList=(Tag="X",...) lines, comments skipped). */
	TArray<FString> ReadDeclaredTags(const FString& IniPath)
	{
		TArray<FString> Tags;
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *IniPath);
		for (const FString& Line : Lines)
		{
			const FString Trimmed = Line.TrimStart();
			const int32 Start = Trimmed.Find(TEXT("Tag=\""));
			if (Trimmed.StartsWith(TEXT(";")) || !Trimmed.Contains(TEXT("GameplayTagList")) || Start == INDEX_NONE)
			{
				continue;
			}
			const int32 NameStart = Start + 5;
			const int32 End = Trimmed.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, NameStart);
			if (End > NameStart)
			{
				Tags.Add(Trimmed.Mid(NameStart, End - NameStart));
			}
		}
		return Tags;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsAnyOfActivatesOnFirstTest, "ShadowGods.Quests.AnyOfActivatesOnFirst", ShadowGodsQuestFeatureTests::Flags)
bool FShadowGodsAnyOfActivatesOnFirstTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsQuestFeatureTests;
	FQuestWorld World(*this, {
		{ TEXT("Quest_T_Start") },
		{ TEXT("Quest_T_Left"), TEXT("Quest_T_Start") },
		{ TEXT("Quest_T_Right"), TEXT("Quest_T_Start") },
		// Either branch will do (Quest_WM_FourCrowns: sworn or bitten).
		{ TEXT("Quest_T_Merge"), TEXT(""), TEXT("Quest_T_Left,Quest_T_Right") },
		// All of the regular prerequisites, and one of the any-of list.
		{ TEXT("Quest_T_Gated"), TEXT("Quest_T_Right"), TEXT("Quest_T_Left,Quest_T_Start") },
	});
	AShadowGodsPlayerState* Player = World.NewPlayer();
	if (!TestNotNull(TEXT("Quest subsystem"), World.Quests) || !TestNotNull(TEXT("Player"), Player))
	{
		return false;
	}

	TestEqual(TEXT("The opener is active"), StateOf(Player, TEXT("Quest_T_Start")), EShadowGodsQuestState::Active);
	TestEqual(TEXT("An any-of quest waits while none of its list is done"), StateOf(Player, TEXT("Quest_T_Merge")), EShadowGodsQuestState::Locked);

	World.Talk(Player, TEXT("npc_Quest_T_Start"));
	TestEqual(TEXT("Both branches open"), StateOf(Player, TEXT("Quest_T_Right")), EShadowGodsQuestState::Active);
	TestEqual(TEXT("Still no branch done"), StateOf(Player, TEXT("Quest_T_Merge")), EShadowGodsQuestState::Locked);
	TestEqual(TEXT("Its any-of list has a completed quest, but a regular prerequisite is missing"), StateOf(Player, TEXT("Quest_T_Gated")), EShadowGodsQuestState::Locked);

	World.Talk(Player, TEXT("npc_Quest_T_Left"));
	TestEqual(TEXT("The first branch done opens the any-of quest"), StateOf(Player, TEXT("Quest_T_Merge")), EShadowGodsQuestState::Active);
	TestEqual(TEXT("The gated quest still needs its regular prerequisite"), StateOf(Player, TEXT("Quest_T_Gated")), EShadowGodsQuestState::Locked);

	World.Talk(Player, TEXT("npc_Quest_T_Right"));
	TestEqual(TEXT("The second branch changes nothing for the any-of quest"), StateOf(Player, TEXT("Quest_T_Merge")), EShadowGodsQuestState::Active);
	TestEqual(TEXT("All regular prerequisites and one of the list: open"), StateOf(Player, TEXT("Quest_T_Gated")), EShadowGodsQuestState::Active);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsChoiceClosesTheOthersTest, "ShadowGods.Quests.ChoiceClosesTheOthers", ShadowGodsQuestFeatureTests::Flags)
bool FShadowGodsChoiceClosesTheOthersTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsQuestFeatureTests;
	FQuestWorld World(*this, {
		{ TEXT("Quest_T_Council") },
		// A three-way faction choice, written symmetrically.
		{ TEXT("Quest_T_SideA"), TEXT("Quest_T_Council"), TEXT(""), TEXT("Quest_T_SideB,Quest_T_SideC") },
		{ TEXT("Quest_T_SideB"), TEXT("Quest_T_Council"), TEXT(""), TEXT("Quest_T_SideA,Quest_T_SideC") },
		{ TEXT("Quest_T_SideC"), TEXT("Quest_T_Council"), TEXT(""), TEXT("Quest_T_SideA,Quest_T_SideB") },
		{ TEXT("Quest_T_AfterA"), TEXT("Quest_T_SideA") },
		{ TEXT("Quest_T_AfterAfterA"), TEXT("Quest_T_AfterA") },
		{ TEXT("Quest_T_EitherAOrC"), TEXT(""), TEXT("Quest_T_SideA,Quest_T_SideC") },
		{ TEXT("Quest_T_EitherAOrB"), TEXT(""), TEXT("Quest_T_SideA,Quest_T_SideB") },
		// A required bargain handed in to one NPC: the first in table order is the one taken.
		{ TEXT("Quest_T_Sworn"), TEXT("Quest_T_Council"), TEXT(""), TEXT("Quest_T_Refused"), TEXT(""), TEXT("npc_test_king"), false },
		{ TEXT("Quest_T_Refused"), TEXT("Quest_T_Council"), TEXT(""), TEXT("Quest_T_Sworn"), TEXT(""), TEXT("npc_test_king"), false },
		// Only one side of the data names the exclusion: it still works both ways.
		{ TEXT("Quest_T_OneSided"), TEXT("Quest_T_Council"), TEXT(""), TEXT("Quest_T_OtherSide") },
		{ TEXT("Quest_T_OtherSide"), TEXT("Quest_T_Council") },
	});
	AShadowGodsPlayerState* Player = World.NewPlayer();
	if (!TestNotNull(TEXT("Quest subsystem"), World.Quests) || !TestNotNull(TEXT("Player"), Player))
	{
		return false;
	}
	World.Talk(Player, TEXT("npc_Quest_T_Council"));
	TestEqual(TEXT("Every side is offered"), StateOf(Player, TEXT("Quest_T_SideC")), EShadowGodsQuestState::Active);
	TestTrue(TEXT("Required quests are not done yet"), !World.Quests->HasCompletedRequiredQuests(Player));

	World.Talk(Player, TEXT("npc_Quest_T_SideB"));
	TestEqual(TEXT("The chosen side completes"), StateOf(Player, TEXT("Quest_T_SideB")), EShadowGodsQuestState::Completed);
	TestEqual(TEXT("Side A closes"), StateOf(Player, TEXT("Quest_T_SideA")), EShadowGodsQuestState::Closed);
	TestEqual(TEXT("Side C closes"), StateOf(Player, TEXT("Quest_T_SideC")), EShadowGodsQuestState::Closed);

	World.Talk(Player, TEXT("npc_Quest_T_SideA"));
	TestEqual(TEXT("A closed quest cannot be handed in"), StateOf(Player, TEXT("Quest_T_SideA")), EShadowGodsQuestState::Closed);
	World.Quests->ForceCompleteQuest(Player, TEXT("Quest_T_SideC"));
	TestEqual(TEXT("Nor completed by force"), StateOf(Player, TEXT("Quest_T_SideC")), EShadowGodsQuestState::Closed);
	TestEqual(TEXT("A closed quest is no prerequisite: what follows it closes too"), StateOf(Player, TEXT("Quest_T_AfterA")), EShadowGodsQuestState::Closed);
	TestEqual(TEXT("And what follows that"), StateOf(Player, TEXT("Quest_T_AfterAfterA")), EShadowGodsQuestState::Closed);
	TestEqual(TEXT("An any-of quest whose every option closed closes"), StateOf(Player, TEXT("Quest_T_EitherAOrC")), EShadowGodsQuestState::Closed);
	TestEqual(TEXT("An any-of quest with the chosen side among its options opens"), StateOf(Player, TEXT("Quest_T_EitherAOrB")), EShadowGodsQuestState::Active);

	// One conversation, two exclusive hand-ins: NotifyTalkedTo re-reads the live state, so only
	// the first completes and the other is closed, not completed too.
	const TArray<FString> Lines = World.Talk(Player, TEXT("npc_test_king"));
	TestEqual(TEXT("Sworn completes"), StateOf(Player, TEXT("Quest_T_Sworn")), EShadowGodsQuestState::Completed);
	TestEqual(TEXT("Refused closes instead of completing as well"), StateOf(Player, TEXT("Quest_T_Refused")), EShadowGodsQuestState::Closed);
	TestEqual(TEXT("The king says one completion line"), Lines.Num(), 1);

	World.Talk(Player, TEXT("npc_Quest_T_OtherSide"));
	TestEqual(TEXT("Completing the unnamed side closes the side that names it"), StateOf(Player, TEXT("Quest_T_OneSided")), EShadowGodsQuestState::Closed);

	World.Talk(Player, TEXT("npc_Quest_T_EitherAOrB"));
	TestTrue(TEXT("A required quest closed by a choice counts as done"), World.Quests->HasCompletedRequiredQuests(Player));
	const FShadowGodsQuestProgress* Tracked = World.Quests->GetTrackedQuest(Player, true);
	TestTrue(TEXT("Nothing is left to track: closed quests never are"), Tracked == nullptr);

	// The bot's -AutoPlayChoose: a chosen quest comes first, its rivals are passed over.
	AShadowGodsPlayerState* Chooser = World.NewPlayer();
	World.Talk(Chooser, TEXT("npc_Quest_T_Council"));
	const TArray<FName> Choice = { TEXT("Quest_T_SideC"), TEXT("Quest_T_Refused") };
	const FShadowGodsQuestProgress* First = World.Quests->GetTrackedQuest(Chooser, true, Choice);
	TestTrue(TEXT("Without choices, the first quest of the choice in table order is tracked"), World.Quests->GetTrackedQuest(Chooser, false) && World.Quests->GetTrackedQuest(Chooser, false)->QuestID == TEXT("Quest_T_Sworn"));
	TestTrue(TEXT("With choices, a chosen open quest comes first"), First && First->QuestID == TEXT("Quest_T_SideC"));
	TestTrue(TEXT("Its rival is passed over"), World.Quests->IsPassedOverByChoice(Chooser, TEXT("Quest_T_SideA"), Choice));
	TestFalse(TEXT("A quest outside the choice is not"), World.Quests->IsPassedOverByChoice(Chooser, TEXT("Quest_T_OtherSide"), Choice));
	World.Talk(Chooser, TEXT("npc_Quest_T_SideC"));
	const FShadowGodsQuestProgress* Next = World.Quests->GetTrackedQuest(Chooser, true, Choice);
	TestTrue(TEXT("Then the other chosen quest, before its rival that comes first in the table"), Next && Next->QuestID == TEXT("Quest_T_Refused"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsClosesIsOneWayTest, "ShadowGods.Quests.ClosesIsOneWay", ShadowGodsQuestFeatureTests::Flags)
bool FShadowGodsClosesIsOneWayTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsQuestFeatureTests;
	FQuestWorld World(*this, {
		{ TEXT("Quest_T_Start") },
		{ TEXT("Quest_T_VoiceA"), TEXT("Quest_T_Start") },
		{ TEXT("Quest_T_VoiceB"), TEXT("Quest_T_Start") },
		{ TEXT("Quest_T_Never"), TEXT("Quest_T_VoiceA") },
		// Ashveil's Weighing: completing it closes the Voice rows the player never took.
		{ TEXT("Quest_T_Weighing"), TEXT("Quest_T_Start"), TEXT(""), TEXT(""), TEXT("Quest_T_VoiceA,Quest_T_VoiceB,Quest_T_Never"), TEXT(""), false },
	});

	// A player who weighs in first, then goes to the Weighing.
	AShadowGodsPlayerState* Voter = World.NewPlayer();
	if (!TestNotNull(TEXT("Quest subsystem"), World.Quests) || !TestNotNull(TEXT("Player"), Voter))
	{
		return false;
	}
	World.Talk(Voter, TEXT("npc_Quest_T_Start"));
	World.Talk(Voter, TEXT("npc_Quest_T_VoiceA"));
	TestEqual(TEXT("A closed-by quest completed first does not close the one that closes it"), StateOf(Voter, TEXT("Quest_T_Weighing")), EShadowGodsQuestState::Active);
	TestEqual(TEXT("Its follow-up opens"), StateOf(Voter, TEXT("Quest_T_Never")), EShadowGodsQuestState::Active);
	World.Talk(Voter, TEXT("npc_Quest_T_Weighing"));
	TestEqual(TEXT("The Weighing completes"), StateOf(Voter, TEXT("Quest_T_Weighing")), EShadowGodsQuestState::Completed);
	TestEqual(TEXT("A completed quest stays completed"), StateOf(Voter, TEXT("Quest_T_VoiceA")), EShadowGodsQuestState::Completed);
	TestEqual(TEXT("The voice not taken closes"), StateOf(Voter, TEXT("Quest_T_VoiceB")), EShadowGodsQuestState::Closed);
	TestEqual(TEXT("An active quest on the list closes"), StateOf(Voter, TEXT("Quest_T_Never")), EShadowGodsQuestState::Closed);

	// A player who goes straight to the Weighing.
	AShadowGodsPlayerState* Skipper = World.NewPlayer();
	World.Talk(Skipper, TEXT("npc_Quest_T_Start"));
	World.Talk(Skipper, TEXT("npc_Quest_T_Weighing"));
	TestEqual(TEXT("Voice A closes"), StateOf(Skipper, TEXT("Quest_T_VoiceA")), EShadowGodsQuestState::Closed);
	TestEqual(TEXT("Voice B closes"), StateOf(Skipper, TEXT("Quest_T_VoiceB")), EShadowGodsQuestState::Closed);
	TestEqual(TEXT("A locked quest on the list closes too"), StateOf(Skipper, TEXT("Quest_T_Never")), EShadowGodsQuestState::Closed);
	TestTrue(TEXT("Choices are per player: the first player's quests are untouched"), StateOf(Voter, TEXT("Quest_T_VoiceA")) == EShadowGodsQuestState::Completed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsReachLocationIs3DTest, "ShadowGods.Quests.ReachLocationIsThreeDimensional", ShadowGodsQuestFeatureTests::Flags)
bool FShadowGodsReachLocationIs3DTest::RunTest(const FString& Parameters)
{
	const FVector Point(1000.f, -2000.f, 100.f);
	TestTrue(TEXT("Standing on the point"), UShadowGodsQuestSubsystem::IsWithinReach(Point, Point + FVector(0.f, 0.f, -10.f)));
	TestTrue(TEXT("Within the radius across the ground"), UShadowGodsQuestSubsystem::IsWithinReach(Point, Point + FVector(400.f, 400.f, 0.f)));
	TestFalse(TEXT("Beyond the radius"), UShadowGodsQuestSubsystem::IsWithinReach(Point, Point + FVector(620.f, 0.f, 0.f)));
	TestTrue(TEXT("A few steps up a ramp"), UShadowGodsQuestSubsystem::IsWithinReach(Point, Point + FVector(0.f, 0.f, 350.f)));
	TestFalse(TEXT("A tier above, straight overhead"), UShadowGodsQuestSubsystem::IsWithinReach(Point, Point + FVector(0.f, 0.f, 450.f)));
	TestFalse(TEXT("The rim above a 300 m shaft"), UShadowGodsQuestSubsystem::IsWithinReach(Point, Point + FVector(0.f, 0.f, 30000.f)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsLevelsStopAtTheCapTest, "ShadowGods.Progression.LevelsStopAtTheCap", ShadowGodsQuestFeatureTests::Flags)
bool FShadowGodsLevelsStopAtTheCapTest::RunTest(const FString& Parameters)
{
	FShadowGodsTestWorld TestWorld;
	UShadowGodsProgressionSubsystem* Progression = TestWorld.GameInstance->GetSubsystem<UShadowGodsProgressionSubsystem>();
	AShadowGodsPlayerState* PlayerState = TestWorld.Spawn<AShadowGodsPlayerState>();
	if (!TestNotNull(TEXT("Progression"), Progression) || !TestNotNull(TEXT("Player"), PlayerState))
	{
		return false;
	}
	const int32 PointsBefore = PlayerState->TalentPoints;
	Progression->AddExperience(PlayerState, 200000);
	TestEqual(TEXT("Levels stop at the cap"), PlayerState->CharacterLevel, UShadowGodsProgressionSubsystem::MaxCharacterLevel);
	TestEqual(TEXT("One talent point per level gained, 19 from 1 to 20"), PlayerState->TalentPoints - PointsBefore, UShadowGodsProgressionSubsystem::MaxCharacterLevel - 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsExclusiveQuestsAreSymmetricTest, "ShadowGods.Data.ExclusiveQuestsAreSymmetric", ShadowGodsQuestFeatureTests::Flags)
bool FShadowGodsExclusiveQuestsAreSymmetricTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsQuestFeatureTests;

	// The check itself finds a one-sided exclusion.
	const UDataTable* Bad = MakeQuestTable(*this, {
		{ TEXT("Quest_T_A"), TEXT(""), TEXT(""), TEXT("Quest_T_B") },
		{ TEXT("Quest_T_B") },
	});
	TestEqual(TEXT("A one-sided exclusion is found"), FindAsymmetricExclusions(*Bad).Num(), 1);

	TArray<FString> Problems;
	const UDataTable* Quests = UShadowGodsDataSubsystem::LoadTable(GetTransientPackage(), TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct(), &Problems);
	if (!TestNotNull(TEXT("DT_Quests"), Quests))
	{
		return false;
	}
	for (const FString& Problem : FindAsymmetricExclusions(*Quests))
	{
		AddError(Problem);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsQuestPartsMergeInContinentOrderTest, "ShadowGods.Data.QuestPartsMergeInContinentOrder", ShadowGodsQuestFeatureTests::Flags)
bool FShadowGodsQuestPartsMergeInContinentOrderTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsQuestFeatureTests;

	// The order of the plan: Valcrest's own rows, the world thread, then the kingdoms as their
	// bands open, and the test site last.
	const TArray<FName> Expected = { TEXT("WorldThread"), TEXT("Ashveil"), TEXT("Tidemarch"), TEXT("Thistlewind"), TEXT("Sunwound"), TEXT("Proving") };
	TestEqual(TEXT("Data folders in DT_Continents order"), UShadowGodsDataSubsystem::GetDataFolders(), Expected);
	TestEqual(TEXT("DT_Quests merges Quests.csv parts"), FString(UShadowGodsDataSubsystem::GetPartName(TEXT("DT_Quests"))), FString(TEXT("Quests")));
	TestNull(TEXT("DT_Continents has no parts"), UShadowGodsDataSubsystem::GetPartName(TEXT("DT_Continents")));
	// Only continents with a registered site load their parts; every folder is listed on request.
	TArray<FName> Live;
	for (const FName& Folder : UShadowGodsDataSubsystem::GetDataFolders(nullptr, /*bLiveOnly*/ true))
	{
		Live.Add(Folder);
	}
	TestTrue(TEXT("Valcrest's world thread is live"), Live.Contains(FName(TEXT("WorldThread"))));
	TestTrue(TEXT("The Proving is live"), Live.Contains(FName(TEXT("Proving"))));
	TestEqual(TEXT("Live part files follow the live folders"), UShadowGodsDataSubsystem::GetPartFiles(TEXT("Quests")).Num(), Live.Num());
	const TArray<FString> Files = UShadowGodsDataSubsystem::GetPartFiles(TEXT("Quests"), nullptr, /*bLiveOnly*/ false);
	if (TestEqual(TEXT("One Quests.csv per data folder"), Files.Num(), Expected.Num()))
	{
		for (int32 Index = 0; Index < Files.Num(); ++Index)
		{
			const FString Suffix = FString::Printf(TEXT("Continents/%s/Quests.csv"), *Expected[Index].ToString());
			TestTrue(FString::Printf(TEXT("Part %d is %s"), Index, *Suffix), Files[Index].EndsWith(Suffix));
			TestTrue(FString::Printf(TEXT("%s exists (a header at least)"), *Suffix), FPaths::FileExists(Files[Index]));
		}
	}

	// Merging: rows follow the base and then each part in order; a row name already defined is a
	// problem and keeps its first definition; a skeleton part adds nothing, whatever its header.
	UDataTable* Table = MakeQuestTable(*this, { { TEXT("Quest_T_One") }, { TEXT("Quest_T_Two") } });
	TArray<FString> Problems;
	TestEqual(TEXT("First part adds two rows"), UShadowGodsDataSubsystem::MergePart(Table, ToCsv({ { TEXT("Quest_T_Three") }, { TEXT("Quest_T_Four") } }), TEXT("First/Quests.csv"), Problems), 2);
	TestEqual(TEXT("A skeleton adds nothing"), UShadowGodsDataSubsystem::MergePart(Table, TEXT("Name,QuestID,Stale\n"), TEXT("Skeleton/Quests.csv"), Problems), 0);
	TestEqual(TEXT("No problems yet"), Problems.Num(), 0);
	FString Duplicate = ToCsv({ { TEXT("Quest_T_Five") }, { TEXT("Quest_T_Two") } }).Replace(TEXT("Test Quest_T_Two"), TEXT("Imposter"));
	TestEqual(TEXT("Second part adds only its new row"), UShadowGodsDataSubsystem::MergePart(Table, Duplicate, TEXT("Second/Quests.csv"), Problems), 1);
	TestEqual(TEXT("The duplicate is one problem"), Problems.Num(), 1);
	TestTrue(TEXT("It names the part and the row"), Problems.Num() == 1 && Problems[0].Contains(TEXT("Second/Quests.csv")) && Problems[0].Contains(TEXT("Quest_T_Two")));
	const TArray<FName> Order = { TEXT("Quest_T_One"), TEXT("Quest_T_Two"), TEXT("Quest_T_Three"), TEXT("Quest_T_Four"), TEXT("Quest_T_Five") };
	TestEqual(TEXT("Rows in merge order"), Table->GetRowNames(), Order);
	const FST_QuestDefinition* Two = Table->FindRow<FST_QuestDefinition>(TEXT("Quest_T_Two"), TEXT("Test"), false);
	TestTrue(TEXT("The first definition is kept"), Two && Two->DisplayName.ToString() == TEXT("Test Quest_T_Two"));

	// The real table: the base CSV's rows come first, in its order.
	TArray<FString> LoadProblems;
	const UDataTable* Quests = UShadowGodsDataSubsystem::LoadTable(GetTransientPackage(), TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct(), &LoadProblems);
	TArray<FString> BaseLines;
	FFileHelper::LoadFileToStringArray(BaseLines, *FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data"), TEXT("DT_Quests.csv")));
	if (TestNotNull(TEXT("DT_Quests"), Quests) && TestTrue(TEXT("DT_Quests.csv has rows"), BaseLines.Num() > 1))
	{
		const TArray<FName> Names = Quests->GetRowNames();
		FString FirstCell;
		BaseLines[1].Split(TEXT(","), &FirstCell, nullptr);
		TestTrue(TEXT("Valcrest's opening quest is first"), Names.Num() > 0 && Names[0] == FName(*FirstCell));
		TestTrue(TEXT("Every row of the base CSV is in the table"), Names.Num() >= BaseLines.Num() - 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsEveryQuestAndEventIsATagTest, "ShadowGods.Data.EveryQuestAndEventIsATag", ShadowGodsQuestFeatureTests::Flags)
bool FShadowGodsEveryQuestAndEventIsATagTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsQuestFeatureTests;
	auto IsTag = [](FName Name) { return FGameplayTag::RequestGameplayTag(Name, false).IsValid(); };

	const UDataTable* Quests = UShadowGodsDataSubsystem::LoadTable(GetTransientPackage(), TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct());
	const UDataTable* Conditions = UShadowGodsDataSubsystem::LoadTable(GetTransientPackage(), TEXT("DT_UnlockConditions"), FST_UnlockCondition::StaticStruct());
	if (!TestNotNull(TEXT("DT_Quests"), Quests) || !TestNotNull(TEXT("DT_UnlockConditions"), Conditions))
	{
		return false;
	}
	for (const TPair<FName, uint8*>& Row : Quests->GetRowMap())
	{
		const FST_QuestDefinition& Quest = *reinterpret_cast<const FST_QuestDefinition*>(Row.Value);
		TestTrue(FString::Printf(TEXT("Quest %s is a gameplay tag"), *Quest.QuestID.ToString()), IsTag(Quest.QuestID));
		if (!Quest.CompletionWorldEventID.IsNone())
		{
			TestTrue(FString::Printf(TEXT("Quest %s's world event %s is a gameplay tag"), *Quest.QuestID.ToString(), *Quest.CompletionWorldEventID.ToString()), IsTag(Quest.CompletionWorldEventID));
		}
	}
	for (const TPair<FName, uint8*>& Row : Conditions->GetRowMap())
	{
		const FST_UnlockCondition& Condition = *reinterpret_cast<const FST_UnlockCondition*>(Row.Value);
		if (Condition.Type == EShadowGodsUnlockConditionType::QuestComplete || Condition.Type == EShadowGodsUnlockConditionType::WorldEventComplete)
		{
			TestTrue(FString::Printf(TEXT("Unlock condition %s's target %s is a gameplay tag"), *Row.Key.ToString(), *Condition.TargetID.ToString()), IsTag(Condition.TargetID));
		}
	}

	// Each continent keeps its tags in Config/Tags/<DataFolder>.ini. The engine reads every *.ini
	// there as a tag source of its own; a tag only counts once the engine has registered it.
	const FString TagsDir = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("Tags"));
	for (const FName& Folder : UShadowGodsDataSubsystem::GetDataFolders())
	{
		TestTrue(FString::Printf(TEXT("Config/Tags/%s.ini exists"), *Folder.ToString()), FPaths::FileExists(FPaths::Combine(TagsDir, Folder.ToString() + TEXT(".ini"))));
	}
	TArray<FString> TagFiles;
	IFileManager::Get().FindFiles(TagFiles, *FPaths::Combine(TagsDir, TEXT("*.ini")), true, false);
	TestTrue(TEXT("There are tag files"), TagFiles.Num() > 0);
	for (const FString& File : TagFiles)
	{
		TestNotNull(FString::Printf(TEXT("The engine loaded Config/Tags/%s as a tag source"), *File), UGameplayTagsManager::Get().FindTagSource(FName(*File)));
		for (const FString& Tag : ReadDeclaredTags(FPaths::Combine(TagsDir, File)))
		{
			TestTrue(FString::Printf(TEXT("%s from Config/Tags/%s is registered"), *Tag, *File), IsTag(FName(*Tag)));
		}
	}
	return true;
}

#endif
