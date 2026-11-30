#include "Core/ShadowGodsGameMode.h"
#include "Testing/ShadowGodsArtReviewDirector.h"
#include "GameFramework/PlayerStart.h"
#include "Engine/PlayerStartPIE.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsPlayerController.h"
#include "Core/ShadowGodsMessages.h"
#include "Characters/ShadowGodsPlayerCharacter.h"
#include "AI/ShadowGodsAIControllerBase.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "Abilities/ShadowGodsNativeAbilities.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "Quests/ShadowGodsQuestSubsystem.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "ShadowGodsGameplayTags.h"
#include "ShadowGods.h"

namespace ShadowGodsGameModeTuning
{
	/** Players this close to a kill share its experience. */
	static constexpr float SharedExperienceRadius = 4000.f;
}

AShadowGodsGameMode::AShadowGodsGameMode()
{
	PlayerStateClass = AShadowGodsPlayerState::StaticClass();
	GameStateClass = AShadowGodsGameState::StaticClass();
	PlayerControllerClass = AShadowGodsPlayerController::StaticClass();

	// Placeholder default - point this at a Blueprint child with a skeletal mesh + anim blueprint
	// once character art exists (see GDD non-goals: no 3D art/animation this phase). The
	// character builds placeholder visuals from engine shapes until then.
	DefaultPawnClass = AShadowGodsPlayerCharacter::StaticClass();
}

FString AShadowGodsGameMode::GetSessionOption(const FString& Options, const TCHAR* Key)
{
	FString Value = UGameplayStatics::ParseOption(Options, Key);
	if (Value.IsEmpty())
	{
		FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("%s="), Key), Value);
	}
	return Value;
}

void AShadowGodsGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	Difficulty = ShadowGodsDifficulty::FromString(GetSessionOption(Options, TEXT("difficulty")), EShadowGodsDifficulty::Normal);

	const FString Seed = GetSessionOption(Options, TEXT("seed"));
	if (!Seed.IsEmpty() && Seed.IsNumeric())
	{
		const int32 SeedValue = FCString::Atoi(*Seed);
		FMath::RandInit(SeedValue);
		FMath::SRandInit(SeedValue);
	}

	bSkipMenu = UGameplayStatics::HasOption(Options, TEXT("skipmenu"))
		|| FParse::Param(FCommandLine::Get(), TEXT("skipmenu"))
		|| !GetSessionOption(Options, TEXT("autoplay")).IsEmpty();

	// A dedicated server has no HUD module, so this stays the stock AHUD there; each client then
	// swaps in its own (AShadowGodsPlayerController::ClientSetHUD_Implementation).
	if (UClass* ShadowGodsHUDClass = AShadowGodsPlayerController::LoadHUDClass())
	{
		HUDClass = ShadowGodsHUDClass;
	}

	UE_LOG(LogShadowGods, Display, TEXT("ShadowGods session: map '%s', difficulty %s."), *MapName, *ShadowGodsDifficulty::ToString(Difficulty));

#if !UE_BUILD_SHIPPING
	// Headless test runs: -SGQuitAfter=<game seconds> ends the session.
	float QuitAfterSeconds = 0.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("SGQuitAfter="), QuitAfterSeconds) && QuitAfterSeconds > 0.f)
	{
		FTimerHandle QuitTimer;
		GetWorldTimerManager().SetTimer(QuitTimer, FTimerDelegate::CreateLambda([]()
		{
			UE_LOG(LogShadowGods, Display, TEXT("SGQuitAfter reached - exiting."));
			FPlatformMisc::RequestExit(false);
		}), QuitAfterSeconds, false);
	}

	// Art review: a scripted camera tour with screenshots (see AShadowGodsArtReviewDirector).
	FString ArtReviewFilter;
	if (FParse::Param(FCommandLine::Get(), TEXT("SGArtReview")) || FParse::Value(FCommandLine::Get(), TEXT("SGArtReview="), ArtReviewFilter))
	{
		FTimerHandle ReviewTimer;
		GetWorldTimerManager().SetTimer(ReviewTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			GetWorld()->SpawnActor<AShadowGodsArtReviewDirector>();
		}), 1.0f, false);
	}
#endif
}

void AShadowGodsGameMode::InitGameState()
{
	Super::InitGameState();

	if (AShadowGodsGameState* ShadowGodsGameState = GetGameState<AShadowGodsGameState>())
	{
		ShadowGodsGameState->Difficulty = Difficulty;
	}
}

