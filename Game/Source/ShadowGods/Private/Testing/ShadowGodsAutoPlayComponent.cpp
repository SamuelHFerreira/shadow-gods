#include "Testing/ShadowGodsAutoPlayComponent.h"
#include "Abilities/GA_RangedBolt.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "Abilities/ShadowGodsNativeAbilities.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "Characters/ShadowGodsPlayerCharacter.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsPlayerController.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Items/ShadowGodsVendorComponent.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Engine/DataTable.h"
#include "Net/ShadowGodsNPCActor.h"
#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "Quests/ShadowGodsQuestSubsystem.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "World/ShadowGodsGaleportLayout.h"
#include "World/ShadowGodsVoyageSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "ShadowGodsGameplayTags.h"
#include "UnrealClient.h"
#include "ShadowGods.h"

DEFINE_LOG_CATEGORY_STATIC(LogShadowGodsBot, Log, All);

namespace ShadowGodsBot
{
	static constexpr float ThreatEngagedRadius = 1800.f;
	static constexpr float ThreatProximityRadius = 550.f;
	static constexpr float InteractDistance = 200.f;
	static constexpr float MeleeSpacing = 150.f;
	static constexpr float RangedSpacing = 800.f;
	static constexpr int32 MaxStuckEvents = 80;
	/** Real seconds for an interact to reach the server and the NPC's awaiting-reply flag to come back. */
	static constexpr double ListenGraceSeconds = 2.0;
}

FShadowGodsBotProfile FShadowGodsBotProfile::FromName(const FString& ProfileName)
{
	FShadowGodsBotProfile Profile;
	if (ProfileName.Equals(TEXT("novice"), ESearchCase::IgnoreCase))
	{
		Profile.Name = TEXT("novice");
		Profile.ReactionTimeMean = 0.45f;
		Profile.ReactionTimeStdDev = 0.12f;
		Profile.TelegraphReadChance = 0.55f;
		Profile.MisTimingChance = 0.35f;
		Profile.PunishSkill = 0.4f;
		Profile.Greed = 0.35f;
		Profile.BlockPreference = 0.6f;
		Profile.HealThreshold = 0.35f;
		Profile.HealDiscipline = 0.4f;
		Profile.MaxSwingsPerOpening = 3;
		Profile.PotionShoppingThreshold = 2;
	}
	else if (ProfileName.Equals(TEXT("masher"), ESearchCase::IgnoreCase))
	{
		// The floor of "a usual player": mashes attack, rarely reads a telegraph, drinks late.
		Profile.Name = TEXT("masher");
		Profile.ReactionTimeMean = 0.6f;
		Profile.ReactionTimeStdDev = 0.15f;
		Profile.TelegraphReadChance = 0.15f;
		Profile.MisTimingChance = 0.5f;
		Profile.PunishSkill = 0.2f;
		Profile.Greed = 0.6f;
		Profile.BlockPreference = 0.6f;
		Profile.HealThreshold = 0.3f;
		Profile.HealDiscipline = 0.2f;
		Profile.MaxSwingsPerOpening = 4;
		Profile.PotionShoppingThreshold = 1;
	}
	else if (ProfileName.Equals(TEXT("skilled"), ESearchCase::IgnoreCase))
	{
		Profile.Name = TEXT("skilled");
		Profile.ReactionTimeMean = 0.25f;
		Profile.ReactionTimeStdDev = 0.05f;
		Profile.TelegraphReadChance = 0.92f;
		Profile.MisTimingChance = 0.08f;
		Profile.PunishSkill = 0.9f;
		Profile.Greed = 0.05f;
		Profile.BlockPreference = 0.4f;
		Profile.HealThreshold = 0.45f;
		Profile.HealDiscipline = 0.9f;
		Profile.MaxSwingsPerOpening = 2;
		Profile.PotionShoppingThreshold = 3;
		Profile.bDoOptionalQuests = true;
	}
	return Profile;
}

UShadowGodsAutoPlayComponent::UShadowGodsAutoPlayComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UShadowGodsAutoPlayComponent::Configure(const FShadowGodsBotProfile& InProfile, float InTimeLimitSeconds, const FString& InReportName, bool bInExitWhenDone)
{
	Profile = InProfile;
	TimeLimitSeconds = InTimeLimitSeconds;
	ReportName = InReportName;
	bExitWhenDone = bInExitWhenDone;
}

void UShadowGodsAutoPlayComponent::BeginPlay()
{
	Super::BeginPlay();

	int32 Seed = 0;
	if (!FParse::Value(FCommandLine::Get(), TEXT("seed="), Seed))
	{
		Seed = FMath::Rand();
	}
	Random.Initialize(Seed ^ 0x5EED);
	StartTime = GetWorld()->GetTimeSeconds();
	FParse::Value(FCommandLine::Get(), TEXT("AutoPlayScreenshotEvery="), ScreenshotInterval);
	FParse::Value(FCommandLine::Get(), TEXT("AutoPlayDialogueWait="), DialogueWaitSeconds);
	FString Choices;
	if (FParse::Value(FCommandLine::Get(), TEXT("AutoPlayChoose="), Choices, false))
	{
		TArray<FString> QuestIDs;
		Choices.ParseIntoArray(QuestIDs, TEXT(","));
		for (const FString& QuestID : QuestIDs)
		{
			ChosenQuestIDs.AddUnique(FName(*QuestID.TrimStartAndEnd()));
		}
		UE_LOG(LogShadowGodsBot, Display, TEXT("Autoplay will choose: %s."), *FString::JoinBy(ChosenQuestIDs, TEXT(", "), [](const FName& ID) { return ID.ToString(); }));
	}
	NextScreenshotTime = StartTime + 3.0;
	UE_LOG(LogShadowGodsBot, Display, TEXT("Autoplay started: profile '%s', time limit %.0fs, seed %d."), *Profile.Name, TimeLimitSeconds, Seed);
}

AShadowGodsPlayerController* UShadowGodsAutoPlayComponent::GetController() const
{
	return Cast<AShadowGodsPlayerController>(GetOwner());
}

AShadowGodsPlayerCharacter* UShadowGodsAutoPlayComponent::GetCharacter() const
{
	const AShadowGodsPlayerController* Controller = GetController();
	return Controller ? Cast<AShadowGodsPlayerCharacter>(Controller->GetPawn()) : nullptr;
}

AShadowGodsPlayerState* UShadowGodsAutoPlayComponent::GetShadowGodsPlayerState() const
{
	const AShadowGodsPlayerController* Controller = GetController();
	return Controller ? Controller->GetPlayerState<AShadowGodsPlayerState>() : nullptr;
}

FString UShadowGodsAutoPlayComponent::GetStatusLine() const
{
	return FString::Printf(TEXT("AUTOPLAY [%s] %s"), *Profile.Name, *GoalDescription);
}

void UShadowGodsAutoPlayComponent::LogEvent(const FString& Event)
{
	const float Elapsed = GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds() - StartTime) : 0.f;
	const FString Line = FString::Printf(TEXT("[%6.1fs] %s"), Elapsed, *Event);
	Events.Add(Line);
	UE_LOG(LogShadowGodsBot, Display, TEXT("%s"), *Line);
}

float UShadowGodsAutoPlayComponent::SampleReactionTime()
{
	// Box-Muller from the component's own stream, so runs replay exactly for a given seed.
	const float U1 = FMath::Max(1e-4f, Random.FRand());
	const float U2 = Random.FRand();
	const float Normal = FMath::Sqrt(-2.f * FMath::Loge(U1)) * FMath::Cos(2.f * PI * U2);
	return FMath::Clamp(Profile.ReactionTimeMean + Normal * Profile.ReactionTimeStdDev, 0.15f, 1.2f);
}

void UShadowGodsAutoPlayComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AShadowGodsPlayerController* Controller = GetController();
	UWorld* World = GetWorld();
	if (bFinished || !Controller || !World || !Controller->IsLocalController())
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	AShadowGodsPlayerCharacter* Character = GetCharacter();
	AShadowGodsPlayerState* PlayerState = GetShadowGodsPlayerState();
	if (!Character || !PlayerState)
	{
		return;
	}

	if (!PlayerState->bCharacterInitialized)
	{
		// Started without -skipmenu (e.g. a client joining a server): answer the start menu with the
		// number keys, like a player - keeping the offered difficulty, then -class= and -race=
		// from this process's command line (default Warrior, Human).
		if (Controller->GetOpenMenu() == EShadowGodsMenu::Start && Now - StartTime > 1.0)
		{
			FString ClassName = TEXT("Class_Warrior");
			FString RaceName = TEXT("Race_Human");
			FParse::Value(FCommandLine::Get(), TEXT("class="), ClassName);
			FParse::Value(FCommandLine::Get(), TEXT("race="), RaceName);
			for (int32 Press = 0; Press < 3 && Controller->GetOpenMenu() == EShadowGodsMenu::Start; ++Press)
			{
				int32 Key = 0;
				if (Controller->GetStartMenuStep() == 0)
				{
					const AShadowGodsGameState* GameState = World->GetGameState<AShadowGodsGameState>();
					Key = GameState ? static_cast<int32>(GameState->Difficulty) : 0;
				}
				else if (Controller->GetStartMenuStep() == 1)
				{
					Key = FMath::Max(0, AShadowGodsPlayerController::GetStartClassOptions().IndexOfByKey(FName(*ClassName)));
				}
				else
				{
					Key = FMath::Max(0, AShadowGodsPlayerController::GetStartRaceOptions().IndexOfByKey(FName(*RaceName)));
				}
				Controller->HandleMenuKey(Key);
			}
		}
		return;
	}

	if (Events.Num() == 0)
	{
		Character->OnDamaged.AddWeakLambda(this, [this](AShadowGodsCharacterBase*, AActor* Source, float Damage)
		{
			DamageTaken += Damage;
			const FString Key = Source ? Source->GetClass()->GetName().Replace(TEXT("ShadowGodsEnemy_"), TEXT("")) : TEXT("unknown");
			DamageBySource.FindOrAdd(Key) += Damage;
			++HitsBySource.FindOrAdd(Key);
		});
		Character->OnHitFeedback.AddWeakLambda(this, [this](AShadowGodsCharacterBase*, EShadowGodsHitFeedback Kind, FVector, AActor*)
		{
			BlocksLanded += Kind == EShadowGodsHitFeedback::Blocked ? 1 : 0;
			PerfectBlocks += Kind == EShadowGodsHitFeedback::PerfectBlock ? 1 : 0;
			GuardBreaks += Kind == EShadowGodsHitFeedback::GuardBreak ? 1 : 0;
		});
		LogEvent(FString::Printf(TEXT("Playing %s %s on %s."), *PlayerState->RaceID.ToString(), *PlayerState->ClassID.ToString(),
			World->GetGameState<AShadowGodsGameState>() ? *ShadowGodsDifficulty::ToString(World->GetGameState<AShadowGodsGameState>()->Difficulty) : TEXT("?")));
	}

	CollectHeardDialogue();

	if (PlayerState->bCompletedVerticalSlice)
	{
		// The final hand-in's LLM-voiced reply may still be on its way: hear it out first.
		if (!TickListening())
		{
			Finish(TEXT("completed"));
		}
		return;
	}
	if (Now - StartTime > TimeLimitSeconds)
	{
		Finish(TEXT("timeout"));
		return;
	}

	// Track potion use from the inventory, whatever triggered it.
	static const FName PotionID = UGA_DrinkPotion::PotionItemID;
	const int32 Potions = PlayerState->InventoryComponent ? PlayerState->InventoryComponent->GetItemQuantity(PotionID) : 0;

	if (LastPotionCount >= 0 && Potions < LastPotionCount)
	{
		PotionsActuallyDrunk += LastPotionCount - Potions;
	}
	LastPotionCount = Potions;

	if (PlayerState->Deaths > LastSeenDeaths)
	{
		LastSeenDeaths = PlayerState->Deaths;
		const AShadowGodsCharacterBase* Killer = CombatTarget.Get();
		++DeathsBySource.FindOrAdd(Killer ? Killer->GetClass()->GetName().Replace(TEXT("ShadowGodsEnemy_"), TEXT("")) : TEXT("unknown"));
		LogEvent(FString::Printf(TEXT("DIED (death %d) fighting %s, level %d, potions left %d."), LastSeenDeaths,
			Killer ? *Killer->GetClass()->GetName() : TEXT("?"), PlayerState->CharacterLevel, Potions));
		PendingReactions.Reset();
		SeenWindups.Reset();
		NoticedWindups.Reset();
		CombatTarget.Reset();
		if (bBlockHeld)
		{
			Character->ReleaseAbilityInput(EShadowGodsAbilityInputID::Block);
			bBlockHeld = false;
		}
		bHasTravelGoal = false;
		Goal = EShadowGodsBotGoal::WaitRespawn;
	}

	if (Character->IsDead())
	{
		GoalDescription = TEXT("dead - waiting to respawn");
		return;
	}

	TickPerception(Now, Character);

	if (ScreenshotInterval > 0.f && Now >= NextScreenshotTime)
	{
		NextScreenshotTime = Now + ScreenshotInterval;
		FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("autoplay_%03d.png"), ScreenshotIndex++), true, false);
	}

	if (Now >= NextPlanTime)
	{
		NextPlanTime = Now + 0.5;
		TickPlanning(Now);
	}

	// Periodic status line so a stalled run's report says what the player was trying to do.
	if (Now >= NextHeartbeatTime)
	{
		NextHeartbeatTime = Now + 60.0;
		const FVector Location = Character->GetActorLocation();
		LogEvent(FString::Printf(TEXT("Status: %s at (%.0f, %.0f, %.0f), travel goal (%.0f, %.0f) %s, path %d/%d, combat %s."),
			*GoalDescription, Location.X, Location.Y, Location.Z, TravelGoal.X, TravelGoal.Y, bHasTravelGoal ? TEXT("set") : TEXT("none"),
			PathIndex, PathPoints.Num(), CombatTarget.IsValid() ? *CombatTarget->GetClass()->GetName() : TEXT("none")));
	}

	// Sprint between places like a player in a hurry: only out of combat, on long trips, with
	// stamina to spare - and stop before it runs dry, so no fight starts exhausted.
	const float StaminaFraction = Character->GetMaxStamina() > 0.f ? Character->GetStamina() / Character->GetMaxStamina() : 0.f;
	const bool bLongTrip = bHasTravelGoal && FVector::Dist2D(Character->GetActorLocation(), TravelGoal) > 1500.f;
	if (CombatTarget.IsValid() || !bLongTrip || StaminaFraction < 0.35f)
	{
		bWantSprint = false;
	}
	else if (StaminaFraction > 0.7f)
	{
		bWantSprint = true;
	}
	if (Character->WantsToSprint() != bWantSprint)
	{
		Character->SetWantsToSprint(bWantSprint);
	}
	if (Character->IsSprinting())
	{
		SprintSeconds += DeltaTime;
	}

	if (CombatTarget.IsValid())
	{
		TickCombat(Now, DeltaTime, Character);
	}
	else
	{
		TickTravel(Now, Character);
	}
}

AShadowGodsCharacterBase* UShadowGodsAutoPlayComponent::FindThreat(const AShadowGodsPlayerCharacter* Character) const
{
	AShadowGodsCharacterBase* Best = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	for (TActorIterator<AShadowGodsEnemyCharacterBase> It(GetWorld()); It; ++It)
	{
		AShadowGodsEnemyCharacterBase* Enemy = *It;
		if (!Character->IsHostileTo(Enemy))
		{
			continue;
		}
		const float Distance = FVector::Dist2D(Enemy->GetActorLocation(), Character->GetActorLocation());
		const bool bEngaged = Enemy->HasGameplayTag(ShadowGodsGameplayTags::Combat_AggroState_Engaged) && Distance < ShadowGodsBot::ThreatEngagedRadius;
		if (!bEngaged && Distance > ShadowGodsBot::ThreatProximityRadius)
		{
			continue;
		}
		// Stick with the current target unless something is much closer.
		const float Score = (Enemy == CombatTarget.Get()) ? Distance * 0.5f : Distance;
		if (Score < BestDistance)
		{
			BestDistance = Score;
			Best = Enemy;
		}
	}
	return Best;
}

AShadowGodsCharacterBase* UShadowGodsAutoPlayComponent::FindObjectiveEnemy(const AShadowGodsPlayerCharacter* Character, const FST_QuestDefinition* Quest) const
{
	if (!Quest)
	{
		return nullptr;
	}

	AShadowGodsCharacterBase* Best = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	for (TActorIterator<AShadowGodsEnemyCharacterBase> It(GetWorld()); It; ++It)
	{
		AShadowGodsEnemyCharacterBase* Enemy = *It;
		if (Enemy->IsDead() || Enemy->IsYielded())
		{
			continue;
		}
		const bool bMatches =(Quest->ObjectiveType == EShadowGodsQuestObjectiveType::KillEncounter && Enemy->EncounterID == Quest->ObjectiveTargetID)
			|| (Quest->ObjectiveType == EShadowGodsQuestObjectiveType::KillEnemyType && Enemy->EnemyID == Quest->ObjectiveTargetID);
		if (!bMatches)
		{
			continue;
		}
		const float Distance = FVector::Dist(Enemy->GetActorLocation(), Character->GetActorLocation());
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Enemy;
		}
	}
	return Best;
}

AActor* UShadowGodsAutoPlayComponent::FindNpcByQuestId(FName QuestNpcID) const
{
	for (TActorIterator<AShadowGodsNPCActor> It(GetWorld()); It; ++It)
	{
		if (It->QuestNpcID == QuestNpcID)
		{
			return *It;
		}
	}
	return nullptr;
}

