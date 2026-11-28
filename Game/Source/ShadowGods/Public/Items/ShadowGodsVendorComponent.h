#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ShadowGodsVendorComponent.generated.h"

class UDataTable;
class AShadowGodsPlayerState;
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
	 * Server-only. Validates stock + currency, then debits currency and grants the item.
	 * NOTE: StockCount is read from the static DataTable and is NOT decremented persistently
	 * this phase (DataTables aren't mutable runtime state) - finite-stock rows behave as if
	 * always in stock. Fine for the vertical slice; flagged here rather than silently assumed.
	 */
	UFUNCTION(BlueprintCallable, Category = "ShadowGods|Shop")
	bool ServerRequestPurchaseItem(AShadowGodsPlayerState* Buyer, FName ItemID, int32 Quantity);

	/** Every row this vendor sells, in table order (works on clients too, for the shop UI). */
	TArray<const FST_ShopEntry*> GetStock() const;

protected:
	virtual void BeginPlay() override;

private:
	const FST_ShopEntry* FindShopEntry(FName ItemID) const;
	UDataTable* GetShopTable() const;
};