FString AShadowGodsGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString Result = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);

	if (AShadowGodsPlayerController* Controller = Cast<AShadowGodsPlayerController>(NewPlayerController))
	{
		Controller->PendingRaceID = FName(*GetSessionOption(Options, TEXT("race")));
		Controller->PendingClassID = FName(*GetSessionOption(Options, TEXT("class")));
	}
	return Result;
}

AActor* AShadowGodsGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	// Players can be spawned before world BeginPlay; make sure the runtime slice (and its
	// PlayerStart) exists first.
	if (UShadowGodsSliceWorldSubsystem* Slice = GetWorld()->GetSubsystem<UShadowGodsSliceWorldSubsystem>())
	{
		Slice->EnsureBuilt();

		// The engine prefers the editor's "spawn at camera" start in Play-In-Editor, but in the
		// empty map that camera can't see the runtime level - start where the slice is designed to.
		if (Slice->IsSliceActive())
		{
			for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
			{
				if (!It->IsA<APlayerStartPIE>())
				{
					return *It;
				}
			}
		}
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

void AShadowGodsGameMode::RestartPlayer(AController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);

	AShadowGodsPlayerController* Controller = Cast<AShadowGodsPlayerController>(NewPlayer);
	const AShadowGodsPlayerState* PlayerState = Controller ? Controller->GetPlayerState<AShadowGodsPlayerState>() : nullptr;
	if (!Controller || !PlayerState || PlayerState->bCharacterInitialized || !Controller->GetPawn())
	{
		return;
	}

	const bool bHasChoice = !Controller->PendingClassID.IsNone();
	if (bHasChoice || bSkipMenu)
	{
		InitializePlayerCharacter(Controller,
			Controller->PendingRaceID.IsNone() ? DefaultRaceID : Controller->PendingRaceID,
			Controller->PendingClassID.IsNone() ? DefaultClassID : Controller->PendingClassID);
	}
	else
	{
		// Only the host (or a standalone player) picks the session difficulty.
		Controller->ClientShowStartMenu(Controller->IsLocalController());
	}
}

void AShadowGodsGameMode::SetDifficulty(EShadowGodsDifficulty NewDifficulty)
{
	Difficulty = NewDifficulty;
	if (AShadowGodsGameState* ShadowGodsGameState = GetGameState<AShadowGodsGameState>())
	{
		ShadowGodsGameState->Difficulty = NewDifficulty;
	}
	for (TActorIterator<AShadowGodsEnemyCharacterBase> It(GetWorld()); It; ++It)
	{
		It->ApplyDifficulty(NewDifficulty);
	}
	UE_LOG(LogShadowGods, Display, TEXT("Difficulty set to %s."), *ShadowGodsDifficulty::ToString(NewDifficulty));
}

void AShadowGodsGameMode::InitializePlayerCharacter(AShadowGodsPlayerController* Controller, FName RaceID, FName ClassID)
{
	AShadowGodsPlayerState* PlayerState = Controller ? Controller->GetPlayerState<AShadowGodsPlayerState>() : nullptr;
	AShadowGodsCharacterBase* Pawn = Controller ? Cast<AShadowGodsCharacterBase>(Controller->GetPawn()) : nullptr;
	UShadowGodsProgressionSubsystem* Progression = GetGameInstance() ? GetGameInstance()->GetSubsystem<UShadowGodsProgressionSubsystem>() : nullptr;
	if (!PlayerState || !Pawn || !Progression || PlayerState->bCharacterInitialized)
	{
		return;
	}

	Progression->InitializeCharacter(PlayerState, Pawn, RaceID, ClassID);
	if (!PlayerState->bCharacterInitialized)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("Unknown race/class '%s'/'%s' - falling back to %s/%s."), *RaceID.ToString(), *ClassID.ToString(), *DefaultRaceID.ToString(), *DefaultClassID.ToString());
		Progression->InitializeCharacter(PlayerState, Pawn, DefaultRaceID, DefaultClassID);
	}
	if (!PlayerState->bCharacterInitialized)
	{
		return;
	}

	PlayerState->Currency += StartingCurrency;
	PlayerState->RespawnPointID = UShadowGodsSliceWorldSubsystem::POI_MillhavenShrine;
	RefillPotions(PlayerState);

	ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::System, TEXT("Emberfall Vale"),
		FString::Printf(TEXT("Difficulty: %s. Eric's Herald waits in Millhaven's square."), *ShadowGodsDifficulty::ToString(Difficulty)));

	if (UShadowGodsQuestSubsystem* Quests = UShadowGodsQuestSubsystem::Get(this))
	{
		Quests->InitializeForPlayer(PlayerState);
	}

	UE_LOG(LogShadowGods, Display, TEXT("Player '%s' started as %s %s on %s."), *PlayerState->GetPlayerName(),
		*PlayerState->RaceID.ToString(), *PlayerState->ClassID.ToString(), *ShadowGodsDifficulty::ToString(Difficulty));
}