FName UShadowGodsAutoPlayComponent::FindAffordableUpgrade(const AShadowGodsNPCActor* Trader) const
{
	const AShadowGodsPlayerState* PlayerState = GetShadowGodsPlayerState();
	const AShadowGodsPlayerCharacter* Character = GetCharacter();
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(GetOwner());
	const UDataTable* Items = Data ? Data->GetItems() : nullptr;
	if (!PlayerState || !Character || !Items || !Trader || !Trader->GetVendor())
	{
		return NAME_None;
	}

	// Value of what is worn in each slot now.
	TMap<EShadowGodsEquipSlot, int32> WornValue;
	for (const FName& ItemID : Character->GetEquippedItemIDs())
	{
		if (const FST_ItemDefinition* Item = Items->FindRow<FST_ItemDefinition>(ItemID, TEXT("Bot"), false))
		{
			WornValue.Add(Item->EquipSlot, Item->BaseValue);
		}
	}

	constexpr int32 GoldReserve = 30; // keep enough for potions
	for (const FST_ShopEntry* Entry : Trader->GetVendor()->GetStock())
	{
		const FST_ItemDefinition* Item = Items->FindRow<FST_ItemDefinition>(Entry->ItemID, TEXT("Bot"), false);
		if (!Item || Item->EquipSlot == EShadowGodsEquipSlot::None || Item->ItemType == EShadowGodsItemType::Vessel || BoughtItems.Contains(Entry->ItemID)
			|| PlayerState->InventoryComponent->HasItem(Entry->ItemID) || PlayerState->Currency < Entry->Price + GoldReserve)
		{
			continue;
		}
		const bool bUsable = Item->RestrictedToClassIDs.Num() == 0 || Item->RestrictedToClassIDs.Contains(PlayerState->ClassID);
		if (bUsable && Item->BaseValue > WornValue.FindRef(Item->EquipSlot))
		{
			return Entry->ItemID;
		}
	}
	return NAME_None;
}

FVector UShadowGodsAutoPlayComponent::GetInteractionSpot(const AActor* Npc)
{
	return Npc ? Npc->GetActorLocation() + Npc->GetActorForwardVector().GetSafeNormal2D() * 140.f : FVector::ZeroVector;
}

void UShadowGodsAutoPlayComponent::SpendTalentPoints()
{
	AShadowGodsPlayerState* PlayerState = GetShadowGodsPlayerState();
	AShadowGodsPlayerController* Controller = GetController();
	const UShadowGodsProgressionSubsystem* Progression = GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UShadowGodsProgressionSubsystem>() : nullptr;
	if (!PlayerState || !Controller || !Progression || PlayerState->TalentPoints <= 0)
	{
		return;
	}

	// What a typical player would pick first for each class: active abilities, then passives.
	static const TMap<FName, TArray<FName>> Priorities = {
		{ TEXT("Class_Warrior"), { TEXT("Talent_War_ShieldBash"), TEXT("Talent_War_SpecialWeapon"), TEXT("Talent_War_Acceleration"), TEXT("Talent_War_AuraOfFire"), TEXT("Talent_War_Unstoppable"), TEXT("Talent_War_BeastformShift") } },
		{ TEXT("Class_Cleric"), { TEXT("Talent_Cle_AuraOfWater"), TEXT("Talent_Cle_Wings"), TEXT("Talent_Cle_DivineIntervention"), TEXT("Talent_Cle_InvokeDeva") } },
		{ TEXT("Class_Sorcerer"), { TEXT("Talent_Sor_Vortex"), TEXT("Talent_Sor_Frenzy") } },
		{ TEXT("Class_Rogue"), { TEXT("Talent_Rog_Backstab"), TEXT("Talent_Rog_PoisonBlade") } },
		{ TEXT("Class_Sailor"), { TEXT("Talent_Sai_BoardingHook"), TEXT("Talent_Sai_SeaLegs"), TEXT("Talent_Sai_PowderFlask") } },
		// A Captain keeps the Sailor's tree: whatever the Sailor hadn't bought yet, then the command talents.
		{ TEXT("Class_Captain"), { TEXT("Talent_Sai_BoardingHook"), TEXT("Talent_Sai_SeaLegs"), TEXT("Talent_Sai_PowderFlask"), TEXT("Talent_Cap_CaptainsPresence"), TEXT("Talent_Cap_CommodoresFortune") } },
	};

	const TArray<FName>* Wanted = Priorities.Find(PlayerState->ClassID);
	if (!Wanted)
	{
		return;
	}
	for (const FName& TalentID : *Wanted)
	{
		if (!TalentsBought.Contains(TalentID.ToString()) && Progression->GetPurchaseBlocker(PlayerState, TalentID).IsEmpty())
		{
			Controller->ServerRequestPurchaseTalent(TalentID);
			TalentsBought.Add(TalentID.ToString());
			LogEvent(FString::Printf(TEXT("Learned talent %s (level %d)."), *TalentID.ToString(), PlayerState->CharacterLevel));
			return;
		}
	}
}

