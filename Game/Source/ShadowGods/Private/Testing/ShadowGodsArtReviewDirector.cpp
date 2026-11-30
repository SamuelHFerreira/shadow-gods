#include "Testing/ShadowGodsArtReviewDirector.h"
#include "Art/ShadowGodsCharacterArtComponent.h"
#include "AI/Enemies/ShadowGodsEnemy_BarrowWarden.h"
#include "AI/Enemies/ShadowGodsEnemy_Beastkin.h"
#include "AI/Enemies/ShadowGodsEnemy_CultistCaster.h"
#include "AI/Enemies/ShadowGodsEnemy_Undead.h"
#include "AI/Enemies/ShadowGodsEnemy_Galeport.h"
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
#include "World/ShadowGodsGaleportLayout.h"
#include "ShadowGods.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

namespace ShadowGodsArtReview
{
	// On the western road outside the town, clear of everything.
	const FVector LineupOrigin(0.f, -9900.f, 0.f);
	// The speaking NPCs' looks, in a row along the road east of the lineup (out of its shots).
	const FVector NpcLineupOrigin(0.f, -9900.f + 2500.f, 0.f);
	const TCHAR* const NpcLooks[] = {
		TEXT("Npc_Herald"), TEXT("Npc_Trader"), TEXT("Npc_Mayor"), TEXT("Npc_Harbormaster"), TEXT("Npc_Commodore"),
		TEXT("Npc_Alchemist"), TEXT("Npc_Shipwright"), TEXT("Npc_Chandler"), TEXT("Npc_Ferryman"), TEXT("Npc_Ferrywoman"),
		TEXT("Npc_Lamplighter"), TEXT("Npc_Cartographer"), TEXT("Npc_Innkeeper"), TEXT("Npc_Tollwarden"),
	};
	constexpr float NpcSpacing = 140.f;

