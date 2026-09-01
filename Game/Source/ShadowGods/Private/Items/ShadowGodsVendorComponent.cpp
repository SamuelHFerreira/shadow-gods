#include "Items/ShadowGodsVendorComponent.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Engine/DataTable.h"
#include "ShadowGods.h"

UShadowGodsVendorComponent::UShadowGodsVendorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UShadowGodsVendorComponent::BeginPlay()
{
	Super::BeginPlay();

	ShopTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Shop_Starting.DT_Shop_Starting"));
	if (!ShopTable)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("UShadowGodsVendorComponent: failed to load DT_Shop_Starting from /Game/Data/ - import Game/Content/Data/DT_Shop_Starting.csv first (see Game/Docs/data-import-guide.md)."));
	}
}

const FST_ShopEntry* UShadowGodsVendorComponent::FindShopEntry(FName ItemID) const
{
	if (!ShopTable)
	{
		return nullptr;
	}

	TArray<FST_ShopEntry*> Rows;
	ShopTable->GetAllRows<FST_ShopEntry>(TEXT("FindShopEntry"), Rows);
	for (const FST_ShopEntry* Row : Rows)
	{
		if (Row && Row->ShopID == ShopID && Row->ItemID == ItemID)
		{
			return Row;
		}
	}
	return nullptr;
}

bool UShadowGodsVendorComponent::ServerRequestPurchaseItem(AShadowGodsPlayerState* Buyer, FName ItemID, int32 Quantity)
{
	if (!Buyer || !Buyer->HasAuthority() || Quantity <= 0)
	{
		return false;
	}

	const FST_ShopEntry* ShopEntry = FindShopEntry(ItemID);
	if (!ShopEntry)
	{
		return false;
	}

	if (ShopEntry->StockCount >= 0 && ShopEntry->StockCount < Quantity)
	{
		return false;
	}

	const int32 TotalCost = ShopEntry->Price * Quantity;
	if (Buyer->Currency < TotalCost)
	{
		return false;
	}

	Buyer->Currency -= TotalCost;
	if (Buyer->InventoryComponent)
	{
		Buyer->InventoryComponent->AddItem(ItemID, Quantity);
	}

	return true;
}