void AShadowGodsGameMode::RefillPotions(AShadowGodsPlayerState* PlayerState) const
{
	UShadowGodsInventoryComponent* Inventory = PlayerState ? PlayerState->InventoryComponent.Get() : nullptr;
	if (!Inventory)
	{
		return;
	}

	const int32 FreeRefill = ShadowGodsDifficulty::GetSettings(Difficulty).FreePotionRefill;
	const int32 Held = Inventory->GetItemQuantity(UGA_DrinkPotion::PotionItemID);
	if (Held < FreeRefill)
	{
		Inventory->AddItem(UGA_DrinkPotion::PotionItemID, FreeRefill - Held);
	}
}

void AShadowGodsGameMode::HandleEnemyKilled(AShadowGodsEnemyCharacterBase* Enemy, AActor* Killer)
{
	if (!Enemy)
	{
		return;
	}

	const APawn* KillerPawn = Cast<APawn>(Killer);
	AShadowGodsPlayerState* KillerState = KillerPawn ? KillerPawn->GetPlayerState<AShadowGodsPlayerState>() : nullptr;
	if (KillerState)
	{
		KillerState->Currency += Enemy->CurrencyReward;
	}

	UShadowGodsProgressionSubsystem* Progression = GetGameInstance() ? GetGameInstance()->GetSubsystem<UShadowGodsProgressionSubsystem>() : nullptr;
	for (APlayerState* BasePlayerState : GameState->PlayerArray)
	{
		AShadowGodsPlayerState* PlayerState = Cast<AShadowGodsPlayerState>(BasePlayerState);
		const APawn* Pawn = PlayerState ? PlayerState->GetPawn() : nullptr;
		if (!Pawn || !Progression)
		{
			continue;
		}
		if (PlayerState == KillerState || FVector::Dist(Pawn->GetActorLocation(), Enemy->GetActorLocation()) <= ShadowGodsGameModeTuning::SharedExperienceRadius)
		{
			Progression->AddExperience(PlayerState, Enemy->ExperienceReward);
			ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Reward, Enemy->EnemyDisplayName.ToString(),
				PlayerState == KillerState
					? FString::Printf(TEXT("defeated - +%d XP, +%d gold"), Enemy->ExperienceReward, Enemy->CurrencyReward)
					: FString::Printf(TEXT("defeated - +%d XP"), Enemy->ExperienceReward));
		}
	}

	if (UShadowGodsQuestSubsystem* Quests = UShadowGodsQuestSubsystem::Get(this))
	{
		Quests->NotifyEnemyKilled(Enemy, Killer);
	}
}

void AShadowGodsGameMode::HandlePlayerDied(AShadowGodsCharacterBase* PlayerCharacter, AActor* Killer)
{
	AController* Controller = PlayerCharacter ? PlayerCharacter->GetController() : nullptr;
	AShadowGodsPlayerState* PlayerState = Controller ? Controller->GetPlayerState<AShadowGodsPlayerState>() : nullptr;
	if (!PlayerState)
	{
		return;
	}

	++PlayerState->Deaths;
	const AShadowGodsEnemyCharacterBase* EnemyKiller = Cast<AShadowGodsEnemyCharacterBase>(Killer);
	ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Warning, TEXT("You died"),
		EnemyKiller ? FString::Printf(TEXT("Slain by %s."), *EnemyKiller->EnemyDisplayName.ToString()) : FString(TEXT("Your strength fails you.")));
	UE_LOG(LogShadowGods, Display, TEXT("Player '%s' died (death %d)%s."), *PlayerState->GetPlayerName(), PlayerState->Deaths,
		EnemyKiller ? *FString::Printf(TEXT(" to %s"), *EnemyKiller->EnemyDisplayName.ToString()) : TEXT(""));

	// Souls-like: everything that was fighting this player recovers and goes home.
	for (TActorIterator<AShadowGodsEnemyCharacterBase> It(GetWorld()); It; ++It)
	{
		const AShadowGodsAIControllerBase* AIController = Cast<AShadowGodsAIControllerBase>(It->GetController());
		if (AIController && AIController->GetCurrentTarget() == PlayerCharacter)
		{
			It->ResetEncounterState();
		}
	}

	FTimerHandle RespawnTimer;
	GetWorldTimerManager().SetTimer(RespawnTimer, FTimerDelegate::CreateUObject(this, &AShadowGodsGameMode::RespawnPlayer, TWeakObjectPtr<AController>(Controller)), RespawnDelaySeconds, false);
}

