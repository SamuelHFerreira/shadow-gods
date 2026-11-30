#include "World/ShadowGodsRosterTypes.h"
#include "World/ShadowGodsContinentSite.h"
#include "World/ShadowGodsSliceLayout.h"
#include "World/ShadowGodsVoyageSubsystem.h"
#include "World/ShadowGodsWorldVariantComponent.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Items/ShadowGodsVendorComponent.h"
#include "Net/ShadowGodsNPCActor.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "ShadowGods.h"

namespace ShadowGodsRosterPrivate
{
	/** Variant rows get a UShadowGodsWorldVariantComponent; rows with no conditions always show. */
	void AddVariant(AActor& Actor, const TArray<FName>& Required, const TArray<FName>& Blocked)
	{
		if (Required.Num() == 0 && Blocked.Num() == 0)
		{
			return;
		}
		UShadowGodsWorldVariantComponent* Variant = NewObject<UShadowGodsWorldVariantComponent>(&Actor, TEXT("WorldVariant"));
		Variant->RequiredWorldEvents = Required;
		Variant->BlockedByWorldEvents = Blocked;
		Actor.AddInstanceComponent(Variant);
		Variant->RegisterComponent();
	}
}

AShadowGodsNPCActor* ShadowGodsRoster::SpawnNpc(UWorld& World, const IShadowGodsContinentSite& Site, const FST_NpcSpawn& Row)
{
	FTransform Spot;
	if (!Site.FindSpot(Row.SpotID, Spot))
	{
		return nullptr;
	}
	Spot.SetScale3D(FVector::OneVector);
	AShadowGodsNPCActor* Npc = World.SpawnActorDeferred<AShadowGodsNPCActor>(AShadowGodsNPCActor::StaticClass(), Spot, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Npc)
	{
		return nullptr;
	}
	Npc->QuestNpcID = Row.QuestNpcID;
	Npc->DisplayName = Row.DisplayName;
	Npc->NpcRole = Row.NpcRole;
	Npc->ArtLook = Row.ArtLook;
	Npc->NpcControlPlaneId = Row.ControlPlaneId;
	Npc->FallbackLines = Row.FallbackLines;
	Npc->RespawnPointID = Row.RespawnPointID;
	Npc->MooringID = Row.MooringID;
	Npc->FerryDestinationID = Row.FerryDestinationID;
	Npc->FerryVoyageLine = Row.FerryVoyageLine;
	if (const FShadowGodsMooring* Arrival = UShadowGodsVoyageSubsystem::FindMooring(Row.FerryDestinationID))
	{
		Npc->FerryArrivalYaw = Arrival->ArrivalYaw;
	}
	Npc->BodyColor = Row.NpcRole == EShadowGodsNpcRole::Shrine ? ShadowGodsSliceLayout::ShrineColor : FLinearColor(0.16f, 0.22f, 0.42f);
	if (!Row.ShopID.IsNone())
	{
		Npc->GetVendor()->ShopID = Row.ShopID;
	}
	Npc->FinishSpawning(Spot);
	ShadowGodsRosterPrivate::AddVariant(*Npc, Row.RequiredWorldEvents, Row.BlockedByWorldEvents);
	return Npc;
}

AShadowGodsEnemyCharacterBase* ShadowGodsRoster::SpawnEnemy(UWorld& World, const IShadowGodsContinentSite& Site, const FST_EncounterSpawn& Row)
{
	FTransform Spot;
	if (!Site.FindSpot(Row.SpotID, Spot))
	{
		return nullptr;
	}
	UClass* Class = Row.EnemyClass.LoadSynchronous();
	if (!Class)
	{
		UE_LOG(LogShadowGods, Error, TEXT("Encounter %s on %s: no enemy class '%s'."), *Row.EncounterID.ToString(), *Site.GetContinentID().ToString(), *Row.EnemyClass.ToString());
		return nullptr;
	}
	const FTransform Transform((FRotator(0.f, Row.Yaw, 0.f).Quaternion() * Spot.GetRotation()).Rotator(), Spot.TransformPositionNoScale(Row.Offset));
	AShadowGodsEnemyCharacterBase* Enemy = World.SpawnActorDeferred<AShadowGodsEnemyCharacterBase>(Class, Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Enemy)
	{
		return nullptr;
	}
	Enemy->EncounterID = Row.EncounterID;
	Enemy->FinishSpawning(Transform);
	ShadowGodsRosterPrivate::AddVariant(*Enemy, Row.RequiredWorldEvents, Row.BlockedByWorldEvents);
	return Enemy;
}

int32 ShadowGodsRoster::SpawnSiteRows(UWorld& World, const IShadowGodsContinentSite& Site, const UDataTable* Roster, const UDataTable* Encounters)
{
	// A row belongs to the site that knows its spot; the others are skipped (the tables hold every site's rows).
	int32 Spawned = 0;
	if (Roster)
	{
		Roster->ForeachRow<FST_NpcSpawn>(TEXT("ShadowGodsRoster"), [&](const FName& RowName, const FST_NpcSpawn& Row)
		{
			FTransform Spot;
			if (Site.FindSpot(Row.SpotID, Spot))
			{
				Spawned += SpawnNpc(World, Site, Row) ? 1 : 0;
			}
		});
	}
	if (Encounters)
	{
		Encounters->ForeachRow<FST_EncounterSpawn>(TEXT("ShadowGodsEncounters"), [&](const FName& RowName, const FST_EncounterSpawn& Row)
		{
			FTransform Spot;
			if (Site.FindSpot(Row.SpotID, Spot))
			{
				Spawned += SpawnEnemy(World, Site, Row) ? 1 : 0;
			}
		});
	}
	return Spawned;
}

void IShadowGodsContinentSite::SpawnGameplay(FShadowGodsSiteContext& Context)
{
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(&Context.World);
	const int32 Spawned = ShadowGodsRoster::SpawnSiteRows(Context.World, *this, Data ? Data->GetRoster() : nullptr, Data ? Data->GetEncounters() : nullptr);
	UE_LOG(LogShadowGods, Log, TEXT("Site %s: %d NPCs and enemies from the roster and encounter tables."), *GetContinentID().ToString(), Spawned);
}
