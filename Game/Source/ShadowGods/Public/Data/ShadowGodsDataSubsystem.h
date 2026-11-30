#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ShadowGodsDataSubsystem.generated.h"

class UDataTable;

/**
 * Owns every gameplay DataTable. Each table is loaded from its imported asset
 * (/Game/Data/<Name>.<Name>) when one exists, and otherwise built at runtime from
 * Content/Data/<Name>.csv - so the CSVs are the single source of truth and the game runs
 * straight from a fresh clone, with no editor import step. Importing the CSVs as assets (see
 * Game/Docs/data-import-guide.md) still works and takes precedence.
 *
 * Tables with parts (GetPartName) then merge each continent's part,
 * Content/Data/Continents/<DataFolder>/<Part>.csv, in DT_Continents row order: Valcrest's rows
 * first, then the world thread, Ashveil, Tidemarch, Thistlewind, the Sunwound and the Proving
 * site. A row name that is already in the table is a problem, and the first definition stays.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsDataSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	static UShadowGodsDataSubsystem* Get(const UObject* WorldContextObject);

	/**
	 * Loads one table, with its continents' parts merged, without a game instance (automation
	 * tests, editor tooling). Outer owns the transient table when it has to be built from CSV.
	 * OutProblems receives CSV import and merge problems.
	 */
	static UDataTable* LoadTable(UObject* Outer, const TCHAR* TableName, UScriptStruct* RowStruct, TArray<FString>* OutProblems = nullptr);

	/** The part file name a table merges from each continent's data folder ("Quests" for DT_Quests), or nullptr when it has none. */
	static const TCHAR* GetPartName(const TCHAR* TableName);

	/** DT_Continents.DataFolder of every row that has one, in row order. */
	static TArray<FName> GetDataFolders(TArray<FString>* OutProblems = nullptr, bool bLiveOnly = false);

	/** Content/Data/Continents/<DataFolder>/<PartName>.csv for every data folder, in DT_Continents row order (existing or not). */
	static TArray<FString> GetPartFiles(const TCHAR* PartName, TArray<FString>* OutProblems = nullptr, bool bLiveOnly = true);

	/**
	 * Adds the rows of one part - CSV text with Table's columns, read from SourceName - to Table,
	 * after its existing rows. A row name Table already has is reported in OutProblems and keeps
	 * its first definition. Returns the number of rows added.
	 */
	static int32 MergePart(UDataTable* Table, const FString& CsvText, const FString& SourceName, TArray<FString>& OutProblems);

	UDataTable* GetRaces() const { return Races; }
	UDataTable* GetClasses() const { return Classes; }
	UDataTable* GetTalents() const { return Talents; }
	UDataTable* GetUnlockConditions() const { return UnlockConditions; }
	UDataTable* GetItems() const { return Items; }
	UDataTable* GetShops() const { return Shops; }
	UDataTable* GetContinents() const { return Continents; }
	UDataTable* GetLanes() const { return Lanes; }
	UDataTable* GetQuests() const { return Quests; }
	/** The sites' NPCs and enemies (World/ShadowGodsRosterTypes.h). */
	UDataTable* GetRoster() const { return Roster; }
	UDataTable* GetEncounters() const { return Encounters; }

private:
	UPROPERTY(Transient) TObjectPtr<UDataTable> Races;
	UPROPERTY(Transient) TObjectPtr<UDataTable> Classes;
	UPROPERTY(Transient) TObjectPtr<UDataTable> Talents;
	UPROPERTY(Transient) TObjectPtr<UDataTable> UnlockConditions;
	UPROPERTY(Transient) TObjectPtr<UDataTable> Items;
	UPROPERTY(Transient) TObjectPtr<UDataTable> Shops;
	UPROPERTY(Transient) TObjectPtr<UDataTable> Continents;
	UPROPERTY(Transient) TObjectPtr<UDataTable> Lanes;
	UPROPERTY(Transient) TObjectPtr<UDataTable> Quests;
	UPROPERTY(Transient) TObjectPtr<UDataTable> Roster;
	UPROPERTY(Transient) TObjectPtr<UDataTable> Encounters;
};
