#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayEffect.h"
#include "Abilities/GameplayAbility.h"
#include "ShadowGodsCoreTypes.generated.h"

/**
 * How a talent's UnlockConditionID (see FST_TalentDefinition) is evaluated. Kept intentionally
 * small for the vertical slice - see UShadowGodsProgressionSubsystem::EvaluateUnlockCondition.
 */
UENUM(BlueprintType)
enum class EShadowGodsUnlockConditionType : uint8
{
	None,
	QuestComplete,
	WorldEventComplete,
	VendorPurchase,
	LevelReached,
	ItemPossessed
};

/**
 * Fixed local-input slots a granted ability can be bound to. LightAttack/Block/Dodge are the
 * combat-critical bindings every fully-playable class should populate; Ability1-4 are a generic
 * pool for everything else, assigned in acquisition order by UShadowGodsProgressionSubsystem.
 * Dodge itself is granted directly by AShadowGodsCharacterBase at spawn, not via a talent.
 */
UENUM(BlueprintType)
enum class EShadowGodsAbilityInputID : uint8
{
	None,
	LightAttack,
	Block,
	Dodge,
	Ability1,
	Ability2,
	Ability3,
	Ability4,
	/** Drink a healing potion (UGA_DrinkPotion, granted to every player). */
	UseItem,
	/** Drink a stamina tonic (UGA_DrinkTonic, granted to every player). */
	UseTonic,
	/** Sprint while held (UGA_Sprint, granted to every player; the Dodge key held down). */
	Sprint,
	/** Use the consumable selected in the consumable slot (UGA_UseConsumable, granted to every player). */
	UseConsumable
};

/** Row of DT_UnlockConditions.csv. Referenced by FST_TalentDefinition::UnlockConditionID. */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FST_UnlockCondition : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unlock")
	FName UnlockConditionID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unlock")
	EShadowGodsUnlockConditionType Type = EShadowGodsUnlockConditionType::None;

	/** Meaning depends on Type: a quest tag, a world-event tag, or a vendor ID. Unused for LevelReached. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unlock")
	FName TargetID;

	/** Only used when Type == LevelReached. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unlock")
	int32 RequiredLevel = 0;

	/** Shown in the talent-tree UI while locked, e.g. "Requires: complete the beast hunt". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unlock")
	FText UnlockHintText;
};

/** Row of DT_Races.csv. See GDD/data-dictionary.md for the 4 starting races. */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FST_RaceDefinition : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Race")
	FName RaceID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Race")
	FText DisplayName;

	/** Infinite-duration GE applying this race's stat modifiers (e.g. dwarf +Poise/-MoveSpeed). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Race")
	TSubclassOf<UGameplayEffect> StatModifierEffect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Race")
	float CapsuleScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Race")
	float BaseMoveSpeedMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Race")
	TArray<FName> InnateTalentIDs;
};

/** Row of DT_Classes.csv. See GDD/data-dictionary.md for the 4 starting classes. */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FST_ClassDefinition : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Class")
	FName ClassID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Class")
	FText DisplayName;

	/** Instant GE applied once at spawn to set base attributes for this class. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Class")
	TSubclassOf<UGameplayEffect> StartingAttributesEffect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Class")
	TArray<FName> StartingTalentIDs;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Class")
	TArray<FName> AvailableTalentTreeIDs;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Class")
	TArray<FName> StartingItemIDs;

	/**
	 * Set for a class reached by promotion rather than chosen at character creation (Class_Captain
	 * is promoted from Class_Sailor by a quest's RewardClassID). On promotion the player keeps their
	 * level, talents and kit; StartingAttributesEffect is then applied on top (so for a promoted
	 * class it should add to the stats, not override them), StartingTalentIDs are granted and
	 * StartingItemIDs added to the inventory.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Class")
	FName PromotedFromClassID;
};

/**
 * Row of DT_Talents.csv (all class trees plus the shared Tree_ShadowPath). Tier mirrors the source tabletop system's levels 01-05.
 * A talent with UnlockConditionID == NAME_None is purchasable as soon as its Tier/prerequisites
 * are met; otherwise UShadowGodsProgressionSubsystem::EvaluateUnlockCondition must also pass.
 * GrantedAbilityClass/GrantedPassiveEffect may both be left unset for data-only "on the tree but
 * not yet mechanically implemented" talents (see GDD/classes-and-talents.md).
 */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FST_TalentDefinition : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Talent")
	FName TalentID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Talent")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Talent")
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Talent")
	FName TalentTreeID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Talent")
	int32 Tier = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Talent")
	int32 PointCost = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Talent")
	TArray<FName> PrerequisiteTalentIDs;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Talent")
	TSubclassOf<UGameplayAbility> GrantedAbilityClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Talent")
	TSubclassOf<UGameplayEffect> GrantedPassiveEffect;

	/** FName(NAME_None) means unlocked by default once Tier/prerequisites are satisfied. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Talent")
	FName UnlockConditionID;

	/** None = auto-assigned to the next free Ability1-4 slot when granted. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Talent")
	EShadowGodsAbilityInputID DefaultInputID = EShadowGodsAbilityInputID::None;
};
