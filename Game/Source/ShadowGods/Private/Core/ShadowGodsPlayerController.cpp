#include "Core/ShadowGodsPlayerController.h"
#include "Audio/ShadowGodsMusicDirector.h"
#include "Core/ShadowGodsGameMode.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "Items/ShadowGodsVendorComponent.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Net/ShadowGodsNPCActor.h"
#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "Quests/ShadowGodsQuestSubsystem.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "World/ShadowGodsVoyageSubsystem.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Testing/ShadowGodsAutoPlayComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "AbilitySystemComponent.h"
#include "Components/InputComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerState.h"
#include "InputCoreTypes.h"
#include "ShadowGodsGameplayTags.h"
#include "ShadowGods.h"

namespace ShadowGodsMessages
{
	void Send(const APlayerState* PlayerState, EShadowGodsMessageKind Kind, const FString& Speaker, const FString& Text)
	{
		AShadowGodsPlayerController* Controller = PlayerState ? Cast<AShadowGodsPlayerController>(PlayerState->GetOwningController()) : nullptr;
		if (Controller)
		{
			Controller->ClientReceiveMessage(Kind, Speaker, Text);
		}
	}
}

namespace ShadowGodsPlayerControllerTuning
{
	static constexpr int32 MaxMessages = 40;
	/** The server's limit on how far a buyer may stand from the vendor. */
	static constexpr float MaxShopDistance = 700.f;
}

AShadowGodsPlayerController::AShadowGodsPlayerController()
{
}

UClass* AShadowGodsPlayerController::LoadHUDClass()
{
	return LoadClass<AHUD>(nullptr, TEXT("/Script/ShadowGodsUI.ShadowGodsHUD"), nullptr, LOAD_Quiet | LOAD_NoWarn);
}

void AShadowGodsPlayerController::ClientSetHUD_Implementation(TSubclassOf<AHUD> NewHUDClass)
{
	const FString Named = NewHUDClass ? NewHUDClass->GetName() : FString(TEXT("none"));
	if (!NewHUDClass || NewHUDClass == AHUD::StaticClass())
	{
		if (UClass* ModuleHUDClass = LoadHUDClass())
		{
			NewHUDClass = ModuleHUDClass;
		}
	}
	UE_LOG(LogShadowGods, Log, TEXT("HUD: the server named '%s'; using '%s'."), *Named, NewHUDClass ? *NewHUDClass->GetName() : TEXT("none"));
	Super::ClientSetHUD_Implementation(NewHUDClass);
}

void AShadowGodsPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
	{
		return;
	}

	// Autoplay: -autoplay=<profile> on the command line or ?autoplay=<profile> on the URL.
	FString ProfileName;
	if (!FParse::Value(FCommandLine::Get(), TEXT("autoplay="), ProfileName) && GetWorld())
	{
		ProfileName = GetWorld()->URL.GetOption(TEXT("autoplay="), TEXT(""));
	}
	if (!ProfileName.IsEmpty())
	{
		SGAutoPlay(ProfileName);
	}
}

void AShadowGodsPlayerController::SGAutoPlay(const FString& ProfileName)
{
#if !UE_BUILD_SHIPPING
	if (FindComponentByClass<UShadowGodsAutoPlayComponent>())
	{
		return;
	}

	float TimeLimit = 2700.f;
	FParse::Value(FCommandLine::Get(), TEXT("AutoPlayTimeLimit="), TimeLimit);
	FString ReportName;
	FParse::Value(FCommandLine::Get(), TEXT("AutoPlayReport="), ReportName);

	// Headless runs started with -autoplay= quit when done; a bot started from the console doesn't.
	FString CommandLineProfile;
	const bool bExitWhenDone = FParse::Value(FCommandLine::Get(), TEXT("autoplay="), CommandLineProfile) && !FParse::Param(FCommandLine::Get(), TEXT("AutoPlayNoExit"));

	UShadowGodsAutoPlayComponent* AutoPlay = NewObject<UShadowGodsAutoPlayComponent>(this, TEXT("AutoPlay"));
	AutoPlay->Configure(FShadowGodsBotProfile::FromName(ProfileName), TimeLimit, ReportName, bExitWhenDone);
	AutoPlay->RegisterComponent();
#endif
}

