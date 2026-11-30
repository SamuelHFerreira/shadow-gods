#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Net/ShadowGodsNPCActor.h"
#include "ShadowGodsRosterTypes.generated.h"

class AShadowGodsEnemyCharacterBase;

/**
 * Row of DT_Roster.csv (and of each continent's Continents/<Name>/Roster.csv part): one NPC that a
 * site spawns at one of its spots (IShadowGodsContinentSite::FindSpot). A row belongs to the site
 * that knows its SpotID. Valcrest's own NPCs stay in code.
 *
 * World variants: a row with RequiredWorldEvents shows only once every one of those world events
 * has happened, and a row with BlockedByWorldEvents hides once any of them has. Two rows for the
 * same QuestNpcID with opposite conditions make an NPC that changes with the world (e.g. "Nim
 * Without" against "Nim Hearth"). Variants key only on global world events (AShadowGodsGameState),
 * never on one player's quest state.
 */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FST_NpcSpawn : public FTableRowBase
{
	GENERATED_BODY()

	/** Matched by TalkToNpc quest objectives. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	FName QuestNpcID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	EShadowGodsNpcRole NpcRole = EShadowGodsNpcRole::Storyteller;

	/** UShadowGodsCharacterArtComponent archetype (e.g. Npc_Mayor); None picks one by role. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	FName ArtLook;

	/** The Control Plane NPC id for LLM-voiced lines (empty: authored lines only). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	FString ControlPlaneId;

	/** Where the NPC stands, facing the spot's forward direction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	FName SpotID;

	/** Vendors: the shop they keep (DT_Shop_Starting's ShopID). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	FName ShopID;

	/** Ferry masters and dockhands: the mooring (landing point of interest) they keep. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	FName MooringID;

	/** Ferry masters: the point of interest the ferry carries the player to. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	FName FerryDestinationID;

	/** Ferry masters: shown when the ferry sets off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	FString FerryVoyageLine;

	/** Shrines: the point of interest the player respawns at after resting here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	FName RespawnPointID;

	/** Spoken in rotation when there is no quest line and no LLM line. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster")
	TArray<FString> FallbackLines;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster|Variant")
	TArray<FName> RequiredWorldEvents;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster|Variant")
	TArray<FName> BlockedByWorldEvents;
};

/**
 * Row of DT_Encounters.csv (and of Continents/<Name>/Encounters.csv): one enemy that a site spawns
 * at Offset from one of its spots, tagged with EncounterID for KillEncounter quests. Variant
 * columns as for FST_NpcSpawn.
 */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FST_EncounterSpawn : public FTableRowBase
{
	GENERATED_BODY()

	/** KillEncounter quests count this group's deaths (None: a lone enemy no quest counts). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encounter")
	FName EncounterID;

	/** e.g. /Script/ShadowGods.ShadowGodsEnemy_Undead */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encounter")
	TSoftClassPtr<AShadowGodsEnemyCharacterBase> EnemyClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encounter")
	FName SpotID;

	/** In the spot's space (X along its forward direction); always written, e.g. (X=0,Y=0,Z=0). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encounter")
	FVector Offset = FVector::ZeroVector;

	/** Facing, relative to the spot's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encounter")
	float Yaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encounter|Variant")
	TArray<FName> RequiredWorldEvents;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Encounter|Variant")
	TArray<FName> BlockedByWorldEvents;
};

class IShadowGodsContinentSite;
class UDataTable;
class UWorld;

/** Spawns roster and encounter rows on the server (Private/World/ShadowGodsRosterSpawner.cpp). */
namespace ShadowGodsRoster
{
	/** Row's NPC on its spot; null if Site doesn't know the spot. A variant row gets its world variant. */
	SHADOWGODS_API AShadowGodsNPCActor* SpawnNpc(UWorld& World, const IShadowGodsContinentSite& Site, const FST_NpcSpawn& Row);
	/** Row's enemy at its offset from its spot; null if Site doesn't know the spot or the class is missing. */
	SHADOWGODS_API AShadowGodsEnemyCharacterBase* SpawnEnemy(UWorld& World, const IShadowGodsContinentSite& Site, const FST_EncounterSpawn& Row);
	/** Every row of the tables anchored on Site's spots (the tables hold every site's rows); returns how many spawned. */
	SHADOWGODS_API int32 SpawnSiteRows(UWorld& World, const IShadowGodsContinentSite& Site, const UDataTable* Roster, const UDataTable* Encounters);
}
