#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ShadowGodsContinentTypes.generated.h"

class UWorld;

/**
 * Row of DT_Continents.csv. Only Continent_Valcrest has LevelAsset set and bPlayable=true this
 * phase; the other 4 continents of Tera exist as data + GDD text only (see
 * GDD/continents/continent-0{2,3,4,5}-*.md) and show as "coming soon" on the travel map.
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
};