FVector AShadowGodsGameMode::GetRespawnLocation(const AShadowGodsPlayerState* PlayerState) const
{
	FVector Location = FVector::ZeroVector;
	const UShadowGodsSliceWorldSubsystem* Slice = GetWorld()->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
	if (Slice && PlayerState && Slice->GetPointOfInterest(PlayerState->RespawnPointID, Location))
	{
		// Beside the shrine, not inside it.
		return Location + FVector(150.f, 150.f, 0.f);
	}
	if (const AActor* Start = const_cast<AShadowGodsGameMode*>(this)->FindPlayerStart(nullptr))
	{
		return Start->GetActorLocation();
	}
	return Location;
}

void AShadowGodsGameMode::RespawnPlayer(TWeakObjectPtr<AController> Controller)
{
	AController* StrongController = Controller.Get();
	AShadowGodsCharacterBase* Pawn = StrongController ? Cast<AShadowGodsCharacterBase>(StrongController->GetPawn()) : nullptr;
	AShadowGodsPlayerState* PlayerState = StrongController ? StrongController->GetPlayerState<AShadowGodsPlayerState>() : nullptr;
	if (!Pawn || !PlayerState)
	{
		return;
	}

	// The pawn is kept (Souls-likes don't recreate it), so abilities and talents survive death.
	Pawn->TeleportTo(GetRespawnLocation(PlayerState), FRotator(0.f, 90.f, 0.f));
	Pawn->Revive();
	RefillPotions(PlayerState);
	ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::System, TEXT("Shrine of the Vale"), TEXT("You wake beside the shrine, whole again."));
}

void AShadowGodsGameMode::RestAtShrine(AShadowGodsPlayerState* PlayerState, FName RespawnPointID)
{
	AShadowGodsCharacterBase* Pawn = PlayerState ? PlayerState->GetPawn<AShadowGodsCharacterBase>() : nullptr;
	if (!Pawn || Pawn->IsDead())
	{
		return;
	}

	Pawn->RestoreVitals();
	RefillPotions(PlayerState);
	if (!RespawnPointID.IsNone())
	{
		PlayerState->RespawnPointID = RespawnPointID;
	}
	ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::System, TEXT("Rested"), TEXT("Health and potions restored. You will return here if you fall."));
}

bool AShadowGodsGameMode::RequestAttackToken(AActor* Target, AController* Attacker)
{
	if (!Target || !Attacker)
	{
		return false;
	}

	const int32 MaxAttackers = FMath::Max(1, ShadowGodsDifficulty::GetSettings(Difficulty).MaxSimultaneousAttackers);
	TArray<TWeakObjectPtr<AController>>& Holders = AttackTokens.FindOrAdd(Target);

	// A token is held only while its owner's attack is in progress.
	Holders.RemoveAll([Attacker](const TWeakObjectPtr<AController>& Holder)
	{
		const AController* HolderController = Holder.Get();
		if (!HolderController)
		{
			return true;
		}
		if (HolderController == Attacker)
		{
			return false;
		}
		const AShadowGodsCharacterBase* HolderPawn = Cast<AShadowGodsCharacterBase>(HolderController->GetPawn());
		return !HolderPawn || HolderPawn->IsDead() || !HolderPawn->HasGameplayTag(ShadowGodsGameplayTags::State_Attacking);
	});

	if (Holders.Contains(Attacker))
	{
		return true;
	}
	if (Holders.Num() < MaxAttackers)
	{
		Holders.Add(Attacker);
		return true;
	}
	return false;
}