	// On Galeport's square, between the monument and the Gilded Gull (local X 900, Y 500).
	FVector GaleportLineupOrigin()
	{
		return ShadowGodsGaleport::ToWorld(FVector2D(900.f, 500.f));
	}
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
		// Corvane Keep on its spur, from the road outside Millhaven's north gate.
		{ TEXT("horizon_north"), FVector(9500.f, 800.f, GetGroundHeight(FVector2D(9500.f, 800.f)) + 450.f), CorvaneSpurSummit + FVector(0.f, 0.f, 6000.f), 45.f },
		{ TEXT("horizon_east"), FVector(-3000.f, 9500.f, 400.f), FVector(-20000.f, 80000.f, 6000.f), 70.f },
		{ TEXT("horizon_west"), FVector(500.f, -12500.f, 300.f), FVector(4000.f, -80000.f, 8000.f), 70.f },
		{ TEXT("horizon_south"), FVector(-9500.f, 3000.f, 350.f), FVector(-80000.f, -15000.f, 8000.f), 70.f },
		{ TEXT("overview"), FVector(-15000.f, -23000.f, 15000.f), FVector(-1500.f, 2500.f, 0.f), 75.f },
	};

	// Galeport and Greyspire.
	{
		using namespace ShadowGodsGaleport;
		const FPlan& Plan = GetPlan();
		const FDeck& Grand = *Plan.FindDeck(TEXT("GrandPier"));
		const FDeck& East = *Plan.FindDeck(TEXT("EastPier"));
		const FDeck& Slip = *Plan.FindDeck(TEXT("Slipway"));
		const FVector G = GaleportLineupOrigin();
		const FVector GL = G + FVector(0.f, 0.f, 100.f);
		const FVector Across = FVector(Polar(90.f, 1.f).GetRotated(GaleportFrontYaw), 0.f);
		const FVector Front = FVector(Polar(0.f, 1.f).GetRotated(GaleportFrontYaw), 0.f);
		Shots.Append({
			{ TEXT("galeport_from_road"), FVector(0.f, -11500.f, 260.f), ToWorld(FVector2D::ZeroVector, 1200.f), 60.f },
			{ TEXT("galeport_from_town"), FVector(-3200.f, 2600.f, 2600.f), ToWorld(FVector2D::ZeroVector, 300.f), 45.f },
			{ TEXT("galeport_cliffs"), FVector(10500.f, -6500.f, 400.f), ToWorld(Polar(10.f, 6000.f), -2500.f), 70.f },
			{ TEXT("galeport_approach"), ToWorld(Polar(-8.f, 14500.f), 2600.f), ToWorld(FVector2D::ZeroVector, 600.f), 62.f },
			{ TEXT("galeport_aerial"), ToWorld(Polar(25.f, 10500.f), 8500.f), ToWorld(Polar(180.f, 800.f), 0.f), 62.f },
			{ TEXT("galeport_map"), ToWorld(FVector2D::ZeroVector, 32000.f), ToWorld(FVector2D(1.f, 0.f), 0.f), 34.f },
			{ TEXT("galeport_pier"), ToWorld(Grand.At(Grand.Length() - 500.f, 120.f), 190.f), ToWorld(Polar(0.f, 2500.f), 700.f), 72.f },
			{ TEXT("galeport_ferry"), ToWorld(Polar(9.f, 6300.f), 320.f), ToWorld(Grand.At(Grand.Length() - 1300.f, -900.f), 650.f), 62.f },
			{ TEXT("galeport_landing"), ToWorld(Polar(0.f, 4300.f), 260.f), ToWorld(Polar(0.f, 7200.f), 300.f), 74.f },
			{ TEXT("galeport_square"), ToWorld(Polar(0.f, 1650.f), 260.f), ToWorld(Polar(-150.f, 2950.f), 800.f), 74.f },
			{ TEXT("galeport_windhall"), ToWorld(Polar(-150.f, 800.f), 200.f), ToWorld(Polar(-150.f, 3000.f), 1100.f), 72.f },
			{ TEXT("galeport_admiralty"), ToWorld(Polar(150.f, 800.f), 200.f), ToWorld(Polar(150.f, 3000.f), 1000.f), 72.f },
			{ TEXT("galeport_tavern"), ToWorld(Polar(15.f, 1700.f), 220.f), ToWorld(Polar(30.f, 2950.f), 550.f), 72.f },
			{ TEXT("galeport_ring"), ToWorld(Polar(-25.f, RingRadius), 230.f), ToWorld(Polar(15.f, RingRadius), 350.f), 72.f },
			{ TEXT("galeport_works"), ToWorld(Polar(-118.f, 3900.f), 300.f), ToWorld(Polar(-98.f, 5250.f), 900.f), 72.f },
			{ TEXT("galeport_harbor"), ToWorld(Polar(-28.f, 6300.f), 1800.f), ToWorld(Polar(30.f, 8500.f), 0.f), 72.f },
			{ TEXT("galeport_eastpier"), ToWorld(East.At(400.f, -150.f), 220.f), ToWorld(East.At(East.Length() - 300.f, 400.f), 600.f), 74.f },
			{ TEXT("galeport_shipyard"), ToWorld(Polar(60.f, 4900.f), 420.f), ToWorld(Slip.At(Slip.Length() * 0.6f, 0.f), 350.f), 72.f },
			{ TEXT("galeport_shrine"), ToWorld(Polar(180.f, 3700.f), 220.f), ToWorld(Polar(180.f, 5600.f), 1200.f), 72.f },
			{ TEXT("galeport_lighthouse"), ToWorld(Polar(-40.f, 4300.f), 200.f), ToWorld(Polar(-40.f, 6450.f), 1700.f), 72.f },
			{ TEXT("galeport_overlook"), ToWorld(Plan.FindDeck(TEXT("OverlookNorth"))->At(150.f, 0.f), 180.f), ToWorld(Polar(-150.f, 30000.f), -7000.f), 72.f },
			{ TEXT("galeport_ferrymast"), FVector(12500.f, -400.f, 500.f), FVector(FerryMastCenter, 1700.f), 70.f },
			// The players' berths (fill them with -SGBerthPreview=<ItemID,...>) and the Vale's other masts.
			{ TEXT("galeport_berths_harbour"), ToWorld(Polar(-25.f, 17500.f), 5200.f), ToWorld(Polar(0.f, 7000.f), -600.f), 62.f },
			{ TEXT("galeport_berths_plan"), ToWorld(Polar(-20.f, 4500.f), 36000.f), ToWorld(Polar(-20.f, 4500.f) + FVector2D(1.f, 0.f), 0.f), 62.f },
			{ TEXT("galeport_berths_grand"), ToWorld(Polar(-14.f, 6800.f), 700.f), ToWorld(FVector2D(10200.f, 1900.f), 400.f), 70.f },
			{ TEXT("galeport_berths_east"), ToWorld(Polar(-60.f, 7300.f), 500.f), ToWorld(East.At(2600.f, 0.f), 300.f), 74.f },
			{ TEXT("galeport_berths_west"), ToWorld(Polar(115.f, 6300.f), 900.f), ToWorld(FVector2D(-2200.f, 10200.f), 300.f), 70.f },
			{ TEXT("galeport_masts_duskwatch"), FVector(DuskwatchMastCenter + FVector2D(-4200.f, 2600.f), 700.f), FVector(DuskwatchMastCenter, 1300.f), 70.f },
			{ TEXT("galeport_masts_ashgrave"), FVector(AshgraveMastCenter + FVector2D(4200.f, 2800.f), 700.f), FVector(AshgraveMastCenter, 1300.f), 70.f },
			{ TEXT("galeport_lineup"), GL - Front * 1300.f + Across * 230.f + FVector(0.f, 0.f, 140.f), GL + Across * 230.f, 66.f },
			{ TEXT("galeport_lineup_heroes"), GL - Front * 450.f - Across * 305.f + FVector(0.f, 0.f, 50.f), GL - Across * 305.f, 55.f },
			{ TEXT("galeport_lineup_foes"), GL - Front * 650.f + Across * 425.f + FVector(0.f, 0.f, 60.f), GL + Across * 425.f, 62.f },
		});
	}

	// The NPC looks, five to a shot.
	{
		const int32 Count = UE_ARRAY_COUNT(NpcLooks);
		for (int32 First = 0, Shot = 1; First < Count; First += 5, ++Shot)
		{
			const float Middle = (First + FMath::Min(First + 4, Count - 1)) * 0.5f;
			const FVector Centre = NpcLineupOrigin + FVector(0.f, (Middle - (Count - 1) * 0.5f) * NpcSpacing, 0.f);
			Shots.Add({ FString::Printf(TEXT("npc_lineup_%d"), Shot), Centre + FVector(-620.f, 0.f, 160.f), Centre + FVector(0.f, 0.f, 105.f), 62.f });
		}
	}

	// -SGArtReview=<text> keeps the shots whose name contains it; several, joined by '+', keep any
	// of them (e.g. -SGArtReview=horizon+overview+town_square).
	FString Filter;
	if (FParse::Value(FCommandLine::Get(), TEXT("SGArtReview="), Filter) && !Filter.IsEmpty())
	{
		TArray<FString> Parts;
		Filter.ParseIntoArray(Parts, TEXT("+"));
		Shots.RemoveAll([&Parts](const FShot& Shot)
		{
			return !Parts.ContainsByPredicate([&Shot](const FString& Part) { return Shot.Name.Contains(Part); });
		});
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

	// Galeport's: the Sailor and the Captain he becomes, and the city's enemies, on its square.
	{
		const FVector G = GaleportLineupOrigin();
		const FVector Front = FVector(ShadowGodsGaleport::Polar(0.f, 1.f).GetRotated(ShadowGodsSliceLayout::GaleportFrontYaw), 0.f);
		const FVector Across = FVector(ShadowGodsGaleport::Polar(90.f, 1.f).GetRotated(ShadowGodsSliceLayout::GaleportFrontYaw), 0.f);
		const float FacingYaw = (-Front).Rotation().Yaw;
		const FHero Sailors[] = { { TEXT("Class_Sailor"), TEXT("Race_Human") }, { TEXT("Class_Captain"), TEXT("Race_Human") } };
		float Offset = -380.f;
		for (const FHero& Hero : Sailors)
		{
			const FTransform Spawn(FRotator(0.f, FacingYaw, 0.f), G + Across * Offset + FVector(0.f, 0.f, 100.f));
			if (AShadowGodsPlayerCharacter* Character = World->SpawnActorDeferred<AShadowGodsPlayerCharacter>(AShadowGodsPlayerCharacter::StaticClass(), Spawn, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Character->ArtArchetypeOverride = Hero.Class;
				Character->ArtRaceOverride = Hero.Race;
				Character->AutoPossessPlayer = EAutoReceiveInput::Disabled;
				Character->FinishSpawning(Spawn);
			}
			Offset += 150.f;
		}
		const TSubclassOf<AShadowGodsCharacterBase> Foes[] = {
			AShadowGodsEnemy_SkyPirate::StaticClass(), AShadowGodsEnemy_PirateGunner::StaticClass(), AShadowGodsEnemy_Smuggler::StaticClass(),
			AShadowGodsEnemy_AetherWraith::StaticClass(), AShadowGodsEnemy_Duelist::StaticClass(), AShadowGodsEnemy_PirateLord::StaticClass(),
		};
		Offset = 0.f;
		for (const TSubclassOf<AShadowGodsCharacterBase>& FoeClass : Foes)
		{
			const FTransform Spawn(FRotator(0.f, FacingYaw, 0.f), G + Across * Offset + FVector(0.f, 0.f, 130.f));
			if (AShadowGodsCharacterBase* Foe = World->SpawnActorDeferred<AShadowGodsCharacterBase>(FoeClass, Spawn, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Foe->AutoPossessAI = EAutoPossessAI::Disabled;
				Foe->FinishSpawning(Spawn);
			}
			Offset += 170.f;
		}
	}

	// The NPC looks: static figures standing on the ground (the anim blueprint idles them).
	{
		const int32 Count = UE_ARRAY_COUNT(NpcLooks);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector Spot = NpcLineupOrigin + FVector(0.f, (Index - (Count - 1) * 0.5f) * NpcSpacing, 0.f);
			FHitResult Hit;
			FCollisionQueryParams Params(TEXT("ArtReviewNpcGround"));
			const bool bGround = World->LineTraceSingleByChannel(Hit, Spot + FVector(0.f, 0.f, 3000.f), Spot - FVector(0.f, 0.f, 3000.f), ECC_Visibility, Params);
			const float HalfHeight = 90.f;
			const FVector Where = (bGround ? Hit.ImpactPoint : Spot) + FVector(0.f, 0.f, HalfHeight);
			if (AActor* Figure = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FRotator(0.f, 180.f, 0.f), Where)))
			{
				USceneComponent* Root = NewObject<USceneComponent>(Figure, TEXT("Root"));
				Figure->SetRootComponent(Root);
				Root->RegisterComponent();
				Figure->SetActorLocationAndRotation(Where, FRotator(0.f, 180.f, 0.f));
				UShadowGodsCharacterArtComponent::AddToFigure(Figure, Root, HalfHeight, NpcLooks[Index]);
			}
		}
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
