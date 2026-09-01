#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "ShadowGodsProgressionSubsystem.generated.h"

class UDataTable;
class AShadowGodsPlayerState;
class AShadowGodsCharacterBase;

/**
 * Server-authoritative lookup + validation for races/classes/talents/unlock-conditions. Loads its
 * DataTables from well-known Content paths (see Initialize) rather than EditDefaultsOnly
 * properties, since GameInstanceSubsystem classes aren't swappable via Project Settings the way
 * GameModeClass is. Import Game/Content/Data/*.csv into exactly those paths/names - see
 * Game/Docs/data-import-guide.md.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsProgressionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	const FST_RaceDefinition* FindRace(FName RaceID) const;
	const FST_ClassDefinition* FindClass(FName ClassID) const;
	const FST_TalentDefinition* FindTalent(FName TalentID) const;
	const FST_UnlockCondition* FindUnlockCondition(FName UnlockConditionID) const;

	/** Server-only. Sets RaceID/ClassID on PlayerState, applies their GameplayEffects to Pawn, grants innate/starting talents and the starting item kit. */
	void InitializeCharacter(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName RaceID, FName ClassID);

	/** Server-only. Validates cost/prerequisites/unlock condition, then grants the talent. Returns whether it succeeded. */
	bool RequestPurchaseTalent(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName TalentID);

	/** Server-only. True if UnlockConditionID is NAME_None, or its condition currently evaluates true for PlayerState. */
	bool EvaluateUnlockCondition(const AShadowGodsPlayerState* PlayerState, FName UnlockConditionID) const;

private:
	/** Grants the ability/passive effect and records it as unlocked. Callers are responsible for cost/prerequisite/unlock-condition checks. */
	void GrantTalent(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName TalentID);

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> RaceTable;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> ClassTable;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> TalentTable;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> UnlockConditionTable;
};