const TArray<FName>& AShadowGodsPlayerController::GetStartClassOptions()
{
	static const TArray<FName> Options = { TEXT("Class_Warrior"), TEXT("Class_Cleric"), TEXT("Class_Sorcerer"), TEXT("Class_Rogue"), TEXT("Class_Sailor") };
	return Options;
}

const TArray<FName>& AShadowGodsPlayerController::GetStartRaceOptions()
{
	static const TArray<FName> Options = { TEXT("Race_Human"), TEXT("Race_Dwarf"), TEXT("Race_Halfling"), TEXT("Race_Elf") };
	return Options;
}

TArray<FName> AShadowGodsPlayerController::GetTalentMenuOptions() const
{
	TArray<FName> Options;
	const AShadowGodsPlayerState* ShadowGodsPlayerState = GetPlayerState<AShadowGodsPlayerState>();
	const UShadowGodsProgressionSubsystem* Progression = GetGameInstance() ? GetGameInstance()->GetSubsystem<UShadowGodsProgressionSubsystem>() : nullptr;
	if (!ShadowGodsPlayerState || !Progression)
	{
		return Options;
	}

	const FST_ClassDefinition* Class = Progression->FindClass(ShadowGodsPlayerState->ClassID);
	for (const FName& TalentID : Progression->GetAllTalentIDs())
	{
		const FST_TalentDefinition* Talent = Progression->FindTalent(TalentID);
		const bool bInTree = Talent && (Talent->TalentTreeID == TEXT("Tree_ShadowPath") || (Class && Class->AvailableTalentTreeIDs.Contains(Talent->TalentTreeID)));
		if (bInTree)
		{
			Options.Add(TalentID);
		}
	}
	return Options;
}

void AShadowGodsPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	// Esc during play opens the pause menu (while a menu is open, the menu component below
	// consumes Esc first).
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AShadowGodsPlayerController::HandlePauseKey);

	// Menu keys live on their own input component, pushed only while a menu is open, so the number
	// keys still trigger abilities during play.
	MenuInputComponent = NewObject<UInputComponent>(this, TEXT("MenuInput"));
	MenuInputComponent->Priority = 100;

	static const FKey NumberKeys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(NumberKeys); ++Index)
	{
		FInputKeyBinding Binding(FInputChord(NumberKeys[Index]), IE_Pressed);
		Binding.bConsumeInput = true;
		Binding.bExecuteWhenPaused = true; // the pause menu is answered while paused
		Binding.KeyDelegate.GetDelegateForManualSet().BindUObject(this, &AShadowGodsPlayerController::HandleMenuKey, Index);
		MenuInputComponent->KeyBindings.Add(Binding);
	}

	for (const FKey& BackKey : { EKeys::Escape, EKeys::T, EKeys::BackSpace })
	{
		FInputKeyBinding Binding(FInputChord(BackKey), IE_Pressed);
		Binding.bConsumeInput = true;
		Binding.bExecuteWhenPaused = true;
		Binding.KeyDelegate.GetDelegateForManualSet().BindUObject(this, &AShadowGodsPlayerController::HandleMenuBack);
		MenuInputComponent->KeyBindings.Add(Binding);
	}
}

void AShadowGodsPlayerController::SetMenu(EShadowGodsMenu Menu)
{
	if (CurrentMenu == EShadowGodsMenu::None && Menu != EShadowGodsMenu::None && MenuInputComponent)
	{
		PushInputComponent(MenuInputComponent);
	}
	else if (CurrentMenu != EShadowGodsMenu::None && Menu == EShadowGodsMenu::None && MenuInputComponent)
	{
		PopInputComponent(MenuInputComponent);
	}
	CurrentMenu = Menu;
}

void AShadowGodsPlayerController::CloseMenu()
{
	// The start menu can't be dismissed - the character doesn't exist yet.
	if (CurrentMenu != EShadowGodsMenu::Start)
	{
		if (CurrentMenu == EShadowGodsMenu::Pause)
		{
			SetPause(false);
		}
		SetMenu(EShadowGodsMenu::None);
		ShopVendor.Reset();
		VoyageKeeper.Reset();
	}
}

