#include "Data/ShadowGodsDataSubsystem.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "Items/ShadowGodsItemTypes.h"
#include "World/ShadowGodsContinentTypes.h"
#include "Quests/ShadowGodsQuestTypes.h"
#include "World/ShadowGodsRosterTypes.h"
#include "Engine/DataTable.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ShadowGods.h"

void UShadowGodsDataSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Races = LoadTable(this, TEXT("DT_Races"), FST_RaceDefinition::StaticStruct());
	Classes = LoadTable(this, TEXT("DT_Classes"), FST_ClassDefinition::StaticStruct());
	Talents = LoadTable(this, TEXT("DT_Talents"), FST_TalentDefinition::StaticStruct());
	UnlockConditions = LoadTable(this, TEXT("DT_UnlockConditions"), FST_UnlockCondition::StaticStruct());
	Items = LoadTable(this, TEXT("DT_Items"), FST_ItemDefinition::StaticStruct());
	Shops = LoadTable(this, TEXT("DT_Shop_Starting"), FST_ShopEntry::StaticStruct());
	Continents = LoadTable(this, TEXT("DT_Continents"), FST_ContinentDefinition::StaticStruct());
	Quests = LoadTable(this, TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct());
	Roster = LoadTable(this, TEXT("DT_Roster"), FST_NpcSpawn::StaticStruct());
	Encounters = LoadTable(this, TEXT("DT_Encounters"), FST_EncounterSpawn::StaticStruct());
}

UShadowGodsDataSubsystem* UShadowGodsDataSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UShadowGodsDataSubsystem>() : nullptr;
}

UDataTable* UShadowGodsDataSubsystem::LoadTable(UObject* Outer, const TCHAR* TableName, UScriptStruct* RowStruct, TArray<FString>* OutProblems)
{
	// An imported asset wins, so designers can still edit tables in the DataTable editor.
	const FString PackagePath = FString::Printf(TEXT("/Game/Data/%s"), TableName);
	if (FPackageName::DoesPackageExist(PackagePath))
	{
		const FString ObjectPath = FString::Printf(TEXT("%s.%s"), *PackagePath, TableName);
		if (UDataTable* Asset = LoadObject<UDataTable>(nullptr, *ObjectPath))
		{
			return Asset;
		}
	}

	const FString CsvPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data"), FString(TableName) + TEXT(".csv"));
	FString CsvText;
	if (!FFileHelper::LoadFileToString(CsvText, *CsvPath))
	{
		UE_LOG(LogShadowGods, Error, TEXT("DataTable '%s': no imported asset and no CSV at '%s'."), TableName, *CsvPath);
		return nullptr;
	}

	UDataTable* Table = NewObject<UDataTable>(Outer ? Outer : GetTransientPackage(), MakeUniqueObjectName(Outer ? Outer : GetTransientPackage(), UDataTable::StaticClass(), FName(TableName)), RF_Transient);
	Table->RowStruct = RowStruct;

	const TArray<FString> Problems = Table->CreateTableFromCSVString(CsvText);
	for (const FString& Problem : Problems)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("DataTable '%s' CSV import: %s"), TableName, *Problem);
	}
	if (OutProblems)
	{
		OutProblems->Append(Problems);
	}

	UE_LOG(LogShadowGods, Log, TEXT("DataTable '%s' built from CSV (%d rows)."), TableName, Table->GetRowMap().Num());
	return Table;
}
