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
 */
UCLASS()
class SHADOWGODS_API UShadowGodsDataSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	static UShadowGodsDataSubsystem* Get(const UObject* WorldContextObject);

	/**
	 * Loads one table without a game instance (automation tests, editor tooling). Outer owns the
	 * transient table when it has to be built from CSV. OutProblems receives CSV import problems.
	 */
	static UDataTable* LoadTable(UObject* Outer, const TCHAR* TableName, UScriptStruct* RowStruct, TArray<FString>* OutProblems = nullptr);

	UDataTable* GetRaces() const { return Races; }
	UDataTable* GetClasses() const { return Classes; }
	UDataTable* GetTalents() const { return Talents; }
	UDataTable* GetUnlockConditions() const { return UnlockConditions; }
	UDataTable* GetItems() const { return Items; }
	UDataTable* GetShops() const { return Shops; }
	UDataTable* GetContinents() const { return Continents; }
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
	UPROPERTY(Transient) TObjectPtr<UDataTable> Quests;
	UPROPERTY(Transient) TObjectPtr<UDataTable> Roster;
	UPROPERTY(Transient) TObjectPtr<UDataTable> Encounters;
};