void AShadowGodsPlayerController::HandlePauseKey()
{
	if (CurrentMenu == EShadowGodsMenu::None)
	{
		SetMenu(EShadowGodsMenu::Pause);
		// Only pauses where allowed (standalone / listen host); otherwise the menu still shows.
		SetPause(true);
	}
}

void AShadowGodsPlayerController::ToggleTalentMenu()
{
	if (CurrentMenu == EShadowGodsMenu::Talents)
	{
		CloseMenu();
	}
	else if (CurrentMenu == EShadowGodsMenu::None)
	{
		SetMenu(EShadowGodsMenu::Talents);
	}
}

void AShadowGodsPlayerController::HandleMenuBack()
{
	if (CurrentMenu == EShadowGodsMenu::Start)
	{
		StartMenuStep = FMath::Max(bStartMenuCanChooseDifficulty ? 0 : 1, StartMenuStep - 1);
		return;
	}
	CloseMenu();
}

void AShadowGodsPlayerController::HandleMenuKey(int32 Index)
{
	if (CurrentMenu != EShadowGodsMenu::None)
	{
		if (UShadowGodsMusicDirector* Director = UShadowGodsMusicDirector::Get(this))
		{
			Director->PlayInterface(TEXT("UI_Click"));
		}
	}
	switch (CurrentMenu)
	{
	case EShadowGodsMenu::Start:
		if (StartMenuStep == 0)
		{
			if (Index <= static_cast<int32>(EShadowGodsDifficulty::Hard))
			{
				ServerSetDifficulty(static_cast<EShadowGodsDifficulty>(Index));
				StartMenuStep = 1;
			}
		}
		else if (StartMenuStep == 1)
		{
			if (GetStartClassOptions().IsValidIndex(Index))
			{
				ChosenClassID = GetStartClassOptions()[Index];
				StartMenuStep = 2;
			}
		}
		else if (GetStartRaceOptions().IsValidIndex(Index))
		{
			ServerSelectRaceAndClass(GetStartRaceOptions()[Index], ChosenClassID);
			SetMenu(EShadowGodsMenu::None);
		}
		break;

	case EShadowGodsMenu::Talents:
	{
		const TArray<FName> Options = GetTalentMenuOptions();
		if (Options.IsValidIndex(Index))
		{
			ServerRequestPurchaseTalent(Options[Index]);
		}
		break;
	}

	case EShadowGodsMenu::Pause:
		if (Index == 0)
		{
			CloseMenu();
		}
		else if (Index == 1)
		{
			ConsoleCommand(TEXT("quit"));
		}
		break;

	case EShadowGodsMenu::Shop:
		if (AShadowGodsNPCActor* Vendor = ShopVendor.Get())
		{
			const TArray<const FST_ShopEntry*> Stock = Vendor->GetVendor()->GetStock();
			if (Stock.IsValidIndex(Index))
			{
				ServerBuyItem(Vendor, Stock[Index]->ItemID);
			}
		}
		break;

	case EShadowGodsMenu::Voyage:
		if (AShadowGodsNPCActor* Keeper = VoyageKeeper.Get())
		{
			const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(this);
			const TArray<FShadowGodsVoyageOption> Options = UShadowGodsVoyageSubsystem::GetOptions(GetPlayerState<AShadowGodsPlayerState>(), Keeper, Data ? Data->GetItems() : nullptr);
			if (Options.IsValidIndex(Index))
			{
				ServerRequestVoyage(Keeper, Options[Index].DestinationID, Options[Index].bFerry);
				CloseMenu();
			}
		}
		break;

	default:
		break;
	}
}

void AShadowGodsPlayerController::ClientShowStartMenu_Implementation(bool bCanChooseDifficulty)
{
	bStartMenuCanChooseDifficulty = bCanChooseDifficulty;
	StartMenuStep = bCanChooseDifficulty ? 0 : 1;
	SetMenu(EShadowGodsMenu::Start);
}

void AShadowGodsPlayerController::ClientOpenShop_Implementation(AShadowGodsNPCActor* VendorNpc)
{
	if (CurrentMenu == EShadowGodsMenu::Start || !VendorNpc)
	{
		return;
	}
	VoyageKeeper.Reset();
	ShopVendor = VendorNpc;
	SetMenu(EShadowGodsMenu::Shop);
}

