#include "Testing/ShadowGodsArtReviewDirector.h"
#include "AI/Enemies/ShadowGodsEnemy_BarrowWarden.h"
#include "AI/Enemies/ShadowGodsEnemy_Beastkin.h"
#include "AI/Enemies/ShadowGodsEnemy_CultistCaster.h"
#include "AI/Enemies/ShadowGodsEnemy_Undead.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Characters/ShadowGodsPlayerCharacter.h"
#include "AbilitySystemComponent.h"
#include "ShadowGodsGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "World/ShadowGodsSliceLayout.h"
#include "ShadowGods.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

namespace ShadowGodsArtReview
{
	const FVector LineupOrigin(-1500.f, -2300.f, 0.f);
}

AShadowGodsArtReviewDirector::AShadowGodsArtReviewDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void AShadowGodsArtReviewDirector::BeginPlay()
{
	Super::BeginPlay();
	using namespace ShadowGodsArtReview;
	using namespace ShadowGodsSliceLayout;

	const FVector L = LineupOrigin;
	Shots = {
		{ TEXT("lineup_wide"), L + FVector(-1000.f, 60.f, 210.f), L + FVector(0.f, 60.f, 95.f), 75.f },
		{ TEXT("lineup_heroes"), L + FVector(-380.f, -380.f, 150.f), L + FVector(0.f, -380.f, 100.f), 62.f },
		{ TEXT("lineup_enemies"), L + FVector(-430.f, 420.f, 170.f), L + FVector(0.f, 420.f, 115.f), 66.f },
		{ TEXT("lineup_back"), L + FVector(420.f, 150.f, 200.f), L + FVector(0.f, 0.f, 100.f), 70.f },
		{ TEXT("guard_front"), L + FVector(-380.f, -380.f, 150.f), L + FVector(0.f, -380.f, 110.f), 62.f },
		{ TEXT("guard_side"), L + FVector(-120.f, -900.f, 150.f), L + FVector(0.f, -560.f, 115.f), 50.f },
		{ TEXT("guard_back"), L + FVector(330.f, -470.f, 190.f), L + FVector(0.f, -420.f, 120.f), 62.f },
		{ TEXT("guard_sparks"), L + FVector(-300.f, -380.f, 140.f), L + FVector(0.f, -380.f, 120.f), 62.f },
		{ TEXT("gizmo_hand"), L + FVector(-75.f, -680.f, 120.f), L + FVector(0.f, -625.f, 95.f), 55.f },
		{ TEXT("gizmo_side"), L + FVector(-20.f, -760.f, 120.f), L + FVector(0.f, -600.f, 110.f), 60.f },
		// The enemies die (see Tick): mid-fall, then long after the clip ends - they must stay down.
		{ TEXT("death_fall"), L + FVector(-480.f, 420.f, 190.f), L + FVector(0.f, 420.f, 70.f), 66.f },
		{ TEXT("death_down"), L + FVector(-480.f, 420.f, 190.f), L + FVector(0.f, 420.f, 40.f), 66.f },
		// ...and revived (as a player is at the shrine): back on their feet, on their capsules.
		{ TEXT("death_revived"), L + FVector(-480.f, 420.f, 190.f), L + FVector(0.f, 420.f, 90.f), 66.f },
		{ TEXT("village"), FVector(-2300.f, -4300.f, 900.f), FVector(0.f, -900.f, 700.f), 70.f },
		{ TEXT("castle_approach"), FVector(0.f, -3800.f, 180.f), FVector(0.f, -800.f, 1700.f), 75.f },
		{ TEXT("castle_gate"), FVector(-520.f, -2050.f, 240.f), FVector(0.f, -1000.f, 520.f), 72.f },
		{ TEXT("castle_north"), FVector(3300.f, 1900.f, 700.f), FVector(0.f, 0.f, 1900.f), 70.f },
		{ TEXT("castle_aerial"), FVector(-3800.f, -3400.f, 4200.f), FVector(0.f, -100.f, 1400.f), 62.f },
		{ TEXT("castle_spires"), FVector(-1500.f, -2600.f, 300.f), FVector(0.f, -200.f, 4200.f), 70.f },
		{ TEXT("village_square"), FVector(1250.f, -2150.f, 330.f), FVector(-400.f, -1400.f, 150.f), 72.f },
		{ TEXT("house"), FVector(-250.f, -2750.f, 220.f), FVector(680.f, -2330.f, 340.f), 68.f },
		{ TEXT("street_east"), FVector(0.f, 3500.f, 260.f), FVector(0.f, 1200.f, 600.f), 72.f },
		{ TEXT("mill"), FVector(900.f, -1500.f, 260.f), MillCenter + FVector(0.f, 0.f, 600.f), 70.f },
		{ TEXT("shrine"), FVector(-450.f, -1950.f, 200.f), FVector(-940.f, -1680.f, 170.f), 60.f },
		{ TEXT("sunken_field"), FVector(-1700.f, -1100.f, 380.f), FVector(-3400.f, 300.f, 80.f), 70.f },
		{ TEXT("thornhollow"), FVector(120.f, 3500.f, 230.f), FVector(-200.f, 6000.f, 320.f), 70.f },
		{ TEXT("thornhollow_clearing"), FVector(420.f, 6000.f, 260.f), FVector(0.f, 7000.f, 80.f), 70.f },
		{ TEXT("duskwatch"), FVector(3900.f, -1100.f, 420.f), TowerPlatformCenter + FVector(0.f, 0.f, 700.f), 70.f },
		{ TEXT("duskwatch_top"), TowerPlatformCenter + FVector(-450.f, -520.f, 640.f), TowerPlatformCenter + FVector(0.f, 100.f, 420.f), 70.f },
		{ TEXT("barrow_entrance"), FVector(-4400.f, 700.f, 320.f), FVector(BarrowNorthX, 0.f, 240.f), 70.f },
		{ TEXT("barrow_hall"), FVector(BarrowInnerX - 150.f, 950.f, 330.f), SarcophagusCenter + FVector(0.f, 0.f, 80.f), 70.f },
		{ TEXT("eclipse"), FVector(0.f, -2400.f, 300.f), EclipseCenter, 60.f },
		{ TEXT("overview"), FVector(-5200.f, -7600.f, 5200.f), FVector(-400.f, 800.f, 0.f), 75.f },
	};

	FString Filter;
	if (FParse::Value(FCommandLine::Get(), TEXT("SGArtReview="), Filter) && !Filter.IsEmpty())
	{
		Shots.RemoveAll([&Filter](const FShot& Shot) { return !Shot.Name.Contains(Filter); });
	}

	SpawnLineup();
	Camera = GetWorld()->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (Camera)
	{
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	NextActionTime = FPlatformTime::Seconds() + 4.0;
	UE_LOG(LogShadowGods, Display, TEXT("Art review: %d shots."), Shots.Num());
}

void AShadowGodsArtReviewDirector::SpawnLineup()
{
	using namespace ShadowGodsArtReview;
	UWorld* World = GetWorld();

	struct FHero { FName Class; FName Race; };
	const FHero Heroes[] = {
		{ TEXT("Class_Warrior"), TEXT("Race_Human") },
		{ TEXT("Class_Cleric"), TEXT("Race_Dwarf") },
		{ TEXT("Class_Sorcerer"), TEXT("Race_Elf") },
		{ TEXT("Class_Rogue"), TEXT("Race_Halfling") },
	};
	float Y = -600.f;
	for (const FHero& Hero : Heroes)
	{
		const FTransform Spawn(FRotator(0.f, 180.f, 0.f), LineupOrigin + FVector(0.f, Y, 100.f));
		if (AShadowGodsPlayerCharacter* Character = World->SpawnActorDeferred<AShadowGodsPlayerCharacter>(AShadowGodsPlayerCharacter::StaticClass(), Spawn, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Character->ArtArchetypeOverride = Hero.Class;
			Character->ArtRaceOverride = Hero.Race;
			Character->AutoPossessPlayer = EAutoReceiveInput::Disabled;
			Character->FinishSpawning(Spawn);
			LineupHeroes.Add(Character);
		}
		Y += 150.f;
	}

	const TSubclassOf<AShadowGodsCharacterBase> Enemies[] = {
		AShadowGodsEnemy_Undead::StaticClass(),
		AShadowGodsEnemy_CultistCaster::StaticClass(),
		AShadowGodsEnemy_Beastkin::StaticClass(),
		AShadowGodsEnemy_BarrowWarden::StaticClass(),
	};
	Y = 150.f;
	for (const TSubclassOf<AShadowGodsCharacterBase>& EnemyClass : Enemies)
	{
		const FTransform Spawn(FRotator(0.f, 180.f, 0.f), LineupOrigin + FVector(0.f, Y, 130.f));
		if (AShadowGodsCharacterBase* Enemy = World->SpawnActorDeferred<AShadowGodsCharacterBase>(EnemyClass, Spawn, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Enemy->AutoPossessAI = EAutoPossessAI::Disabled;
			Enemy->FinishSpawning(Spawn);
			LineupEnemies.Add(Enemy);
		}
		Y += 190.f;
	}
}

void AShadowGodsArtReviewDirector::FrameShot(const FShot& Shot)
{
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (!Camera || !Controller)
	{
		return;
	}
	Camera->SetActorLocationAndRotation(Shot.Camera, (Shot.Target - Shot.Camera).Rotation());
	Camera->GetCameraComponent()->SetFieldOfView(Shot.FieldOfView);
	Controller->SetViewTarget(Camera);

	const bool bGuard = Shot.Name.StartsWith(TEXT("guard"));
	for (const TWeakObjectPtr<AShadowGodsCharacterBase>& Hero : LineupHeroes)
	{
		if (UAbilitySystemComponent* ASC = Hero.IsValid() ? Hero->GetAbilitySystemComponent() : nullptr)
		{
			ASC->SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Blocking, bGuard ? 1 : 0);
		}
	}
	if (Controller->GetHUD())
	{
		Controller->GetHUD()->bShowHUD = false;
	}
}

void AShadowGodsArtReviewDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = FPlatformTime::Seconds();
	if (ShotIndex >= 0)
	{
		FrameSeconds += DeltaSeconds;
		++Frames;
	}
	if (Now < NextActionTime)
	{
		return;
	}
#if WITH_EDITOR
	// New materials compile their shaders on first use; shots wait for them.
	if (GShaderCompilingManager && GShaderCompilingManager->HasShaderJobs())
	{
		NextActionTime = Now + 0.5;
		return;
	}
#endif

	if (bWaitingForCapture)
	{
		const FShot& Shot = Shots[ShotIndex];
		if (Shot.Name == TEXT("death_revived"))
		{
			if (ReviveTime < 0.0)
			{
				ReviveTime = Now;
				for (const TWeakObjectPtr<AShadowGodsCharacterBase>& Enemy : LineupEnemies)
				{
					if (UAbilitySystemComponent* ASC = Enemy.IsValid() ? Enemy->GetAbilitySystemComponent() : nullptr)
					{
						ASC->SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Dead, 0);
					}
				}
			}
			if (Now - ReviveTime < 1.5)
			{
				NextActionTime = ReviveTime + 1.5;
				return;
			}
		}
		else if (Shot.Name.StartsWith(TEXT("death")))
		{
			if (DeathTime < 0.0)
			{
				// Kill the enemy lineup the way a fatal hit does (the replicated tag drives the art).
				DeathTime = Now;
				for (const TWeakObjectPtr<AShadowGodsCharacterBase>& Enemy : LineupEnemies)
				{
					if (UAbilitySystemComponent* ASC = Enemy.IsValid() ? Enemy->GetAbilitySystemComponent() : nullptr)
					{
						ASC->SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Dead, 1);
					}
				}
			}
			const double Wait = Shot.Name == TEXT("death_fall") ? 0.45 : 6.0;
			if (Now - DeathTime < Wait)
			{
				NextActionTime = DeathTime + Wait;
				return;
			}
		}
		if (Shot.Name == TEXT("guard_sparks") && !bSparksFired)
		{
			bSparksFired = true;
			NextActionTime = Now + 0.07; // capture the bursts a few frames in, at full spread
			// One of each outcome, from an attacker straight in front.
			const EShadowGodsHitFeedback Kinds[] = { EShadowGodsHitFeedback::Blocked, EShadowGodsHitFeedback::PerfectBlock, EShadowGodsHitFeedback::GuardBreak, EShadowGodsHitFeedback::Blocked };
			for (int32 Index = 0; Index < LineupHeroes.Num(); ++Index)
			{
				if (AShadowGodsCharacterBase* Hero = LineupHeroes[Index].Get())
				{
					Hero->OnHitFeedback.Broadcast(Hero, Kinds[Index % UE_ARRAY_COUNT(Kinds)], Hero->GetActorLocation() + Hero->GetActorForwardVector() * 200.f, nullptr);
				}
			}
			return;
		}
		FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("artreview_%02d_%s.png"), ShotIndex, *Shot.Name), false, false);
		UE_LOG(LogShadowGods, Display, TEXT("Art review: captured %s."), *Shot.Name);
		bWaitingForCapture = false;
		NextActionTime = Now + 0.6;
		return;
	}

	++ShotIndex;
	if (!Shots.IsValidIndex(ShotIndex))
	{
		UE_LOG(LogShadowGods, Display, TEXT("Art review: done (average frame %.1f ms over %d frames)."), Frames > 0 ? FrameSeconds * 1000.0 / Frames : 0.0, Frames);
		FPlatformMisc::RequestExit(false);
		SetActorTickEnabled(false);
		return;
	}
	FrameShot(Shots[ShotIndex]);
	bWaitingForCapture = true;
	NextActionTime = Now + (ShotIndex == 0 ? 5.0 : 2.5);
}
