#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ShadowGodsContinentTypes.generated.h"

class UWorld;

/**
 * Row of DT_Continents.csv: the seven continents of Tera (GDD/world-map.md) and the Proving test
 * site. Only Continent_Valcrest has LevelAsset set and bPlayable=true this phase. The row order
 * is the order in which UShadowGodsDataSubsystem merges each continent's data parts, so it is
 * also the quests' play order after Valcrest's own rows.
 */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FST_ContinentDefinition : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Continent")
	FName ContinentID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Continent")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Continent")
	TSoftObjectPtr<UWorld> LevelAsset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Continent")
	bool bPlayable = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Continent")
	FText GDDSummary;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Continent")
	FVector2D TravelMapPosition = FVector2D::ZeroVector;

	/**
	 * Folder under Content/Data/Continents holding this continent's data parts (Quests.csv,
	 * Items.csv, ...), merged after the base tables; its gameplay tags live in
	 * Config/Tags/<DataFolder>.ini. None: no parts. Valcrest's own rows are the base tables, so its
	 * folder holds the world thread that leads from the slice to the other kingdoms.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Continent")
	FName DataFolder;

	/**
	 * Where the continent's site sits in the one shared world, in centimetres (UE axes: +X north,
	 * +Y east). Sites are built in local coordinates and placed at this origin. Zero for Valcrest
	 * and for continents that have no site.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Continent")
	FVector SiteOrigin = FVector::ZeroVector;

	/** Point of interest a player respawns at after arriving on the continent (its shrine). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Continent")
	FName DefaultRespawnID;
};

/**
 * Row of DT_Lanes.csv: one direction of a sky-lane between two continents' landings
 * (GDD/world-map.md, "Sky-lanes"). A lane flown both ways is two rows. Data only for now: the
 * voyage menu reads it once continents are playable (P0-E).
 */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FST_SkyLane : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lane")
	FName LaneID;

	/** The lane's name, e.g. "The Ash Road". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lane")
	FText DisplayName;

	/** Landing point of interest the lane leaves from (a mooring with a keeper). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lane")
	FName FromLandingID;

	/** Landing point of interest the lane arrives at. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lane")
	FName ToLandingID;

	/** The Sailors' Guild packet that flies the passage ("the Cinder Swift"); empty when bPassage is false. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lane")
	FText PacketName;

	/** Quest that opens the lane; None: open once both landings are charted. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lane")
	FName OpenedByQuestID;

	/** In-fiction voyage time, for the voyage card. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lane")
	float VoyageHours = 0.f;

	/**
	 * Smallest vessel class rank that may fly the lane in the player's own ship (Petrel 0, Tern 1,
	 * Kittiwake 2, Cormorant 3, Skua 4, Albatross 5). A rank above every class (99) means no ship
	 * qualifies by its class: only KeyItemID opens the lane.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lane")
	int32 MinVesselRank = 0;

	/** Carrying this item lets any own ship fly the lane, whatever its rank. None: no such item. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lane")
	FName KeyItemID;

	/** The Guild flies a passage on this lane (no ship needed) once OpenedByQuestID is complete. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lane")
	bool bPassage = false;

	/** The card shown under the voyage's fade ("The Ash Road. Twenty hours out of Galeport."). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lane")
	FText VoyageCard;
};