void AShadowGodsPlayerController::ClientOpenVoyage_Implementation(AShadowGodsNPCActor* Keeper)
{
	if (CurrentMenu == EShadowGodsMenu::Start || !Keeper)
	{
		return;
	}
	ShopVendor.Reset();
	VoyageKeeper = Keeper;
	SetMenu(EShadowGodsMenu::Voyage);
}

void AShadowGodsPlayerController::ClientReceiveMessage_Implementation(EShadowGodsMessageKind Kind, const FString& Speaker, const FString& Text)
{
	AddLocalMessage(Kind, Speaker, Text);
}

void AShadowGodsPlayerController::AddLocalMessage(EShadowGodsMessageKind Kind, const FString& Speaker, const FString& Text)
{
	FShadowGodsMessage& Message = Messages.AddDefaulted_GetRef();
	Message.Kind = Kind;
	Message.Speaker = Speaker;
	Message.Text = Text;
	Message.ReceivedAt = FPlatformTime::Seconds();

	if (Messages.Num() > ShadowGodsPlayerControllerTuning::MaxMessages)
	{
		Messages.RemoveAt(0, Messages.Num() - ShadowGodsPlayerControllerTuning::MaxMessages);
	}

	// Also in the log, so headless playtests leave a readable transcript. Speaker/Text are game
	// content (quest and NPC lines), not player data.
	UE_LOG(LogShadowGods, Log, TEXT("[HUD] %s: %s"), *Speaker, *Text);

	if (UShadowGodsMusicDirector* Director = UShadowGodsMusicDirector::Get(this))
	{
		Director->OnMessage(Kind, Speaker, Text);
	}
}

void AShadowGodsPlayerController::ServerSelectRaceAndClass_Implementation(FName RaceID, FName ClassID)
{
	if (AShadowGodsGameMode* GameMode = GetWorld()->GetAuthGameMode<AShadowGodsGameMode>())
	{
		GameMode->InitializePlayerCharacter(this, RaceID, ClassID);
	}
}

void AShadowGodsPlayerController::ServerRequestPurchaseTalent_Implementation(FName TalentID)
{
	UShadowGodsProgressionSubsystem* Progression = GetGameInstance() ? GetGameInstance()->GetSubsystem<UShadowGodsProgressionSubsystem>() : nullptr;
	if (Progression)
	{
		Progression->RequestPurchaseTalent(GetPlayerState<AShadowGodsPlayerState>(), Cast<AShadowGodsCharacterBase>(GetPawn()), TalentID);
	}
}

void AShadowGodsPlayerController::ServerSetDifficulty_Implementation(EShadowGodsDifficulty NewDifficulty)
{
	// Difficulty is session-wide: only the host's own controller may change it.
	AShadowGodsGameMode* GameMode = GetWorld()->GetAuthGameMode<AShadowGodsGameMode>();
	if (GameMode && IsLocalController() && NewDifficulty <= EShadowGodsDifficulty::Hard)
	{
		GameMode->SetDifficulty(NewDifficulty);
	}
}

void AShadowGodsPlayerController::ServerBuyItem_Implementation(AShadowGodsNPCActor* VendorNpc, FName ItemID)
{
	AShadowGodsPlayerState* Buyer = GetPlayerState<AShadowGodsPlayerState>();
	const APawn* BuyerPawn = GetPawn();
	if (!VendorNpc || !Buyer || !BuyerPawn || !VendorNpc->GetVendor()
		|| FVector::Dist(BuyerPawn->GetActorLocation(), VendorNpc->GetActorLocation()) > ShadowGodsPlayerControllerTuning::MaxShopDistance)
	{
		return;
	}

	const FString Blocker = VendorNpc->GetVendor()->GetPurchaseBlocker(Buyer, ItemID, 1);
	if (Blocker.IsEmpty() && VendorNpc->GetVendor()->ServerRequestPurchaseItem(Buyer, ItemID, 1))
	{
		ShadowGodsMessages::Send(Buyer, EShadowGodsMessageKind::Reward, VendorNpc->DisplayName, FString::Printf(TEXT("Bought %s."), *ShadowGodsItems::GetDisplayName(this, ItemID)));
	}
	else
	{
		ShadowGodsMessages::Send(Buyer, EShadowGodsMessageKind::Warning, VendorNpc->DisplayName, Blocker.IsEmpty() ? FString(TEXT("You can't buy that.")) : Blocker);
	}
}