void UShadowGodsAutoPlayComponent::TickPlanning(double Now)
{
	AShadowGodsPlayerCharacter* Character = GetCharacter();
	AShadowGodsPlayerState* PlayerState = GetShadowGodsPlayerState();
	AShadowGodsPlayerController* Controller = GetController();
	const UShadowGodsSliceWorldSubsystem* Slice = GetWorld()->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
	const UShadowGodsQuestSubsystem* Quests = UShadowGodsQuestSubsystem::Get(Character);
	if (!Character || !PlayerState || !Controller || !Quests)
	{
		return;
	}

	SpendTalentPoints();

	// A ship owner (a Captain, once given the Wren's Lantern) gets the voyage menu from a ferry
	// master: the bot came for the ferry, so it takes the ferry, like a player picking [1].
	if (Controller->GetOpenMenu() == EShadowGodsMenu::Voyage)
	{
		const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(GetOwner());
		const TArray<FShadowGodsVoyageOption> Options = UShadowGodsVoyageSubsystem::GetOptions(PlayerState, Controller->GetVoyageKeeper(), Data ? Data->GetItems() : nullptr);
		const int32 Ferry = Options.IndexOfByPredicate([](const FShadowGodsVoyageOption& Option) { return Option.bFerry; });
		if (Ferry != INDEX_NONE)
		{
			LogEvent(FString::Printf(TEXT("Chose \"%s\" from the voyage menu."), *Options[Ferry].Label));
			Controller->HandleMenuKey(Ferry);
		}
		else
		{
			Controller->CloseMenu();
		}
	}

	if (AShadowGodsCharacterBase* Threat = FindThreat(Character))
	{
		if (CombatTarget.Get() != Threat)
		{
			LogEvent(FString::Printf(TEXT("Engaging %s (HP %.0f/%.0f)."), *Threat->GetClass()->GetName(), Character->GetHealth(), Character->GetMaxHealth()));
		}
		CombatTarget = Threat;
		Goal = EShadowGodsBotGoal::Fight;
		GoalDescription = FString::Printf(TEXT("fighting %s"), *Threat->GetClass()->GetName());
		return;
	}

	if (CombatTarget.IsValid() || Goal == EShadowGodsBotGoal::Fight)
	{
		CombatTarget.Reset();
		if (bBlockHeld)
		{
			Character->ReleaseAbilityInput(EShadowGodsAbilityInputID::Block);
			bBlockHeld = false;
		}
		if (Character->GetLockOnTarget())
		{
			Character->ToggleLockOn();
		}
		bHasTravelGoal = false;
		Goal = EShadowGodsBotGoal::None;
	}

	const int32 Potions = PlayerState->InventoryComponent ? PlayerState->InventoryComponent->GetItemQuantity(UGA_DrinkPotion::PotionItemID) : 0;
	const float HealthFraction = Character->GetHealthFraction();

	// Up in Galeport the bot rests at the Wind Shrine and shops at the chandlery; below, in Millhaven.
	const bool bOnSummit = ShadowGodsGaleport::IsOnGaleport(Character->GetActorLocation());
	FVector Town = FVector::ZeroVector;
	if (Slice)
	{
		Slice->GetPointOfInterest(bOnSummit ? FName(TEXT("POI_Galeport")) : UShadowGodsSliceWorldSubsystem::POI_Millhaven, Town);
	}
	const bool bNearTown = FVector::Dist2D(Character->GetActorLocation(), Town) < (bOnSummit ? 3500.f : 2500.f);

	// Out of potions and hurt: go home to rest rather than limp into the next fight.
	if (HealthFraction < 0.5f && Potions == 0)
	{
		if (AActor* Shrine = FindNpcByQuestId(bOnSummit ? TEXT("npc_galeport_shrine") : TEXT("npc_millhaven_shrine")))
		{
			Goal = EShadowGodsBotGoal::Rest;
			GoalDescription = TEXT("resting at the shrine");
			SetTravelGoal(GetInteractionSpot(Shrine), 60.f);
			if (FVector::Dist2D(Character->GetActorLocation(), Shrine->GetActorLocation()) < ShadowGodsBot::InteractDistance && Now - LastInteractTime > 1.5)
			{
				TalkTo(Character, Shrine, Now);
				LogEvent(TEXT("Rested at the shrine."));
			}
			return;
		}
		FVector ShrineLocation;
		if (Slice && Slice->GetPointOfInterest(bOnSummit ? FName(TEXT("POI_GaleportShrine")) : UShadowGodsSliceWorldSubsystem::POI_MillhavenShrine, ShrineLocation))
		{
			// Out of the shrine's relevancy range (a network client far from town): head for it.
			Goal = EShadowGodsBotGoal::Rest;
			GoalDescription = TEXT("going back to the shrine");
			SetTravelGoal(ShrineLocation, 200.f);
			return;
		}
	}

	// Restock potions when in town (or when out entirely) and gold allows; buy gear upgrades
	// (better armour for casters and rogues) when passing through town with spare gold.
	const AShadowGodsNPCActor* Trader = Cast<AShadowGodsNPCActor>(FindNpcByQuestId(bOnSummit ? TEXT("npc_galeport_chandler") : TEXT("npc_millhaven_trader")));
	const int32 PotionPrice = 10;
	const FName Upgrade = (Trader && bNearTown) ? FindAffordableUpgrade(Trader) : NAME_None;
	// A couple of tonics when gold is plentiful (they're cheap).
	const int32 HeldTonics = PlayerState->InventoryComponent ? PlayerState->InventoryComponent->GetItemQuantity(UGA_DrinkTonic::TonicItemID) : 0;
	const bool bWantsTonics = bNearTown && HeldTonics < 2 && PlayerState->Currency >= 80;
	if (Trader && ((Potions < Profile.PotionShoppingThreshold && PlayerState->Currency >= PotionPrice && (bNearTown || Potions == 0)) || !Upgrade.IsNone() || bWantsTonics))
	{
		Goal = EShadowGodsBotGoal::Shop;
		GoalDescription = TEXT("buying potions");
		SetTravelGoal(GetInteractionSpot(Trader), 60.f);
		if (FVector::Dist2D(Character->GetActorLocation(), Trader->GetActorLocation()) < ShadowGodsBot::InteractDistance)
		{
			if (Controller->GetOpenMenu() != EShadowGodsMenu::Shop && Now - LastInteractTime > 1.5)
			{
				TalkTo(Character, Trader, Now);
			}
			else if (Controller->GetOpenMenu() == EShadowGodsMenu::Shop)
			{
				FName ToBuy = Upgrade.IsNone() ? UGA_DrinkPotion::PotionItemID : Upgrade;
				if (Upgrade.IsNone() && Potions >= Profile.PotionShoppingThreshold && bWantsTonics)
				{
					ToBuy = UGA_DrinkTonic::TonicItemID;
				}
				Controller->ServerBuyItem(const_cast<AShadowGodsNPCActor*>(Trader), ToBuy);
				LogEvent(FString::Printf(TEXT("Bought %s (had %d potions, %d gold)."), *ToBuy.ToString(), Potions, PlayerState->Currency));
				if (!Upgrade.IsNone())
				{
					BoughtItems.Add(Upgrade);
				}
			}
		}
		return;
	}
	if (Controller->GetOpenMenu() == EShadowGodsMenu::Shop)
	{
		Controller->CloseMenu();
	}

	if (TickListening())
	{
		return;
	}

	const FShadowGodsQuestProgress* Tracked = Quests->GetTrackedQuest(PlayerState, Profile.bDoOptionalQuests, ChosenQuestIDs);
	const FST_QuestDefinition* Quest = Tracked ? Quests->FindQuest(Tracked->QuestID) : nullptr;

	// Completionists clear the side quests before the hand-in that ends the slice - those handed in
	// to the same person last (talking to them would end the slice with the rest undone).
	if (Profile.bDoOptionalQuests && Quest && Quest->bEndsVerticalSlice)
	{
		const FST_QuestDefinition* Ending = Quest;
		const FShadowGodsQuestProgress* Deferred = nullptr;
		for (const FShadowGodsQuestProgress& Entry : PlayerState->QuestLog)
		{
			const FST_QuestDefinition* SideQuest = Quests->FindQuest(Entry.QuestID);
			if (Entry.State != EShadowGodsQuestState::Active || !SideQuest || !SideQuest->bOptional
				|| Quests->IsPassedOverByChoice(PlayerState, Entry.QuestID, ChosenQuestIDs))
			{
				continue;
			}
			const bool bSameHandIn = SideQuest->ObjectiveType == EShadowGodsQuestObjectiveType::TalkToNpc
				&& Ending->ObjectiveType == EShadowGodsQuestObjectiveType::TalkToNpc && SideQuest->ObjectiveTargetID == Ending->ObjectiveTargetID;
			if (bSameHandIn)
			{
				Deferred = Deferred ? Deferred : &Entry;
				continue;
			}
			Tracked = &Entry;
			Quest = SideQuest;
			Deferred = nullptr;
			break;
		}
		if (Deferred)
		{
			Tracked = Deferred;
			Quest = Quests->FindQuest(Deferred->QuestID);
		}
	}

	if (!Quest)
	{
		Goal = EShadowGodsBotGoal::None;
		GoalDescription = TEXT("no active quest");
		if (Now - StartTime > 30.0)
		{
			Finish(TEXT("no_active_quest"));
		}
		return;
	}

	Goal = EShadowGodsBotGoal::Quest;
	GoalDescription = FString::Printf(TEXT("quest: %s"), *Quest->DisplayName.ToString());

	switch (Quest->ObjectiveType)
	{
	case EShadowGodsQuestObjectiveType::TalkToNpc:
	{
		FVector Location;
		if (AActor* Npc = FindNpcByQuestId(Quest->ObjectiveTargetID))
		{
			SetTravelGoal(GetInteractionSpot(Npc), 60.f);
			if (FVector::Dist2D(Character->GetActorLocation(), Npc->GetActorLocation()) < ShadowGodsBot::InteractDistance && Now - LastInteractTime > 2.0)
			{
				TalkTo(Character, Npc, Now);
				LogEvent(FString::Printf(TEXT("Talked to %s for '%s'."), *Quest->ObjectiveTargetID.ToString(), *Quest->DisplayName.ToString()));
			}
		}
		else if (Slice && Slice->GetPointOfInterest(Quest->ObjectiveLocationID, Location))
		{
			// A network client far from the NPC doesn't have it (out of relevancy range): head for
			// the quest's waypoint, as a player follows the marker, until it comes into view.
			SetTravelGoal(Location, 200.f);
		}
		break;
	}

	case EShadowGodsQuestObjectiveType::KillEncounter:
	case EShadowGodsQuestObjectiveType::KillEnemyType:
	{
		if (const AShadowGodsCharacterBase* Enemy = FindObjectiveEnemy(Character, Quest))
		{
			SetTravelGoal(Enemy->GetActorLocation(), 250.f);
			break;
		}
		// Can't tell which enemies count (or they're out of view): at the objective, go after
		// whatever hostile is nearby, as a player would.
		FVector Objective;
		if (Slice && Slice->GetPointOfInterest(Quest->ObjectiveLocationID, Objective)
			&& FVector::Dist2D(Objective, Character->GetActorLocation()) < 600.f)
		{
			const AShadowGodsEnemyCharacterBase* Nearest = nullptr;
			float NearestDistance = 3000.f;
			for (TActorIterator<AShadowGodsEnemyCharacterBase> It(GetWorld()); It; ++It)
			{
				const float Distance = FVector::Dist2D(It->GetActorLocation(), Objective);
				if (Character->IsHostileTo(*It) && Distance < NearestDistance)
				{
					NearestDistance = Distance;
					Nearest = *It;
				}
			}
			if (Nearest)
			{
				SetTravelGoal(Nearest->GetActorLocation(), 250.f);
				break;
			}
		}
	}
		[[fallthrough]];

	case EShadowGodsQuestObjectiveType::ReachLocation:
	default:
	{
		FVector Location;
		const FName PointID = Quest->ObjectiveType == EShadowGodsQuestObjectiveType::ReachLocation ? Quest->ObjectiveTargetID : Quest->ObjectiveLocationID;
		if (Slice && Slice->GetPointOfInterest(PointID, Location))
		{
			SetTravelGoal(Location, 200.f);
		}
		break;
	}
	}
}

