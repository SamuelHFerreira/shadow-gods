#include "Items/ShadowGodsVendorComponent.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Engine/DataTable.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "ShadowGods.h"

UShadowGodsVendorComponent::UShadowGodsVendorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UShadowGodsVendorComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!ShopID.IsNone() && !GetShopTable())
	{
		UE_LOG(LogShadowGods, Warning, TEXT("UShadowGodsVendorComponent: DT_Shop_Starting is not available - check Content/Data/DT_Shop_Starting.csv."));
	}
}

UDataTable* UShadowGodsVendorComponent::GetShopTable() const
{
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(this);
	return Data ? Data->GetShops() : nullptr;
}

TArray<const FST_ShopEntry*> UShadowGodsVendorComponent::GetStock() const
{
	TArray<const FST_ShopEntry*> Stock;
	const UDataTable* ShopTable = GetShopTable();
	if (!ShopTable || ShopID.IsNone())
	{
		return Stock;
	}

	TArray<FST_ShopEntry*> Rows;
	ShopTable->GetAllRows<FST_ShopEntry>(TEXT("GetStock"), Rows);
	for (const FST_ShopEntry* Row : Rows)
	{
		if (Row && Row->ShopID == ShopID)
		{
			Stock.Add(Row);
		}
	}
	return Stock;
}

const FST_ShopEntry* UShadowGodsVendorComponent::FindShopEntry(FName ItemID) const
{
	for (const FST_ShopEntry* Row : GetStock())
	{
		if (Row->ItemID == ItemID)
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
