#include "World/ShadowGodsVoyageSubsystem.h"
#include "World/ShadowGodsGaleportLayout.h"
#include "World/ShadowGodsSliceLayout.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "Core/ShadowGodsMessages.h"
#include "Core/ShadowGodsPlayerController.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Items/ShadowGodsVessels.h"
#include "Net/ShadowGodsNPCActor.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"

namespace ShadowGodsVoyages
{
	const UDataTable* GetItems(const UObject* WorldContextObject)
	{
		const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(WorldContextObject);
		return Data ? Data->GetItems() : nullptr;
	}
}

UShadowGodsVoyageSubsystem* UShadowGodsVoyageSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UShadowGodsVoyageSubsystem>() : nullptr;
}

void UShadowGodsVoyageSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (InWorld.GetNetMode() != NM_Client)
	{
		InWorld.GetTimerManager().SetTimer(DiscoveryTimer, FTimerDelegate::CreateUObject(this, &UShadowGodsVoyageSubsystem::TickDiscovery), 0.5f, true);
	}
}

void UShadowGodsVoyageSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DiscoveryTimer);
	}
	Super::Deinitialize();
}

const TArray<FShadowGodsMooring>& UShadowGodsVoyageSubsystem::GetMoorings()
{
	static const TArray<FShadowGodsMooring> Moorings = []
	{
		using namespace ShadowGodsSliceLayout;
		return TArray<FShadowGodsMooring>{
			{ UShadowGodsSliceWorldSubsystem::POI_GaleportFerry, TEXT("Galeport's Grand Pier"), TEXT("npc_ferry_galeport"), ShadowGodsGaleport::ToWorldYaw(180.f) },
			{ UShadowGodsSliceWorldSubsystem::POI_FerryVale, TEXT("Millhaven's mooring mast"), TEXT("npc_ferry_vale"), GetFerryMast().FrontYaw() },
			{ UShadowGodsSliceWorldSubsystem::POI_DuskwatchMast, TEXT("the Duskwatch mast"), TEXT("npc_dockhand_duskwatch"), GetDuskwatchMast().FrontYaw() },
			{ UShadowGodsSliceWorldSubsystem::POI_AshgraveMast, TEXT("the Ashgrave mast"), TEXT("npc_dockhand_ashgrave"), GetAshgraveMast().FrontYaw() },
		};
	}();
	return Moorings;
}

const FShadowGodsMooring* UShadowGodsVoyageSubsystem::FindMooring(FName LandingID)
{
	return GetMoorings().FindByPredicate([LandingID](const FShadowGodsMooring& Mooring) { return Mooring.LandingID == LandingID; });
}

TArray<FShadowGodsVoyageOption> UShadowGodsVoyageSubsystem::GetOptions(const AShadowGodsPlayerState* Player, const AShadowGodsNPCActor* Keeper, const UDataTable* Items)
{
	TArray<FShadowGodsVoyageOption> Options;
	if (!Player || !Keeper || !FindMooring(Keeper->MooringID))
	{
		return Options;
	}
	if (Keeper->NpcRole == EShadowGodsNpcRole::Ferry)
	{
		if (const FShadowGodsMooring* Across = FindMooring(Keeper->FerryDestinationID))
		{
			Options.Add({ Across->LandingID, true, FString::Printf(TEXT("Take the ferry to %s"), *Across->Name) });
		}
	}
	if (const FShadowGodsVesselInfo* Flagship = ShadowGodsVessels::GetFlagship(Player->InventoryComponent, Items))
	{
		const FString Ship = ShadowGodsVessels::GetDisplayName(*Flagship);
		for (const FShadowGodsMooring& Mooring : GetMoorings())
		{
			if (Mooring.LandingID != Keeper->MooringID && Player->DiscoveredMoorings.Contains(Mooring.LandingID))
			{
				Options.Add({ Mooring.LandingID, false, FString::Printf(TEXT("Sail the %s to %s"), *Ship, *Mooring.Name) });
			}
		}
	}
	return Options;
}

void UShadowGodsVoyageSubsystem::HandleKeeperTalk(AShadowGodsNPCActor& Keeper, APawn& Traveller, TArray<FString>& OutLines)
{
	AShadowGodsPlayerState* Player = Traveller.GetPlayerState<AShadowGodsPlayerState>();
	const FShadowGodsMooring* Here = FindMooring(Keeper.MooringID);
	if (!Player || !Keeper.HasAuthority())
	{
		return;
	}
	Discover(Player, Keeper.MooringID);

	if (Here && ShadowGodsVessels::GetFlagship(Player->InventoryComponent, ShadowGodsVoyages::GetItems(this)))
	{
		if (AShadowGodsPlayerController* Controller = Cast<AShadowGodsPlayerController>(Traveller.GetController()))
		{
			Controller->ClientOpenVoyage(&Keeper);
		}
		return;
	}
	if (Keeper.NpcRole == EShadowGodsNpcRole::Ferry)
	{
		Travel(Traveller, Keeper.FerryDestinationID, Keeper.FerryArrivalYaw, TEXT("Ferry"), Keeper.FerryVoyageLine);
	}
	else if (Here)
	{
		OutLines.Add(FString::Printf(TEXT("No ferry calls at %s - it's for hulls of their own, and you've none. The shipbroker at Galeport's shipyard sells them, if you've the gold."), *Here->Name));
	}
}

