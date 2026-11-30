#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayEffect.h"
#include "Abilities/GameplayAbility.h"
#include "ShadowGodsItemTypes.generated.h"

class UStaticMesh;

UENUM(BlueprintType)
enum class EShadowGodsItemType : uint8
{
	Weapon,
	Armor,
	Consumable,
	Material,
	QuestItem,
	/** An airship of one's own (see ShadowGodsVessels.h): bought at Galeport's shipyard, never equipped. */
	Vessel
};

/**
 * What using a consumable from the consumable slot does (UGA_UseConsumable, ShadowGodsItemEffects).
 * The healing potion and the stamina tonic keep their own keys and abilities (None here).
 */
UENUM(BlueprintType)
enum class EShadowGodsUseEffect : uint8
{
	/** Not usable from the consumable slot. */
	None,
	/** Restores health at once: UseStats "Health=<fraction of MaxHealth>"; empty = the difficulty's potion strength. */
	Heal,
	/** Restores vitals at once by fractions of their maximum: UseStats keys Health, Stamina, Mana, Poise. */
	Restore,
	/** Flat stat bonuses, written like EquipStats, for UseDurationSeconds (UGE_Consumable_Buff). */
	Buff,
	/** UseStats "Health=<fraction of MaxHealth>" restored evenly, once a second, over UseDurationSeconds (UGE_HealOverTime). */
	HealOverTime
};

/** Where an item is worn. One item per slot is equipped: the most valuable usable one owned. */
UENUM(BlueprintType)
enum class EShadowGodsEquipSlot : uint8
{
	None,
	MainHand,
	OffHand,
	Body,
	Accessory
};

/** Row of DT_Items.csv. */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FST_ItemDefinition : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FName ItemID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	EShadowGodsItemType ItemType = EShadowGodsItemType::Weapon;

	/** None for consumables, materials and quest items. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	EShadowGodsEquipSlot EquipSlot = EShadowGodsEquipSlot::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	TSoftObjectPtr<UStaticMesh> WorldMesh;

	/** Applied while equipped (an infinite-duration effect); removed on unequip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	TSubclassOf<UGameplayEffect> EquipEffect;

	/** Granted while equipped (e.g. a weapon-specific attack), removed on unequip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	TSubclassOf<UGameplayAbility> GrantedAbilityOnEquip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 BaseValue = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 RequiredLevel = 1;

	/** Empty = usable by any class. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	TArray<FName> RestrictedToClassIDs;

	/** Empty = usable by any race. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	TArray<FName> RestrictedToRaceIDs;

	/**
	 * Stat bonuses while equipped, applied through the one generic effect UGE_Item_Stats:
	 * "Stat=Value;Stat=Value" with stats named as in UShadowGodsCoreAttributeSet (MaxHealth,
	 * MaxStamina, MaxPoise, MaxMana, AttackPower, Defense, MoveSpeedMultiplier), e.g.
	 * "AttackPower=6;Defense=1". New gear uses this instead of a native EquipEffect class; an item
	 * with both gets both.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FString EquipStats;

	/** What using this consumable from the consumable slot does; None for everything else. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Use")
	EShadowGodsUseEffect UseEffect = EShadowGodsUseEffect::None;

	/**
	 * The use's numbers. Heal, Restore and HealOverTime: fractions of the maximum ("Health=0.3",
	 * "Mana=0.4;Stamina=1"). Buff: flat bonuses written like EquipStats ("MaxPoise=20;Defense=-2").
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Use")
	FString UseStats;

	/** Buff and HealOverTime: how long the effect lasts, in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Use")
	float UseDurationSeconds = 0.f;
};

namespace ShadowGodsItems
{
	/** An item's name for players: a vessel's catalogue name, else its DisplayName, else its ID. */
	SHADOWGODS_API FString GetDisplayName(const UObject* WorldContextObject, FName ItemID);
}

/** Row of DT_Shop_Starting.csv (and future shop tables sharing the same schema). */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FST_ShopEntry : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shop")
	FName ShopID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shop")
	FName ItemID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shop")
	int32 Price = 0;

	/** -1 = infinite stock. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shop")
	int32 StockCount = -1;

	/**
	 * Sold only while this world event is set (a gameplay tag in AShadowGodsGameState::
	 * WorldStateTags, e.g. Event_GaleportBeaconLit). None = always sold.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shop")
	FName RequiredWorldEvent;
};