void UShadowGodsAutoPlayComponent::TickPerception(double Now, AShadowGodsPlayerCharacter* Character)
{
	for (TActorIterator<AShadowGodsEnemyCharacterBase> It(GetWorld()); It; ++It)
	{
		AShadowGodsEnemyCharacterBase* Enemy = *It;
		const float Distance = FVector::Dist2D(Enemy->GetActorLocation(), Character->GetActorLocation());
		if (Enemy->IsDead() || Distance > 2600.f)
		{
			continue;
		}

		const TWeakObjectPtr<AShadowGodsCharacterBase> Key(Enemy);
		const bool bWindingUp = Enemy->IsWindingUpAttack();
		const FName MoveKey(*FString::Printf(TEXT("%s_%d"), *Enemy->EnemyID.ToString(), FMath::RoundToInt(Enemy->TelegraphReach / 10.f)));

		if (bWindingUp && !SeenWindups.Contains(Key))
		{
			SeenWindups.Add(Key);
			WindupStartedAt.Add(Key, Now);

			const bool bTargetsMe = Enemy->TelegraphTarget == Character || (!Enemy->TelegraphTarget && Distance <= Enemy->TelegraphReach + 100.f);
			const bool bInReach = Distance <= Enemy->TelegraphReach + 150.f;
			if (!bTargetsMe || !bInReach)
			{
				continue;
			}

			if (Random.FRand() > Profile.TelegraphReadChance)
			{
				++TelegraphsMissed;
				continue;
			}
			NoticedWindups.Add(Key);

			// A player who has seen this move before waits for the swing; a first-timer reacts at
			// once (and, against slow attacks, rolls too early - a classic Souls-like mistake).
			const float Reaction = SampleReactionTime();
			float Delay = Reaction;
			if (const float* Learned = LearnedWindupSeconds.Find(MoveKey))
			{
				Delay = FMath::Max(Reaction, *Learned - 0.22f);
			}
			if (Random.FRand() < Profile.MisTimingChance)
			{
				Delay = FMath::Max(Reaction * 0.8f, Delay + Random.FRandRange(-0.3f, 0.3f));
			}

			FPendingReaction Reaction_;
			Reaction_.Enemy = Enemy;
			Reaction_.ReactAt = Now + Delay;
			const bool bCanBlock = Character->HasAbilityForInput(EShadowGodsAbilityInputID::Block) && Character->GetStamina() > 30.f;
			// Players lean on the guard when they carry a shield, much less with only a weapon.
			const EShadowGodsGuardTier GuardTier = Character->GetGuardTier();
			const float GuardTrust = GuardTier == EShadowGodsGuardTier::Shield ? 1.f : (GuardTier == EShadowGodsGuardTier::Buckler ? 0.7f : 0.35f);
			Reaction_.bBlock = bCanBlock && Random.FRand() < Profile.BlockPreference * GuardTrust;
			Reaction_.bDodge = !Reaction_.bBlock;
			PendingReactions.Add(Reaction_);
		}
		else if (!bWindingUp && SeenWindups.Contains(Key))
		{
			SeenWindups.Remove(Key);
			NoticedWindups.Remove(Key);
			if (const double* Started = WindupStartedAt.Find(Key))
			{
				const float Observed = static_cast<float>(Now - *Started);
				float& Learned = LearnedWindupSeconds.FindOrAdd(MoveKey, Observed);
				Learned = FMath::Lerp(Learned, Observed, 0.5f);
				WindupStartedAt.Remove(Key);
			}
			if (Enemy == CombatTarget.Get())
			{
				LastEnemySwingEndedAt = Now;
			}
		}
	}
}

