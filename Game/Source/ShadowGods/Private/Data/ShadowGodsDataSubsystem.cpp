#include "Data/ShadowGodsDataSubsystem.h"
#include "World/ShadowGodsContinentSite.h"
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
#include "Serialization/Csv/CsvParser.h"
#include "ShadowGods.h"

namespace ShadowGodsData
{
	/** Tables that merge a part from each continent's data folder, and the part's file name. */
	struct FPartTable
	{
		const TCHAR* TableName;
		const TCHAR* PartName;
	};
	static const FPartTable PartTables[] = {
		{ TEXT("DT_Quests"), TEXT("Quests") },
		{ TEXT("DT_Items"), TEXT("Items") },
		{ TEXT("DT_Shop_Starting"), TEXT("Shops") },
		{ TEXT("DT_Talents"), TEXT("Talents") },
		{ TEXT("DT_Classes"), TEXT("Classes") },
		{ TEXT("DT_UnlockConditions"), TEXT("UnlockConditions") },
	};

	FString GetDataDir()
	{
		return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data"));
	}

	/** A skeleton part (a header and no rows) adds nothing, so its header is not checked either. */
	bool HasDataRows(const FString& CsvText)
	{
		const FCsvParser Parser(CsvText);
		const FCsvParser::FRows& Rows = Parser.GetRows();
		for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
		{
			if (Rows[RowIndex].Num() > 0 && FCString::Strlen(Rows[RowIndex][0]) > 0)
			{
				return true;
			}
		}
		return false;
	}

	void Report(const TCHAR* TableName, const FString& Problem, TArray<FString>* OutProblems)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("DataTable '%s': %s"), TableName, *Problem);
		if (OutProblems)
		{
			OutProblems->Add(Problem);
		}
	}
}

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
	Lanes = LoadTable(this, TEXT("DT_Lanes"), FST_SkyLane::StaticStruct());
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

const TCHAR* UShadowGodsDataSubsystem::GetPartName(const TCHAR* TableName)
{
	for (const ShadowGodsData::FPartTable& Entry : ShadowGodsData::PartTables)
	{
		if (FCString::Stricmp(Entry.TableName, TableName) == 0)
		{
			return Entry.PartName;
		}
	}
	return nullptr;
}

TArray<FName> UShadowGodsDataSubsystem::GetDataFolders(TArray<FString>* OutProblems, bool bLiveOnly)
{
	TArray<FName> Folders;
	const UDataTable* ContinentTable = LoadTable(GetTransientPackage(), TEXT("DT_Continents"), FST_ContinentDefinition::StaticStruct(), OutProblems);
	if (!ContinentTable)
	{
		return Folders;
	}
	for (const TPair<FName, uint8*>& Row : ContinentTable->GetRowMap())
	{
		const FST_ContinentDefinition& Continent = *reinterpret_cast<const FST_ContinentDefinition*>(Row.Value);
		// A continent's content goes live with its site: until a site builder is registered for it
		// (FShadowGodsSiteRegistrar), its parts reference spots, points of interest, looks and enemy
		// classes nothing builds yet. Game/Tools/validate_data.py still checks every folder.
		if (!Continent.DataFolder.IsNone() && (!bLiveOnly || FShadowGodsSiteRegistrar::FindPrototype(Continent.ContinentID)))
		{
			Folders.Add(Continent.DataFolder);
		}
	}
	return Folders;
}

TArray<FString> UShadowGodsDataSubsystem::GetPartFiles(const TCHAR* PartName, TArray<FString>* OutProblems, bool bLiveOnly)
{
	TArray<FString> Files;
	for (const FName& Folder : GetDataFolders(OutProblems, bLiveOnly))
	{
		Files.Add(FPaths::Combine(ShadowGodsData::GetDataDir(), TEXT("Continents"), Folder.ToString(), FString(PartName) + TEXT(".csv")));
	}
	return Files;
}

