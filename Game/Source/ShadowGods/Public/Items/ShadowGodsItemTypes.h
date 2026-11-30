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
};
