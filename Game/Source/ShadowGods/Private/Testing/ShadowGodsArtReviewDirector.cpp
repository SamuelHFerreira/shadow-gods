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
	// On the western road outside the town, clear of everything.
	const FVector LineupOrigin(0.f, -9900.f, 0.f);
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
		// Millhaven from the road the player arrives by, from the air, and straight down (the plan).
		{ TEXT("village"), FVector(0.f, -11500.f, 250.f), FVector(0.f, -3000.f, 1800.f), 75.f },
		{ TEXT("town_aerial"), FVector(-9000.f, -14500.f, 9000.f), FVector(0.f, -500.f, 300.f), 60.f },
		{ TEXT("town_map"), FVector(0.f, 0.f, 30000.f), FVector(1.f, 0.f, 0.f), 30.f },
		{ TEXT("town_wall_west"), FVector(-1100.f, -10200.f, 260.f), FVector(0.f, -7356.f, 900.f), 72.f },
		{ TEXT("town_wall_south"), FVector(-10500.f, -3500.f, 500.f), FVector(-7300.f, 0.f, 800.f), 70.f },
		{ TEXT("town_gate_inside"), FVector(0.f, -5600.f, 220.f), FVector(0.f, -7400.f, 520.f), 72.f },
		{ TEXT("town_west_street"), FVector(0.f, -6900.f, 260.f), FVector(0.f, -5000.f, 300.f), 72.f },
		{ TEXT("town_square"), FVector(1900.f, -5000.f, 330.f), FVector(-300.f, -3200.f, 220.f), 74.f },
		{ TEXT("town_guildhall"), FVector(-700.f, -3500.f, 260.f), FVector(-1480.f, -5660.f, 750.f), 72.f },
		{ TEXT("town_tavern"), FVector(1470.f, -4250.f, 240.f), FVector(1470.f, -5620.f, 450.f), 72.f },
		{ TEXT("town_street_north"), FVector(2900.f, -150.f, 220.f), FVector(7200.f, 0.f, 520.f), 72.f },
		{ TEXT("town_street_east"), FVector(0.f, 2900.f, 250.f), FVector(0.f, 7356.f, 520.f), 72.f },
		{ TEXT("town_ring"), FVector(3324.f, 3324.f, 220.f), FVector(1608.f, 4417.f, 330.f), 72.f },
		{ TEXT("town_chapel"), FVector(-1500.f, 3100.f, 1100.f), FVector(-3267.f, 4889.f, 1300.f), 70.f },
		{ TEXT("town_rooftops"), FVector(0.f, -1450.f, 950.f), FVector(4500.f, -5200.f, 0.f), 70.f },
		// The citadel on its crag.
		{ TEXT("castle_approach"), FVector(0.f, -6300.f, 200.f), FVector(0.f, -1000.f, 2200.f), 75.f },
		{ TEXT("castle_stair"), FVector(-900.f, -3650.f, 180.f), FVector(0.f, -1550.f, 900.f), 72.f },
		{ TEXT("castle_gate"), FVector(-520.f, -1450.f, 940.f), FVector(0.f, -1000.f, 1220.f), 72.f },
		{ TEXT("castle_north"), FVector(6200.f, 1500.f, 600.f), FVector(0.f, 0.f, 2400.f), 70.f },
		{ TEXT("castle_aerial"), FVector(-3800.f, -5400.f, 5200.f), FVector(0.f, -600.f, 1800.f), 62.f },
		{ TEXT("castle_spires"), FVector(-1500.f, -3800.f, 300.f), FVector(0.f, -200.f, 4800.f), 70.f },
		// Outside the walls and the encounters.
		{ TEXT("mill"), FVector(8000.f, -6900.f, 500.f), MillCenter + FVector(0.f, 0.f, 1100.f), 70.f },
		{ TEXT("farm"), FVector(5600.f, -5200.f, 500.f), FVector(8200.f, -7600.f, 300.f), 70.f },
		{ TEXT("shrine"), FVector(-900.f, -3850.f, 200.f), FVector(-1570.f, -4420.f, 170.f), 60.f },
		{ TEXT("sunken_field"), FVector(-9000.f, -2600.f, 500.f), FVector(-12800.f, 300.f, 80.f), 70.f },
		{ TEXT("thornhollow"), FVector(120.f, 12400.f, 230.f), FVector(-200.f, 15000.f, 320.f), 70.f },
		{ TEXT("thornhollow_clearing"), FVector(420.f, 19800.f, 260.f), FVector(0.f, 20800.f, 80.f), 70.f },
		{ TEXT("duskwatch"), FVector(TowerPlatformCenter.X - 2100.f, -1100.f, 420.f), TowerPlatformCenter + FVector(0.f, 0.f, 700.f), 70.f },
		{ TEXT("duskwatch_top"), TowerPlatformCenter + FVector(-450.f, -520.f, 640.f), TowerPlatformCenter + FVector(0.f, 100.f, 420.f), 70.f },
		{ TEXT("barrow_entrance"), FVector(BarrowNorthX + 800.f, 700.f, 320.f), FVector(BarrowNorthX, 0.f, 240.f), 70.f },
		{ TEXT("barrow_hall"), FVector(BarrowInnerX - 150.f, 950.f, 330.f), SarcophagusCenter + FVector(0.f, 0.f, 80.f), 70.f },
		// The horizon: the eclipse, Corvane Keep on the northern mountains, the Vale's sides.
		{ TEXT("eclipse"), FVector(0.f, -3000.f, 300.f), EclipseCenter, 60.f },
		{ TEXT("horizon_north"), FVector(1200.f, 0.f, 1000.f), FVector(150000.f, 30000.f, 25000.f), 60.f },
		{ TEXT("horizon_east"), FVector(-3000.f, 9500.f, 400.f), FVector(-20000.f, 80000.f, 6000.f), 70.f },
		{ TEXT("horizon_west"), FVector(500.f, -12500.f, 300.f), FVector(4000.f, -80000.f, 8000.f), 70.f },
		{ TEXT("horizon_south"), FVector(-9500.f, 3000.f, 350.f), FVector(-80000.f, -15000.f, 8000.f), 70.f },
		{ TEXT("overview"), FVector(-15000.f, -23000.f, 15000.f), FVector(-1500.f, 2500.f, 0.f), 75.f },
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