void AShadowGodsPlayerController::ServerRequestVoyage_Implementation(AShadowGodsNPCActor* Keeper, FName DestinationID, bool bFerry)
{
	UShadowGodsVoyageSubsystem* Voyages = UShadowGodsVoyageSubsystem::Get(this);
	if (!Voyages || !Voyages->RequestVoyage(GetPawn(), Keeper, DestinationID, bFerry))
	{
		ShadowGodsMessages::Send(GetPlayerState<AShadowGodsPlayerState>(), EShadowGodsMessageKind::Warning, Keeper ? Keeper->DisplayName : FString(TEXT("Voyage")),
			TEXT("Not from here: you need your ship, a mooring you have been to, and to stand by the mast's keeper."));
	}
}

// --- Debug commands ----------------------------------------------------------------------------

void AShadowGodsPlayerController::SGCompleteQuest(const FString& QuestID) { ServerDebugCommand(TEXT("CompleteQuest"), QuestID); }
void AShadowGodsPlayerController::SGGiveXP(int32 Amount) { ServerDebugCommand(TEXT("GiveXP"), FString::FromInt(Amount)); }
void AShadowGodsPlayerController::SGTeleport(const FString& PointID) { ServerDebugCommand(TEXT("Teleport"), PointID); }
void AShadowGodsPlayerController::SGDifficulty(const FString& Difficulty) { ServerDebugCommand(TEXT("Difficulty"), Difficulty); }
void AShadowGodsPlayerController::SGGod() { ServerDebugCommand(TEXT("God"), FString()); }

void AShadowGodsPlayerController::ServerDebugCommand_Implementation(const FString& Command, const FString& Argument)
{
#if !UE_BUILD_SHIPPING
	AShadowGodsPlayerState* ShadowGodsPlayerState = GetPlayerState<AShadowGodsPlayerState>();
	AShadowGodsCharacterBase* DebugCharacter = Cast<AShadowGodsCharacterBase>(GetPawn());
	UWorld* World = GetWorld();

	if (Command == TEXT("CompleteQuest"))
	{
		if (UShadowGodsQuestSubsystem* Quests = UShadowGodsQuestSubsystem::Get(this))
		{
			Quests->ForceCompleteQuest(ShadowGodsPlayerState, FName(*Argument));
		}
	}
	else if (Command == TEXT("GiveXP"))
	{
		if (UShadowGodsProgressionSubsystem* Progression = GetGameInstance()->GetSubsystem<UShadowGodsProgressionSubsystem>())
		{
			Progression->AddExperience(ShadowGodsPlayerState, FCString::Atoi(*Argument));
		}
	}
	else if (Command == TEXT("Teleport"))
	{
		const UShadowGodsSliceWorldSubsystem* Slice = World->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
		FVector Location;
		if (DebugCharacter && Slice && Slice->GetPointOfInterest(FName(*Argument), Location))
		{
			DebugCharacter->TeleportTo(Location, DebugCharacter->GetActorRotation());
		}
	}
	else if (Command == TEXT("Difficulty"))
	{
		if (AShadowGodsGameMode* GameMode = World->GetAuthGameMode<AShadowGodsGameMode>())
		{
			GameMode->SetDifficulty(ShadowGodsDifficulty::FromString(Argument, GameMode->GetDifficulty()));
		}
	}
	else if (Command.StartsWith(TEXT("World.")))
	{
		// sg.SetTime, sg.Weather... typed on a client (see AShadowGodsGameState::ExecuteWorldCommand).
		FString Message;
		AShadowGodsGameState::ExecuteWorldCommand(World, Command.RightChop(6), Argument, Message);
		UE_LOG(LogShadowGods, Display, TEXT("sg.%s %s (from %s): %s"), *Command.RightChop(6), *Argument, *GetName(), *Message);
	}
	else if (Command == TEXT("God") && DebugCharacter && DebugCharacter->GetAbilitySystemComponent())
	{
		bGodMode = !bGodMode;
		DebugCharacter->GetAbilitySystemComponent()->SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Invulnerable, bGodMode ? 1 : 0, EGameplayTagReplicationState::TagOnly);
	}
#endif
}
