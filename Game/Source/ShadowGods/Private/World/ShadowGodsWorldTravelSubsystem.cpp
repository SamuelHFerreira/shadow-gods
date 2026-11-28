#include "World/ShadowGodsWorldTravelSubsystem.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "ShadowGods.h"

void UShadowGodsWorldTravelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	const UShadowGodsDataSubsystem* Data = Collection.InitializeDependency<UShadowGodsDataSubsystem>();
	ContinentTable = Data ? Data->GetContinents() : nullptr;
	if (!ContinentTable)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("UShadowGodsWorldTravelSubsystem: DT_Continents is not available - check Content/Data/DT_Continents.csv."));
	}
}

const FST_ContinentDefinition* UShadowGodsWorldTravelSubsystem::FindContinent(FName ContinentID) const
{
	return ContinentTable ? ContinentTable->FindRow<FST_ContinentDefinition>(ContinentID, TEXT("FindContinent")) : nullptr;
}

TArray<FST_ContinentDefinition> UShadowGodsWorldTravelSubsystem::GetAllContinents() const
{
	TArray<FST_ContinentDefinition> Result;

	if (ContinentTable)
	{
		TArray<FST_ContinentDefinition*> Rows;
		ContinentTable->GetAllRows<FST_ContinentDefinition>(TEXT("GetAllContinents"), Rows);
		for (const FST_ContinentDefinition* Row : Rows)
		{
			if (Row)
			{
				Result.Add(*Row);
			}
		}
	}

	return Result;
}

bool UShadowGodsWorldTravelSubsystem::TravelToContinent(FName ContinentID)
{
	const FST_ContinentDefinition* Continent = FindContinent(ContinentID);
	if (!Continent || !Continent->bPlayable || Continent->LevelAsset.IsNull())
	{
		UE_LOG(LogShadowGods, Warning, TEXT("TravelToContinent: '%s' is not a playable continent yet."), *ContinentID.ToString());
		return false;
	}

	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World || !World->GetAuthGameMode())
	{
		return false;
	}

	World->ServerTravel(Continent->LevelAsset.ToSoftObjectPath().GetLongPackageName());
	return true;
}