int32 UShadowGodsDataSubsystem::MergePart(UDataTable* Table, const FString& CsvText, const FString& SourceName, TArray<FString>& OutProblems)
{
	if (!Table || !Table->RowStruct || !ShadowGodsData::HasDataRows(CsvText))
	{
		return 0;
	}

	UDataTable* Part = NewObject<UDataTable>(GetTransientPackage(), NAME_None, RF_Transient);
	Part->RowStruct = Table->RowStruct;
	for (const FString& Problem : Part->CreateTableFromCSVString(CsvText))
	{
		OutProblems.Add(FString::Printf(TEXT("%s: %s"), *SourceName, *Problem));
	}

	int32 Added = 0;
	for (const TPair<FName, uint8*>& Row : Part->GetRowMap())
	{
		if (Table->GetRowMap().Contains(Row.Key))
		{
			OutProblems.Add(FString::Printf(TEXT("%s: duplicate row name '%s' (already defined before this part); the first definition is kept."), *SourceName, *Row.Key.ToString()));
			continue;
		}
		Table->AddRow(Row.Key, Row.Value, Part->RowStruct);
		++Added;
	}
	return Added;
}

UDataTable* UShadowGodsDataSubsystem::LoadTable(UObject* Outer, const TCHAR* TableName, UScriptStruct* RowStruct, TArray<FString>* OutProblems)
{
	UObject* TableOuter = Outer ? Outer : GetTransientPackage();
	UDataTable* Table = nullptr;

	// An imported asset wins, so designers can still edit tables in the DataTable editor.
	const FString PackagePath = FString::Printf(TEXT("/Game/Data/%s"), TableName);
	if (FPackageName::DoesPackageExist(PackagePath))
	{
		const FString ObjectPath = FString::Printf(TEXT("%s.%s"), *PackagePath, TableName);
		Table = LoadObject<UDataTable>(nullptr, *ObjectPath);
	}

	if (!Table)
	{
		const FString CsvPath = FPaths::Combine(ShadowGodsData::GetDataDir(), FString(TableName) + TEXT(".csv"));
		FString CsvText;
		if (!FFileHelper::LoadFileToString(CsvText, *CsvPath))
		{
			UE_LOG(LogShadowGods, Error, TEXT("DataTable '%s': no imported asset and no CSV at '%s'."), TableName, *CsvPath);
			return nullptr;
		}

		Table = NewObject<UDataTable>(TableOuter, MakeUniqueObjectName(TableOuter, UDataTable::StaticClass(), FName(TableName)), RF_Transient);
		Table->RowStruct = RowStruct;
		for (const FString& Problem : Table->CreateTableFromCSVString(CsvText))
		{
			ShadowGodsData::Report(TableName, FString::Printf(TEXT("CSV import: %s"), *Problem), OutProblems);
		}
	}

	// Each continent's part, in DT_Continents order.
	const TCHAR* PartName = GetPartName(TableName);
	int32 PartRows = 0;
	int32 PartsMerged = 0;
	if (PartName)
	{
		TArray<FString> FolderProblems;
		for (const FString& PartPath : GetPartFiles(PartName, &FolderProblems))
		{
			FString PartText;
			if (!FPaths::FileExists(PartPath) || !FFileHelper::LoadFileToString(PartText, *PartPath) || !ShadowGodsData::HasDataRows(PartText))
			{
				continue;
			}
			if (!Table->HasAnyFlags(RF_Transient))
			{
				// Never add rows to an imported asset: merge into a transient copy of it.
				UDataTable* Copy = NewObject<UDataTable>(TableOuter, MakeUniqueObjectName(TableOuter, UDataTable::StaticClass(), FName(TableName)), RF_Transient);
				Copy->RowStruct = Table->RowStruct;
				for (const TPair<FName, uint8*>& Row : Table->GetRowMap())
				{
					Copy->AddRow(Row.Key, Row.Value, Table->RowStruct);
				}
				Table = Copy;
			}

			FString SourceName = PartPath;
			FPaths::MakePathRelativeTo(SourceName, *(ShadowGodsData::GetDataDir() + TEXT("/")));
			TArray<FString> PartProblems;
			PartRows += MergePart(Table, PartText, SourceName, PartProblems);
			++PartsMerged;
			for (const FString& Problem : PartProblems)
			{
				ShadowGodsData::Report(TableName, Problem, OutProblems);
			}
		}
	}

	UE_LOG(LogShadowGods, Log, TEXT("DataTable '%s' loaded (%d rows, %d of them from %d continent part(s))."), TableName, Table->GetRowMap().Num(), PartRows, PartsMerged);
	return Table;
}