bool UShadowGodsVoyageSubsystem::RequestVoyage(APawn* Traveller, AShadowGodsNPCActor* Keeper, FName DestinationID, bool bFerry)
{
	AShadowGodsPlayerState* Player = Traveller ? Traveller->GetPlayerState<AShadowGodsPlayerState>() : nullptr;
	if (!Player || !Keeper || !Keeper->HasAuthority() || FVector::Dist(Traveller->GetActorLocation(), Keeper->GetActorLocation()) > MaxKeeperDistance)
	{
		return false;
	}

	const UDataTable* Items = ShadowGodsVoyages::GetItems(this);
	const bool bOffered = GetOptions(Player, Keeper, Items).ContainsByPredicate([DestinationID, bFerry](const FShadowGodsVoyageOption& Option)
	{
		return Option.DestinationID == DestinationID && Option.bFerry == bFerry;
	});
	if (!bOffered)
	{
		return false;
	}
	if (bFerry)
	{
		return Travel(*Traveller, DestinationID, Keeper->FerryArrivalYaw, TEXT("Ferry"), Keeper->FerryVoyageLine);
	}

	const FShadowGodsVesselInfo* Flagship = ShadowGodsVessels::GetFlagship(Player->InventoryComponent, Items);
	const FShadowGodsMooring* Here = FindMooring(Keeper->MooringID);
	const FShadowGodsMooring* There = FindMooring(DestinationID);
	if (!Flagship || !Here || !There)
	{
		return false;
	}
	const FString Ship = Flagship->ShipName ? FString::Printf(TEXT("The %s"), Flagship->ShipName) : FString::Printf(TEXT("Your %s"), *ShadowGodsVessels::GetDisplayName(*Flagship));
	return Travel(*Traveller, DestinationID, There->ArrivalYaw, TEXT("Voyage"),
		FString::Printf(TEXT("%s casts off from %s, rides the wind round the Greyspire and moors at %s."), *Ship, *Here->Name, *There->Name));
}

void UShadowGodsVoyageSubsystem::Discover(AShadowGodsPlayerState* Player, FName LandingID)
{
	const FShadowGodsMooring* Mooring = FindMooring(LandingID);
	if (!Player || !Player->HasAuthority() || !Mooring || Player->DiscoveredMoorings.Contains(LandingID))
	{
		return;
	}
	Player->DiscoveredMoorings.Add(LandingID);
	if (ShadowGodsVessels::GetFlagship(Player->InventoryComponent, ShadowGodsVoyages::GetItems(this)))
	{
		ShadowGodsMessages::Send(Player, EShadowGodsMessageKind::System, TEXT("Voyage"), FString::Printf(TEXT("Charted %s: your ship can moor there now."), *Mooring->Name));
	}
}

bool UShadowGodsVoyageSubsystem::Travel(APawn& Traveller, FName LandingID, float ArrivalYaw, const FString& Speaker, const FString& Line)
{
	// The airship ride: the screen goes dark, and comes back up at the other mooring.
	const UShadowGodsSliceWorldSubsystem* Slice = GetWorld() ? GetWorld()->GetSubsystem<UShadowGodsSliceWorldSubsystem>() : nullptr;
	FVector Destination;
	if (!Slice || !Slice->GetPointOfInterest(LandingID, Destination))
	{
		return false;
	}
	const FRotator Facing(0.f, ArrivalYaw, 0.f);
	if (APlayerController* Controller = Cast<APlayerController>(Traveller.GetController()))
	{
		Controller->ClientSetCameraFade(true, FColor::Black, FVector2D(1.f, 0.f), 1.6f, false, false);
		Controller->ClientSetRotation(Facing);
	}
	Traveller.TeleportTo(Destination + FVector(0.f, 0.f, 20.f), Facing, false, true);
	AShadowGodsPlayerState* Player = Traveller.GetPlayerState<AShadowGodsPlayerState>();
	if (!Line.IsEmpty())
	{
		ShadowGodsMessages::Send(Player, EShadowGodsMessageKind::System, Speaker, Line);
	}
	Discover(Player, LandingID);
	return true;
}

void UShadowGodsVoyageSubsystem::TickDiscovery()
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	const UShadowGodsSliceWorldSubsystem* Slice = World ? World->GetSubsystem<UShadowGodsSliceWorldSubsystem>() : nullptr;
	if (!GameState || !Slice)
	{
		return;
	}
	for (APlayerState* Base : GameState->PlayerArray)
	{
		AShadowGodsPlayerState* Player = Cast<AShadowGodsPlayerState>(Base);
		const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}
		for (const FShadowGodsMooring& Mooring : GetMoorings())
		{
			FVector Landing;
			// In 3D: the Grand Pier's landing hangs over the Vale.
			if (!Player->DiscoveredMoorings.Contains(Mooring.LandingID) && Slice->GetPointOfInterest(Mooring.LandingID, Landing)
				&& FVector::Dist(Landing, Pawn->GetActorLocation()) < DiscoveryRadius)
			{
				Discover(Player, Mooring.LandingID);
			}
		}
	}
}