void UShadowGodsAutoPlayComponent::TickCombat(double Now, float DeltaTime, AShadowGodsPlayerCharacter* Character)
{
	AShadowGodsCharacterBase* Enemy = CombatTarget.Get();
	AShadowGodsPlayerState* PlayerState = GetShadowGodsPlayerState();
	// A yielded enemy is beaten too, and no longer hostile: stop fighting it.
	if (!Enemy || Enemy->IsDead() || !Character->IsHostileTo(Enemy) || !PlayerState)
	{
		if (Enemy && (Enemy->IsDead() || !Character->IsHostileTo(Enemy)))
		{
			LogEvent(FString::Printf(TEXT("%s %s (HP %.0f/%.0f)."), Enemy->IsDead() ? TEXT("Killed") : TEXT("Beat"), *Enemy->GetClass()->GetName(), Character->GetHealth(), Character->GetMaxHealth()));
		}
		CombatTarget.Reset();
		NextPlanTime = 0.0;
		return;
	}

	const FVector MyLocation = Character->GetActorLocation();
	const FVector EnemyLocation = Enemy->GetActorLocation();
	const float Distance = FVector::Dist2D(MyLocation, EnemyLocation);
	const FVector ToEnemy = (EnemyLocation - MyLocation).GetSafeNormal2D();

	FaceTowards(Character, EnemyLocation, DeltaTime);
	if (Distance < 1500.f && Character->GetLockOnTarget() != Enemy)
	{
		if (Character->GetLockOnTarget())
		{
			Character->ToggleLockOn();
		}
		Character->ToggleLockOn();
	}

	// --- Defence: answer telegraphs on our own (human) schedule --------------------------------
	const bool bOwnActionBusy = Character->HasGameplayTag(ShadowGodsGameplayTags::State_Attacking) || Character->HasGameplayTag(ShadowGodsGameplayTags::State_Casting);
	for (int32 Index = PendingReactions.Num() - 1; Index >= 0; --Index)
	{
		const FPendingReaction& Pending = PendingReactions[Index];
		if (Now < Pending.ReactAt)
		{
			continue;
		}
		AShadowGodsCharacterBase* Attacker = Pending.Enemy.Get();
		// Still finishing our own swing: a dodge/block can't start yet. Keep trying while the
		// enemy's wind-up lasts, as a player mashing the dodge button would.
		if (Attacker && !Attacker->IsDead() && Attacker->IsWindingUpAttack() && bOwnActionBusy)
		{
			continue;
		}
		if (Attacker && !Attacker->IsDead())
		{
			if (Pending.bBlock && !bBlockHeld)
			{
				Character->PressAbilityInput(EShadowGodsAbilityInputID::Block);
				bBlockHeld = true;
				BlockUntil = Now + 0.6;
				++BlocksAttempted;
			}
			else if (Pending.bDodge && DodgeAt <= 0.0)
			{
				// Roll sideways and a little away: out of the swing's arc.
				const FVector Away = (MyLocation - Attacker->GetActorLocation()).GetSafeNormal2D();
				const FVector Side = FVector::CrossProduct(Away, FVector::UpVector) * (Random.FRand() < 0.5f ? 1.f : -1.f);
				DodgeDirection = (Side + Away * 0.6f).GetSafeNormal2D();
				DodgeAt = Now;
				++DodgesAttempted;
			}
		}
		PendingReactions.RemoveAt(Index);
	}

	if (DodgeAt > 0.0)
	{
		// Steer first so the roll reads this direction from last frame's movement input, then roll.
		SteerTowards(Character, MyLocation + DodgeDirection * 300.f);
		if (Now > DodgeAt)
		{
			Character->PressAbilityInput(EShadowGodsAbilityInputID::Dodge);
			DodgeAt = 0.0;
			BackOffUntil = Now + 0.3;
		}
		return;
	}

	if (bBlockHeld)
	{
		const bool bAnyWindup = Enemy->IsWindingUpAttack() || PendingReactions.Num() > 0;
		if (Now >= BlockUntil && !bAnyWindup)
		{
			Character->ReleaseAbilityInput(EShadowGodsAbilityInputID::Block);
			bBlockHeld = false;
			LastEnemySwingEndedAt = Now;
		}
		else
		{
			if (Enemy->IsWindingUpAttack())
			{
				BlockUntil = FMath::Max(BlockUntil, Now + 0.25);
			}
			return;
		}
	}

	// --- Healing ---------------------------------------------------------------------------------
	const int32 Potions = PlayerState->InventoryComponent ? PlayerState->InventoryComponent->GetItemQuantity(UGA_DrinkPotion::PotionItemID) : 0;
	// Mid-swing, mid-roll or reeling, a drink can't even start - wait for our own action to end.
	const bool bBusy = Character->HasGameplayTag(ShadowGodsGameplayTags::State_Attacking) || Character->HasGameplayTag(ShadowGodsGameplayTags::State_Dodging)
		|| Character->HasGameplayTag(ShadowGodsGameplayTags::State_Casting) || Character->HasGameplayTag(ShadowGodsGameplayTags::State_Staggered);
	if (Character->GetHealthFraction() < Profile.HealThreshold && Now >= NextHealCheckTime && !bBusy)
	{
		NextHealCheckTime = Now + 0.4;
		// Safe: the enemy is far, or busy finishing its own swing. A disciplined player backs off to
		// make it safe; an undisciplined one drinks anyway.
		const bool bSafe = !Enemy->IsWindingUpAttack() && (Distance > 450.f || Enemy->HasGameplayTag(ShadowGodsGameplayTags::State_Attacking));
		if (bSafe || Random.FRand() > Profile.HealDiscipline)
		{
			const bool bIsCleric = PlayerState->ClassID == TEXT("Class_Cleric");
			const TSubclassOf<UGameplayAbility> HealClass = Character->GetAbilityClassForInput(EShadowGodsAbilityInputID::Ability1);
			if (bIsCleric && HealClass && Character->GetMana() >= 20.f && UGA_ShadowGodsBase::GetCooldownRemaining(Character, HealClass) <= 0.f)
			{
				Character->PressAbilityInput(EShadowGodsAbilityInputID::Ability1);
				NextHealCheckTime = Now + 1.0;
				return;
			}
			if (Potions > 0)
			{
				Character->PressAbilityInput(EShadowGodsAbilityInputID::UseItem);
				++PotionsUsed;
				LogEvent(FString::Printf(TEXT("Drinking a potion at %.0f/%.0f HP (%d held)."), Character->GetHealth(), Character->GetMaxHealth(), Potions));
				NextHealCheckTime = Now + 1.5;
				return;
			}
		}
		else
		{
			// Back off and wait for a safer moment.
			BackOffUntil = Now + 1.0;
		}
	}

	// Out of stamina with a tonic in the pack and a quiet moment: drink it.
	const int32 Tonics = PlayerState->InventoryComponent ? PlayerState->InventoryComponent->GetItemQuantity(UGA_DrinkTonic::TonicItemID) : 0;
	if (Tonics > 0 && !bBusy && Character->GetMaxStamina() > 0.f && Character->GetStamina() / Character->GetMaxStamina() < 0.15f
		&& !Enemy->IsWindingUpAttack() && Now >= NextHealCheckTime)
	{
		Character->PressAbilityInput(EShadowGodsAbilityInputID::UseTonic);
		NextHealCheckTime = Now + 1.0;
		LogEvent(FString::Printf(TEXT("Drinking a stamina tonic (%d held)."), Tonics));
		return;
	}

	// --- Spacing and offence --------------------------------------------------------------------
	const TSubclassOf<UGameplayAbility> AttackClass = Character->GetAbilityClassForInput(EShadowGodsAbilityInputID::LightAttack);
	const bool bRanged = AttackClass && AttackClass->IsChildOf(UGA_RangedBolt::StaticClass());
	// A special ability on Input that is of Kind and off cooldown.
	auto Ready = [Character](EShadowGodsAbilityInputID Input, const UClass* Kind)
	{
		const TSubclassOf<UGameplayAbility> Class = Character->GetAbilityClassForInput(Input);
		return Class && Class->IsChildOf(Kind) && UGA_ShadowGodsBase::GetCooldownRemaining(Character, Class) <= 0.f;
	};
	const float DesiredDistance = bRanged ? ShadowGodsBot::RangedSpacing : ShadowGodsBot::MeleeSpacing;

	if (Now < BackOffUntil)
	{
		SteerTowards(Character, MyLocation - ToEnemy * 300.f, 0.8f);
		return;
	}

	// A telegraph we didn't (or can't yet) answer: a careful player steps back, a greedy one keeps going.
	if (Enemy->IsWindingUpAttack() && PendingReactions.Num() == 0 && Distance < Enemy->TelegraphReach + 100.f)
	{
		if (Random.FRand() > Profile.Greed * DeltaTime * 10.f)
		{
			SteerTowards(Character, MyLocation - ToEnemy * 300.f, 0.6f);
			return;
		}
	}

	// Never walk into a swing that is still winding up (e.g. right after dodging it early):
	// wait it out just outside its reach.
	if (!bRanged && Enemy->IsWindingUpAttack() && NoticedWindups.Contains(Enemy) && Distance < Enemy->TelegraphReach + 250.f && Random.FRand() > Profile.Greed * 0.25f)
	{
		if (Distance < Enemy->TelegraphReach + 120.f)
		{
			SteerTowards(Character, MyLocation - ToEnemy * 300.f, 0.8f);
		}
		return;
	}

	bool bCornered = false;
	if (bRanged && Distance < 450.f)
	{
		// Back off to casting range - straight away, else slanting along the wall behind, else
		// sideways. Cornered, stand and cast like a person would, rather than pressing into the
		// stones while being hit (seen against the Barrow Warden in the antechamber's corner).
		const FVector Side = FVector::CrossProduct(ToEnemy, FVector::UpVector);
		const FVector Escapes[] = { -ToEnemy, (Side - ToEnemy).GetSafeNormal(), (-Side - ToEnemy).GetSafeNormal(), Side, -Side };
		for (const FVector& Escape : Escapes)
		{
			if (HasClearPath(Character, MyLocation, MyLocation + Escape * 250.f))
			{
				SteerTowards(Character, MyLocation + Escape * 300.f);
				return;
			}
		}
		bCornered = true;
	}

	// A caster with a tree or wall in the way repositions instead of wasting bolts: a quick
	// sidestep first, then (if the wall is still there) walk around it along the navmesh.
	if (bRanged && !bCornered && !HasClearPath(Character, MyLocation, EnemyLocation))
	{
		if (BlockedLineSince < 0.0)
		{
			BlockedLineSince = Now;
		}
		if (Now - BlockedLineSince < 1.5)
		{
			const FVector Side = FVector::CrossProduct(ToEnemy, FVector::UpVector);
			SteerTowards(Character, MyLocation + (Side + ToEnemy * 0.5f) * 300.f);
		}
		else
		{
			SetTravelGoal(EnemyLocation, 300.f);
			TickTravel(Now, Character);
		}
		return;
	}
	BlockedLineSince = -1.0;

	if (Distance > DesiredDistance + 40.f && !bCornered)
	{
		// Closing in, a Sailor fires the pistol from range or throws the boarding hook to close the gap.
		if (Now >= NextAttackDecisionTime && Distance < 1400.f && HasClearPath(Character, MyLocation, EnemyLocation))
		{
			NextAttackDecisionTime = Now + Random.FRandRange(0.3f, 0.6f);
			if (Ready(EShadowGodsAbilityInputID::Ability1, UGA_Sai_PistolShot::StaticClass()) && Random.FRand() < 0.6f)
			{
				Character->PressAbilityInput(EShadowGodsAbilityInputID::Ability1);
				++AttacksPressed;
			}
			else if (Distance > 350.f && Distance < 800.f && Ready(EShadowGodsAbilityInputID::Ability2, UGA_Sai_BoardingHook::StaticClass()) && Random.FRand() < 0.4f)
			{
				Character->PressAbilityInput(EShadowGodsAbilityInputID::Ability2);
				++AttacksPressed;
			}
		}
		if (Distance > 500.f || !HasClearPath(Character, MyLocation, EnemyLocation))
		{
			// Far: path around obstacles like any other trip.
			SetTravelGoal(EnemyLocation, DesiredDistance);
			TickTravel(Now, Character);
		}
		else
		{
			SteerTowards(Character, EnemyLocation);
		}
		SwingsThisOpening = 0;
		return;
	}

	if (Now >= NextAttackDecisionTime)
	{
		NextAttackDecisionTime = Now + Random.FRandRange(0.15f, 0.3f);

		const float StaminaFraction = Character->GetMaxStamina() > 0.f ? Character->GetStamina() / Character->GetMaxStamina() : 0.f;
		const bool bOpening = Now - LastEnemySwingEndedAt < 1.0;
		const float AttackChance = bOpening ? FMath::Min(1.f, Profile.PunishSkill + 0.3f) : (1.f - Profile.PunishSkill) * 0.6f + 0.15f;

		if (PendingReactions.Num() > 0 && Random.FRand() > Profile.Greed)
		{
			// A telegraph we noticed and are about to answer: don't start a swing into it (it would
			// lock out the dodge). Greedy players sometimes do anyway.
		}
		else if (SwingsThisOpening >= Profile.MaxSwingsPerOpening && Random.FRand() > Profile.Greed)
		{
			BackOffUntil = Now + Random.FRandRange(0.4f, 0.9f);
			SwingsThisOpening = 0;
		}
		else if ((StaminaFraction > 0.25f || Random.FRand() < Profile.Greed) && Random.FRand() < AttackChance)
		{
			// Warriors open with Shield Bash when it is ready: it breaks poise fast. Captains loose a
			// broadside into a crowd; Sailors throw a powder flask or fire the pistol point-blank.
			if (Ready(EShadowGodsAbilityInputID::Ability1, UGA_War_ShieldBash::StaticClass()) && Random.FRand() < 0.35f)
			{
				Character->PressAbilityInput(EShadowGodsAbilityInputID::Ability1);
			}
			else if (Ready(EShadowGodsAbilityInputID::Ability4, UGA_Cap_Broadside::StaticClass()) && Random.FRand() < 0.4f)
			{
				Character->PressAbilityInput(EShadowGodsAbilityInputID::Ability4);
			}
			else if (Ready(EShadowGodsAbilityInputID::Ability3, UGA_Sai_PowderFlask::StaticClass()) && Random.FRand() < 0.3f)
			{
				Character->PressAbilityInput(EShadowGodsAbilityInputID::Ability3);
			}
			else if (Ready(EShadowGodsAbilityInputID::Ability1, UGA_Sai_PistolShot::StaticClass()) && Random.FRand() < 0.3f)
			{
				Character->PressAbilityInput(EShadowGodsAbilityInputID::Ability1);
			}
			else
			{
				Character->PressAbilityInput(EShadowGodsAbilityInputID::LightAttack);
			}
			++AttacksPressed;
			++SwingsThisOpening;
		}
	}

	// Drift a little while waiting, like a player circling.
	if (!Character->HasGameplayTag(ShadowGodsGameplayTags::State_Attacking))
	{
		const FVector Side = FVector::CrossProduct(ToEnemy, FVector::UpVector);
		SteerTowards(Character, MyLocation + Side * 200.f, 0.25f);
	}
}

void UShadowGodsAutoPlayComponent::TalkTo(AShadowGodsPlayerCharacter* Character, const AActor* Npc, double Now)
{
	Character->TriggerInteract();
	LastInteractTime = Now;

	const AShadowGodsNPCActor* Speaker = Cast<AShadowGodsNPCActor>(Npc);
	if (DialogueWaitSeconds > 0.f && Speaker && Speaker->NpcRole != EShadowGodsNpcRole::Shrine
		&& Speaker->NpcRole != EShadowGodsNpcRole::Ferry && Speaker->NpcRole != EShadowGodsNpcRole::Fixture && ListeningTo.Get() != Speaker)
	{
		ListeningTo = Speaker;
		ListenStartedRealTime = FPlatformTime::Seconds();
		bListenSawPendingReply = false;
	}
}

