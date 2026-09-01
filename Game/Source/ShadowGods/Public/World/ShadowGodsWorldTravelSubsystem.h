#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "World/ShadowGodsContinentTypes.h"
#include "ShadowGodsWorldTravelSubsystem.generated.h"

class UDataTable;

/** Loads DT_Continents.csv (see GDD/data-dictionary.md) and drives ServerTravel to the one playable continent this phase. */
UCLASS()
class SHADOWGODS_API UShadowGodsWorldTravelSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	const FST_ContinentDefinition* FindContinent(FName ContinentID) const;

	UFUNCTION(BlueprintCallable, Category = "ShadowGods|World")
	TArray<FST_ContinentDefinition> GetAllContinents() const;

	/** Server-only. Returns false (and logs) if ContinentID is unknown or not yet playable. */
	bool TravelToContinent(FName ContinentID);

private:
	UPROPERTY(Transient)
	TObjectPtr<UDataTable> ContinentTable;
};
