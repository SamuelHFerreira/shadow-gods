#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "ShadowGodsProgressionSubsystem.generated.h"

class UDataTable;
class AShadowGodsPlayerState;
class AShadowGodsCharacterBase;

/**
 * Server-authoritative lookup + validation for races/classes/talents/unlock-conditions, plus
 * experience and levelling. Tables come from UShadowGodsDataSubsystem (imported assets, or the
 * CSVs in Content/Data built at runtime).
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

	/** Why RequestPurchaseTalent would currently refuse TalentID (empty when it would succeed). Used by the talent UI. */
	FString GetPurchaseBlocker(const AShadowGodsPlayerState* PlayerState, FName TalentID) const;

	/** Server-only. Grants a talent without spending points (quest rewards). Still requires its unlock condition. */
	bool GrantTalentFree(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName TalentID);

	/**
	 * Server-only. Promotes the player to NewClassID if it is promoted from their current class
	 * (FST_ClassDefinition::PromotedFromClassID): keeps level, talents and kit, applies the new
	 * class's attribute bonus, grants its starting talents and items. Returns whether it happened.
	 */
	bool PromoteClass(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName NewClassID);

	/** Classes offered at character creation (those not reached by promotion), in table order. */
	TArray<FName> GetStartingClassIDs() const;

	/** Server-only. Adds experience (scaled by difficulty) and applies any level-ups: +1 talent point and stats per level. */
	void AddExperience(AShadowGodsPlayerState* PlayerState, int32 Amount);

	/** Cumulative experience needed to reach Level (Level 1 = 0; each level costs 100 more than the last, so level 20 needs 19,000). */
	static int32 GetExperienceForLevel(int32 Level);

	/** The level cap: the slice ends near 7, the four kingdoms take a player to about 18 (GDD/world-map.md). */
	static constexpr int32 MaxCharacterLevel = 20;

	/** Every talent row, in table order (for the talent UI). */
	TArray<FName> GetAllTalentIDs() const;

private:
	/** Grants the ability/passive effect and records it as unlocked. Callers are responsible for cost/prerequisite/unlock-condition checks. */
	void GrantTalent(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName TalentID);

	void ApplyLevelUpBonus(AShadowGodsCharacterBase* Pawn) const;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> RaceTable;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> ClassTable;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> TalentTable;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> UnlockConditionTable;
};