bool UShadowGodsAutoPlayComponent::TickListening()
{
	const AShadowGodsNPCActor* Speaker = ListeningTo.Get();
	if (!Speaker)
	{
		return false;
	}

	// Real time, not game time: the reply's latency is the Control Plane's, whatever the frame rate.
	const double Waited = FPlatformTime::Seconds() - ListenStartedRealTime;
	if (Speaker->IsAwaitingDialogue())
	{
		if (!bListenSawPendingReply)
		{
			bListenSawPendingReply = true;
			LogEvent(FString::Printf(TEXT("Waiting for %s to answer."), *Speaker->DisplayName));
		}
		if (Waited < DialogueWaitSeconds)
		{
			bHasTravelGoal = false;
			GoalDescription = FString::Printf(TEXT("listening to %s"), *Speaker->DisplayName);
			return true;
		}
		LogEvent(FString::Printf(TEXT("Gave up waiting for %s after %.0f s."), *Speaker->DisplayName, Waited));
	}
	else if (!bListenSawPendingReply && Waited < ShadowGodsBot::ListenGraceSeconds)
	{
		bHasTravelGoal = false;
		return true;
	}
	else if (bListenSawPendingReply)
	{
		LogEvent(FString::Printf(TEXT("%s answered after %.1f s."), *Speaker->DisplayName, Waited));
	}

	ListeningTo.Reset();
	return false;
}

void UShadowGodsAutoPlayComponent::CollectHeardDialogue()
{
	const AShadowGodsPlayerController* Controller = GetController();
	if (!Controller)
	{
		return;
	}

	const float Elapsed = static_cast<float>(GetWorld()->GetTimeSeconds() - StartTime);
	double Newest = LastHeardMessageTime;
	for (const FShadowGodsMessage& Message : Controller->GetMessages())
	{
		if (Message.Kind == EShadowGodsMessageKind::Dialogue && Message.ReceivedAt > LastHeardMessageTime)
		{
			HeardDialogue.Add({ Elapsed, Message.Speaker, Message.Text });
			LogEvent(FString::Printf(TEXT("Heard %s: \"%s\""), *Message.Speaker, *Message.Text));
			Newest = FMath::Max(Newest, Message.ReceivedAt);
		}
	}
	LastHeardMessageTime = Newest;
}

void UShadowGodsAutoPlayComponent::SetTravelGoal(const FVector& RequestedGoal, float AcceptanceRadius)
{
	// A goal across the ferry (Galeport up on Greyspire, or the Vale below it): first this side's
	// ferry master - or, out of relevancy range, the landing he stands by.
	FVector InGoal = RequestedGoal;
	FerryMaster.Reset();
	if (const AShadowGodsPlayerCharacter* Character = GetCharacter())
	{
		const bool bUp = ShadowGodsGaleport::IsOnGaleport(Character->GetActorLocation());
		if (bUp != ShadowGodsGaleport::IsOnGaleport(RequestedGoal))
		{
			FVector Landing;
			const UShadowGodsSliceWorldSubsystem* Slice = GetWorld()->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
			if (const AActor* Master = FindNpcByQuestId(bUp ? TEXT("npc_ferry_galeport") : TEXT("npc_ferry_vale")))
			{
				FerryMaster = Master;
				InGoal = GetInteractionSpot(Master);
				AcceptanceRadius = 60.f;
			}
			else if (Slice && Slice->GetPointOfInterest(bUp ? UShadowGodsSliceWorldSubsystem::POI_GaleportFerry : UShadowGodsSliceWorldSubsystem::POI_FerryVale, Landing))
			{
				InGoal = Landing;
				AcceptanceRadius = 200.f;
			}
		}
	}

	if (!bHasTravelGoal || FVector::Dist2D(InGoal, TravelGoal) > 150.f)
	{
		TravelGoal = InGoal;
		bHasTravelGoal = true;
		PathPoints.Reset();
		PathIndex = 0;
		NextRepathTime = 0.0;
		ConsecutiveStuck = 0;
	}
	TravelAcceptance = AcceptanceRadius;
}

void UShadowGodsAutoPlayComponent::RebuildPath(const FVector& From)
{
	PathPoints.Reset();
	PathIndex = 0;

	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!bUseRouteFallback && Navigation)
	{
		// Goals can sit inside obstacles (an enemy's spot, a stall): aim for the nearest navmesh point.
		FNavLocation ProjectedGoal;
		const FVector PathGoal = Navigation->ProjectPointToNavigation(TravelGoal, ProjectedGoal, FVector(400.f, 400.f, 600.f)) ? ProjectedGoal.Location : TravelGoal;
		if (UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), From, PathGoal))
		{
			if (Path->IsValid() && Path->PathPoints.Num() > 1)
			{
				++NavPathsFound;
				for (int32 Index = 1; Index < Path->PathPoints.Num(); ++Index)
				{
					PathPoints.Add(Path->PathPoints[Index]);
				}
				return;
			}
		}
	}

	++NavPathsMissing;

	// No navmesh path (the navmesh only exists around characters): the blockout's own route.
	if (const UShadowGodsSliceWorldSubsystem* Slice = GetWorld()->GetSubsystem<UShadowGodsSliceWorldSubsystem>())
	{
		Slice->GetRouteToLocation(From, TravelGoal, PathPoints);
	}
	if (PathPoints.Num() == 0)
	{
		PathPoints.Add(TravelGoal);
	}
}

void UShadowGodsAutoPlayComponent::TickTravel(double Now, AShadowGodsPlayerCharacter* Character)
{
	if (!bHasTravelGoal)
	{
		return;
	}

	const FVector MyLocation = Character->GetActorLocation();
	// At the ferry master (checked before arriving ends the trip) with the goal across the ferry: take it.
	if (const AActor* Master = FerryMaster.Get())
	{
		if (FVector::Dist2D(MyLocation, Master->GetActorLocation()) < ShadowGodsBot::InteractDistance && Now - LastInteractTime > 3.0)
		{
			const AShadowGodsNPCActor* Ferry = Cast<AShadowGodsNPCActor>(Master);
			TalkTo(Character, Master, Now);
			LogEvent(FString::Printf(TEXT("Took the ferry with %s."), Ferry ? *Ferry->DisplayName : TEXT("the ferry master")));
			FerryMaster.Reset();
			bHasTravelGoal = false;
			return;
		}
	}

	if (FVector::Dist2D(MyLocation, TravelGoal) <= TravelAcceptance)
	{
		LastProgressTime = Now;
		LastProgressLocation = MyLocation;
		return;
	}

	if (Now < UnstickUntil)
	{
		SteerTowards(Character, MyLocation + UnstickDirection * 300.f);
		return;
	}

	if (Now < DetourUntil)
	{
		SteerTowards(Character, DetourGoal);
		if (FVector::Dist2D(MyLocation, DetourGoal) < 100.f)
		{
			DetourUntil = 0.0;
			NextRepathTime = 0.0;
		}
		return;
	}

	if (PathPoints.Num() == 0 || PathIndex >= PathPoints.Num() || Now >= NextRepathTime)
	{
		RebuildPath(MyLocation);
		NextRepathTime = Now + 2.0;
	}

	while (PathIndex < PathPoints.Num() - 1 && FVector::Dist2D(MyLocation, PathPoints[PathIndex]) < 120.f)
	{
		++PathIndex;
	}
	const FVector Next = PathPoints.IsValidIndex(PathIndex) ? PathPoints[PathIndex] : TravelGoal;

	SteerTowards(Character, Next);
	if (!CombatTarget.IsValid())
	{
		FaceTowards(Character, Next, GetWorld()->GetDeltaSeconds());
	}

	// Stuck detection: if we haven't moved in a while, wiggle out and try the other path source.
	if (Now - LastProgressTime > 2.5)
	{
		if (FVector::Dist2D(MyLocation, LastProgressLocation) < 80.f)
		{
			++StuckEvents;
			++ConsecutiveStuck;
			UnstickUntil = Now + 0.8;
			const FVector ToNext = (Next - MyLocation).GetSafeNormal2D();
			UnstickDirection = (FVector::CrossProduct(ToNext, FVector::UpVector) * (Random.FRand() < 0.5f ? 1.f : -1.f) - ToNext * 0.5f).GetSafeNormal2D();
			Character->Jump();
			if (ConsecutiveStuck >= 2)
			{
				// Repeatedly stuck at the same spot: walk to a random reachable point nearby first,
				// then try the other path source.
				if (UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
				{
					FNavLocation Detour;
					if (Navigation->GetRandomReachablePointInRadius(MyLocation, 700.f, Detour))
					{
						DetourGoal = Detour.Location;
						DetourUntil = Now + 3.0;
					}
				}
				bUseRouteFallback = !bUseRouteFallback;
				ConsecutiveStuck = 0;
			}
			NextRepathTime = 0.0;
			LogEvent(FString::Printf(TEXT("Stuck near (%.0f, %.0f) heading to (%.0f, %.0f) - unsticking (%d)."), MyLocation.X, MyLocation.Y, TravelGoal.X, TravelGoal.Y, StuckEvents));
			if (StuckEvents > ShadowGodsBot::MaxStuckEvents)
			{
				Finish(TEXT("stuck"));
			}
		}
		else
		{
			ConsecutiveStuck = 0;
		}
		LastProgressTime = Now;
		LastProgressLocation = MyLocation;
	}
}

void UShadowGodsAutoPlayComponent::SteerTowards(AShadowGodsPlayerCharacter* Character, const FVector& Location, float Scale)
{
	const FVector Direction = (Location - Character->GetActorLocation()).GetSafeNormal2D();
	if (!Direction.IsNearlyZero())
	{
		Character->AddMovementInput(Direction, Scale);
	}
}

bool UShadowGodsAutoPlayComponent::HasClearPath(const AActor* Ignore, const FVector& From, const FVector& To) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShadowGodsBotClearPath), false, Ignore);
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	FHitResult Hit;
	return !GetWorld()->SweepSingleByObjectType(Hit, From, To, FQuat::Identity, ObjectParams, FCollisionShape::MakeSphere(35.f), Params);
}

