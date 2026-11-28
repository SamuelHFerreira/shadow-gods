#include "Items/ShadowGodsInventoryComponent.h"
#include "Net/UnrealNetwork.h"

UShadowGodsInventoryComponent::UShadowGodsInventoryComponent()
{
	SetIsReplicatedByDefault(true);
}

void UShadowGodsInventoryComponent::AddItem(FName ItemID, int32 Quantity)
{
	if (GetOwnerRole() != ROLE_Authority || Quantity <= 0)
	{
		return;
	}

	for (FShadowGodsInventoryEntry& Entry : Items.Entries)
	{
		if (Entry.ItemID == ItemID)
		{
			Entry.Quantity += Quantity;
			Items.MarkItemDirty(Entry);
			OnInventoryChanged.Broadcast();
			return;
		}
	}

	FShadowGodsInventoryEntry& NewEntry = Items.Entries.AddDefaulted_GetRef();
	NewEntry.ItemID = ItemID;
	NewEntry.Quantity = Quantity;
	Items.MarkItemDirty(NewEntry);
	OnInventoryChanged.Broadcast();
}

bool UShadowGodsInventoryComponent::RemoveItem(FName ItemID, int32 Quantity)
{
	if (GetOwnerRole() != ROLE_Authority || Quantity <= 0)
	{
		return false;
	}

	for (int32 Index = 0; Index < Items.Entries.Num(); ++Index)
	{
		FShadowGodsInventoryEntry& Entry = Items.Entries[Index];
		if (Entry.ItemID == ItemID)
		{
			if (Entry.Quantity < Quantity)
			{
				return false;
			}

			Entry.Quantity -= Quantity;
			if (Entry.Quantity <= 0)
			{
				Items.Entries.RemoveAt(Index);
				Items.MarkArrayDirty();
			}
			else
			{
				Items.MarkItemDirty(Entry);
			}
			OnInventoryChanged.Broadcast();
			return true;
		}
	}

	return false;
}

bool UShadowGodsInventoryComponent::HasItem(FName ItemID) const
{
	return GetItemQuantity(ItemID) > 0;
}

int32 UShadowGodsInventoryComponent::GetItemQuantity(FName ItemID) const
{
	for (const FShadowGodsInventoryEntry& Entry : Items.Entries)
	{
		if (Entry.ItemID == ItemID)
		{
			return Entry.Quantity;
		}
	}
	return 0;
}

TArray<TPair<FName, int32>> UShadowGodsInventoryComponent::GetAllItems() const
{
	TArray<TPair<FName, int32>> Result;
	for (const FShadowGodsInventoryEntry& Entry : Items.Entries)
	{
		Result.Emplace(Entry.ItemID, Entry.Quantity);
	}
	return Result;
}

void UShadowGodsInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UShadowGodsInventoryComponent, Items);
}
