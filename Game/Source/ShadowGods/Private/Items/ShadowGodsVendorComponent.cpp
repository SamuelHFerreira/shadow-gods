#include "Items/ShadowGodsVendorComponent.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Items/ShadowGodsVessels.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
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

const FST_ItemDefinition* UShadowGodsVendorComponent::FindItem(FName ItemID) const
{
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(this);
	const UDataTable* Items = Data ? Data->GetItems() : nullptr;
	return Items ? Items->FindRow<FST_ItemDefinition>(ItemID, TEXT("Vendor"), false) : nullptr;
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
	const UWorld* World = GetWorld();
	const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
	for (const FST_ShopEntry* Row : Rows)
	{
		if (Row && Row->ShopID == ShopID && IsOffered(*Row, GameState))
		{
			Stock.Add(Row);
		}
	}
	return Stock;
}

bool UShadowGodsVendorComponent::IsOffered(const FST_ShopEntry& Entry, const AShadowGodsGameState* GameState)
{
	if (Entry.RequiredWorldEvent.IsNone())
	{
		return true;
	}
	// The world-state tags replicate, so a client's shop list agrees with the server's.
	const FGameplayTag Event = FGameplayTag::RequestGameplayTag(Entry.RequiredWorldEvent, false);
	return GameState && Event.IsValid() && GameState->WorldStateTags.HasTagExact(Event);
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

int32 UShadowGodsVendorComponent::GetPrice(const FST_ShopEntry& Entry, const AShadowGodsPlayerState* Buyer) const
{
	const FST_ItemDefinition* Item = FindItem(Entry.ItemID);
	if (Item && Item->ItemType == EShadowGodsItemType::Vessel)
	{
		return ShadowGodsVessels::GetPrice(Entry.Price, Buyer ? Buyer->ClassID : NAME_None);
	}
	return Entry.Price;
}

FString UShadowGodsVendorComponent::GetPurchaseBlocker(const AShadowGodsPlayerState* Buyer, FName ItemID, int32 Quantity) const
{
	const FST_ShopEntry* ShopEntry = FindShopEntry(ItemID);
	const FST_ItemDefinition* Item = FindItem(ItemID);
	if (!Buyer || !ShopEntry || !Item || Quantity <= 0)
	{
		return TEXT("That isn't for sale here.");
	}
	if (ShopEntry->StockCount >= 0 && ShopEntry->StockCount < Quantity)
	{
		return TEXT("Sold out.");
	}

	const bool bVessel = Item->ItemType == EShadowGodsItemType::Vessel;
	const FShadowGodsVesselInfo* Vessel = bVessel ? ShadowGodsVessels::Find(ItemID) : nullptr;
	const FString Name = Vessel ? FString::Printf(TEXT("the %s"), *ShadowGodsVessels::GetDisplayName(*Vessel)) : FString(TEXT("that"));
	if (Item->RestrictedToClassIDs.Num() > 0 && !Item->RestrictedToClassIDs.Contains(Buyer->ClassID))
	{
		TArray<FString> Classes;
		for (const FName& ClassID : Item->RestrictedToClassIDs)
		{
			Classes.Add(ClassID.ToString().Replace(TEXT("Class_"), TEXT("")));
		}
		return FString::Printf(TEXT("Only a %s may buy %s."), *FString::Join(Classes, TEXT(" or ")), *Name);
	}
	if (bVessel && Quantity != 1)
	{
		return TEXT("One ship at a time.");
	}
	if (bVessel && Buyer->InventoryComponent && Buyer->InventoryComponent->HasItem(ItemID))
	{
		return FString::Printf(TEXT("You already own %s."), *Name);
	}
	const int32 TotalCost = GetPrice(*ShopEntry, Buyer) * Quantity;
	if (Buyer->Currency < TotalCost)
	{
		return FString::Printf(TEXT("You can't afford %s (%d gold)."), *Name, TotalCost);
	}
	return FString();
}

bool UShadowGodsVendorComponent::ServerRequestPurchaseItem(AShadowGodsPlayerState* Buyer, FName ItemID, int32 Quantity)
{
	if (!Buyer || !Buyer->HasAuthority() || !GetPurchaseBlocker(Buyer, ItemID, Quantity).IsEmpty())
	{
		return false;
	}

	const FST_ShopEntry* ShopEntry = FindShopEntry(ItemID);
	Buyer->Currency -= GetPrice(*ShopEntry, Buyer) * Quantity;
	if (Buyer->InventoryComponent)
	{
		Buyer->InventoryComponent->AddItem(ItemID, Quantity);
	}

	return true;
}