void UShadowGodsAutoPlayComponent::FaceTowards(AShadowGodsPlayerCharacter* Character, const FVector& Location, float DeltaTime)
{
	AController* Controller = Character->GetController();
	if (!Controller)
	{
		return;
	}
	const FVector ToLocation = Location - Character->GetActorLocation();
	if (ToLocation.SizeSquared2D() < 1.f)
	{
		return;
	}
	// Turn the camera like a thumbstick would - quickly, but not instantly.
	const FRotator Current = Controller->GetControlRotation();
	const FRotator Desired(-15.f, ToLocation.Rotation().Yaw, 0.f);
	Controller->SetControlRotation(FMath::RInterpTo(Current, Desired, DeltaTime, 6.f));
}

void UShadowGodsAutoPlayComponent::Finish(const FString& Result)
{
	if (bFinished)
	{
		return;
	}
	bFinished = true;

	if (AShadowGodsPlayerCharacter* Character = GetCharacter())
	{
		if (bBlockHeld)
		{
			Character->ReleaseAbilityInput(EShadowGodsAbilityInputID::Block);
		}
	}

	LogEvent(FString::Printf(TEXT("Finished: %s"), *Result));
	WriteReport(Result);

	if (bExitWhenDone)
	{
		FPlatformMisc::RequestExit(false);
	}
}

void UShadowGodsAutoPlayComponent::WriteReport(const FString& Result) const
{
	const AShadowGodsPlayerState* PlayerState = GetShadowGodsPlayerState();
	const UWorld* World = GetWorld();
	const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
	const UShadowGodsQuestSubsystem* Quests = UShadowGodsQuestSubsystem::Get(GetOwner());

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("result"), Result);
	Root->SetStringField(TEXT("profile"), Profile.Name);
	Root->SetStringField(TEXT("difficulty"), GameState ? ShadowGodsDifficulty::ToString(GameState->Difficulty) : TEXT("?"));
	Root->SetNumberField(TEXT("gameSeconds"), World ? World->GetTimeSeconds() - StartTime : 0.0);

	if (PlayerState)
	{
		Root->SetStringField(TEXT("race"), PlayerState->RaceID.ToString());
		Root->SetStringField(TEXT("class"), PlayerState->ClassID.ToString());
		Root->SetNumberField(TEXT("deaths"), PlayerState->Deaths);
		Root->SetNumberField(TEXT("level"), PlayerState->CharacterLevel);
		Root->SetNumberField(TEXT("experience"), PlayerState->Experience);
		Root->SetNumberField(TEXT("enemiesKilled"), PlayerState->EnemiesKilled);
		Root->SetNumberField(TEXT("currency"), PlayerState->Currency);
		Root->SetBoolField(TEXT("completedVerticalSlice"), PlayerState->bCompletedVerticalSlice);

		TArray<TSharedPtr<FJsonValue>> QuestArray;
		for (const FShadowGodsQuestProgress& Entry : PlayerState->QuestLog)
		{
			TSharedRef<FJsonObject> QuestObject = MakeShared<FJsonObject>();
			QuestObject->SetStringField(TEXT("quest"), Entry.QuestID.ToString());
			QuestObject->SetStringField(TEXT("state"), Entry.State == EShadowGodsQuestState::Completed ? TEXT("completed")
				: Entry.State == EShadowGodsQuestState::Active ? TEXT("active") : Entry.State == EShadowGodsQuestState::Closed ? TEXT("closed") : TEXT("locked"));
			QuestObject->SetNumberField(TEXT("progress"), Entry.Progress);
			if (Entry.State == EShadowGodsQuestState::Completed)
			{
				QuestObject->SetNumberField(TEXT("completedAtSeconds"), Entry.CompletedAtSeconds - PlayerState->CharacterCreatedAtSeconds);
			}
			QuestArray.Add(MakeShared<FJsonValueObject>(QuestObject));
		}
		Root->SetArrayField(TEXT("quests"), QuestArray);

		if (const FShadowGodsQuestProgress* Tracked = Quests ? Quests->GetTrackedQuest(PlayerState, true) : nullptr)
		{
			Root->SetStringField(TEXT("currentQuest"), Tracked->QuestID.ToString());
		}
	}

	if (const AShadowGodsPlayerCharacter* Character = GetCharacter())
	{
		Root->SetNumberField(TEXT("finalHealth"), Character->GetHealth());
		Root->SetNumberField(TEXT("maxHealth"), Character->GetMaxHealth());
		const FVector Location = Character->GetActorLocation();
		Root->SetStringField(TEXT("finalLocation"), FString::Printf(TEXT("%.0f,%.0f,%.0f"), Location.X, Location.Y, Location.Z));
	}

	Root->SetNumberField(TEXT("potionsUsed"), PotionsActuallyDrunk);
	Root->SetNumberField(TEXT("potionPresses"), PotionsUsed);
	TSharedRef<FJsonObject> DamageObject = MakeShared<FJsonObject>();
	for (const TPair<FString, float>& Pair : DamageBySource)
	{
		TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetNumberField(TEXT("damage"), Pair.Value);
		Entry->SetNumberField(TEXT("hits"), HitsBySource.FindRef(Pair.Key));
		Entry->SetNumberField(TEXT("deaths"), DeathsBySource.FindRef(Pair.Key));
		DamageObject->SetObjectField(Pair.Key, Entry);
	}
	Root->SetObjectField(TEXT("damageBySource"), DamageObject);
	Root->SetNumberField(TEXT("damageTaken"), DamageTaken);
	Root->SetNumberField(TEXT("dodgesAttempted"), DodgesAttempted);
	Root->SetNumberField(TEXT("blocksAttempted"), BlocksAttempted);
	Root->SetNumberField(TEXT("blocksLanded"), BlocksLanded);
	Root->SetNumberField(TEXT("perfectBlocks"), PerfectBlocks);
	Root->SetNumberField(TEXT("guardBreaks"), GuardBreaks);
	Root->SetNumberField(TEXT("sprintSeconds"), FMath::RoundToInt(SprintSeconds));
	Root->SetNumberField(TEXT("telegraphsMissed"), TelegraphsMissed);
	Root->SetNumberField(TEXT("attacksPressed"), AttacksPressed);
	Root->SetNumberField(TEXT("stuckEvents"), StuckEvents);
	Root->SetNumberField(TEXT("navPathsFound"), NavPathsFound);
	Root->SetNumberField(TEXT("navPathsMissing"), NavPathsMissing);

	TArray<TSharedPtr<FJsonValue>> TalentArray;
	for (const FString& Talent : TalentsBought)
	{
		TalentArray.Add(MakeShared<FJsonValueString>(Talent));
	}
	Root->SetArrayField(TEXT("talentsBought"), TalentArray);

	TArray<TSharedPtr<FJsonValue>> DialogueArray;
	for (const FHeardLine& Line : HeardDialogue)
	{
		TSharedRef<FJsonObject> LineObject = MakeShared<FJsonObject>();
		LineObject->SetNumberField(TEXT("t"), Line.GameSeconds);
		LineObject->SetStringField(TEXT("speaker"), Line.Speaker);
		LineObject->SetStringField(TEXT("text"), Line.Text);
		DialogueArray.Add(MakeShared<FJsonValueObject>(LineObject));
	}
	Root->SetArrayField(TEXT("dialogue"), DialogueArray);

	TArray<TSharedPtr<FJsonValue>> EventArray;
	for (const FString& Event : Events)
	{
		EventArray.Add(MakeShared<FJsonValueString>(Event));
	}
	Root->SetArrayField(TEXT("events"), EventArray);

	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	FJsonSerializer::Serialize(Root, Writer);

	const FString FileName = ReportName.IsEmpty() ? FString::Printf(TEXT("autoplay-%s.json"), *FDateTime::Now().ToString()) : ReportName + TEXT(".json");
	const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("AutoPlay"), FileName);
	FFileHelper::SaveStringToFile(Json, *Path);

	UE_LOG(LogShadowGodsBot, Display, TEXT("AUTOPLAY RESULT: %s | profile %s | %.0fs | deaths %d | level %d | report %s"),
		*Result, *Profile.Name, World ? World->GetTimeSeconds() - StartTime : 0.0,
		PlayerState ? PlayerState->Deaths : -1, PlayerState ? PlayerState->CharacterLevel : -1, *Path);
}
