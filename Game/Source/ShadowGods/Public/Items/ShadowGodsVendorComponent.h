#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ShadowGodsVendorComponent.generated.h"

class UDataTable;
class AShadowGodsPlayerState;
class AShadowGodsGameState;
struct FST_ItemDefinition;
struct FST_ShopEntry;

/** Placed on shop-NPC actors. ShopID selects which rows of DT_Shop_Starting.csv this vendor sells. */
UCLASS(ClassGroup = (ShadowGods), meta = (BlueprintSpawnableComponent))
class SHADOWGODS_API UShadowGodsVendorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShadowGodsVendorComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|Shop")
	FName ShopID;

	/**
	 * Server-only. Validates stock, the item's class restriction, a vessel already owned (one of
	 * each) and currency, then debits currency and grants the item.
	 * NOTE: StockCount is read from the static DataTable and is NOT decremented persistently
	 * this phase (DataTables aren't mutable runtime state) - finite-stock rows behave as if
	 * always in stock. Fine for the vertical slice; flagged here rather than silently assumed.
	 */
	UFUNCTION(BlueprintCallable, Category = "ShadowGods|Shop")
	bool ServerRequestPurchaseItem(AShadowGodsPlayerState* Buyer, FName ItemID, int32 Quantity);

	/** Why Buyer can't buy Quantity of ItemID here ("Only a Captain may buy..."), or empty when they can. Works on clients too. */
	FString GetPurchaseBlocker(const AShadowGodsPlayerState* Buyer, FName ItemID, int32 Quantity = 1) const;

	/** What one of this row's item costs Buyer: the list price, less the Captain's discount on ships. The shop's list and the purchase both use it. */
	int32 GetPrice(const FST_ShopEntry& Entry, const AShadowGodsPlayerState* Buyer) const;

	/**
	 * Every row this vendor sells now, in table order (works on clients too, for the shop UI). A row
	 * with a RequiredWorldEvent is sold only while that world event is set.
	 */
	TArray<const FST_ShopEntry*> GetStock() const;

	/** True if Entry is on sale in the world GameState describes (its RequiredWorldEvent, if any, is set). */
	static bool IsOffered(const FST_ShopEntry& Entry, const AShadowGodsGameState* GameState);

protected:
	virtual void BeginPlay() override;

private:
	const FST_ShopEntry* FindShopEntry(FName ItemID) const;
	const FST_ItemDefinition* FindItem(FName ItemID) const;
	UDataTable* GetShopTable() const;
};
