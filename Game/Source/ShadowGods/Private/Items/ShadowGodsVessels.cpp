#include "Items/ShadowGodsVessels.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Art/ShadowGodsAirshipComponent.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Engine/DataTable.h"

FString ShadowGodsItems::GetDisplayName(const UObject* WorldContextObject, FName ItemID)
{
	if (const FShadowGodsVesselInfo* Vessel = ShadowGodsVessels::Find(ItemID))
	{
		return ShadowGodsVessels::GetDisplayName(*Vessel);
	}
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(WorldContextObject);
	const FST_ItemDefinition* Item = (Data && Data->GetItems()) ? Data->GetItems()->FindRow<FST_ItemDefinition>(ItemID, TEXT("DisplayName"), false) : nullptr;
	return Item && !Item->DisplayName.IsEmpty() ? Item->DisplayName.ToString() : ItemID.ToString();
}

namespace ShadowGodsVessels
{
	const TArray<FShadowGodsVesselInfo>& GetCatalogue()
	{
		// Classes, sizes and lines: the airship art review (Dorrit Kael's yard, six classes).
		// Fallback designs are the harbour's existing ships (FShadowGodsSliceArt), scaled to the
		// class's length: the Kittiwake is the ferry, the Skua the patrol frigate (the Black Gannet
		// is a pirate refit of one), the Cormorant the East Pier's merchant, the Albatross the West
		// Pier's twin-envelope hauler.
		static const TArray<FShadowGodsVesselInfo> Catalogue = {
			{ TEXT("Vessel_Petrel"), TEXT("Petrel"), TEXT("Aether Skiff"), nullptr, 9.4f, TEXT("1 (+1 passenger)"),
				TEXT("Built from offcut oak and a single Works cell. Every child on the Greyspire wants one before they want a sword."),
				TEXT("Courier"), TEXT("Wood_Planks"), nullptr, nullptr },
			{ TEXT("Vessel_Tern"), TEXT("Tern"), TEXT("Courier Cutter"), nullptr, 21.f, TEXT("3-4"),
				TEXT("A Tern leaves the Greyspire at dawn and is drinking in the capital by dusk, if the wind and the cells hold."),
				TEXT("Courier"), nullptr, nullptr, nullptr },
			{ TEXT("Vessel_Kittiwake"), TEXT("Kittiwake"), TEXT("Passenger Packet"), nullptr, 36.f, TEXT("6 (+24 passengers)"),
				TEXT("Twenty-four passengers, one glass saloon, and Hob's promise that nobody has fallen off since the railings were raised."),
				TEXT("Ferry"), nullptr, nullptr, nullptr },
			{ TEXT("Vessel_Cormorant"), TEXT("Cormorant"), TEXT("Merchant Lugger"), nullptr, 40.f, TEXT("8-10"),
				TEXT("Ugly, slow and always full. A Cormorant pays for itself in a season of ironwood."),
				TEXT("Merchant"), nullptr, nullptr, nullptr },
			{ TEXT("Vessel_Skua"), TEXT("Skua"), TEXT("Frigate"), nullptr, 48.f, TEXT("40-60"),
				TEXT("The crown sends no warships, so the Guild built its own. Vex stole the best of them and painted it black."),
				TEXT("Patrol"), nullptr, nullptr, nullptr },
			{ TEXT("Vessel_Albatross"), TEXT("Albatross"), TEXT("Heavy Galleon"), nullptr, 58.f, TEXT("70-90"),
				TEXT("Two envelopes, three decks of stern and a hold that swallows a warehouse. The Guild has two, and the pirates want both."),
				TEXT("Hauler"), nullptr, nullptr, TEXT("Roof_Slate:Copper") },
			// The Captain's first command (Quest_Cap_FirstCommand): never sold.
			{ TEXT("Vessel_WrensLantern"), TEXT("Tern"), TEXT("Courier Cutter"), TEXT("Wren's Lantern"), 21.f, TEXT("3-4"),
				TEXT("Seventy feet of ironwood and two aether cells, and the crew already salutes the coat."),
				TEXT("Courier"), nullptr, nullptr, TEXT("Cloth_Rough:Crimson"), TEXT("WrensLantern") },
		};
		return Catalogue;
	}

	const FShadowGodsVesselInfo* Find(FName ItemID)
	{
		return GetCatalogue().FindByPredicate([ItemID](const FShadowGodsVesselInfo& Vessel) { return Vessel.ItemID == ItemID; });
	}

	FString GetDisplayName(const FShadowGodsVesselInfo& Vessel)
	{
		return Vessel.ShipName ? FString(Vessel.ShipName) : FString::Printf(TEXT("%s-class %s"), Vessel.ClassName, Vessel.Kind);
	}

	FString GetKitMeshPath(const FShadowGodsVesselInfo& Vessel)
	{
		return UShadowGodsAirshipComponent::GetKitPath(Vessel.KitLivery ? FString::Printf(TEXT("%s_%s"), Vessel.ClassName, Vessel.KitLivery) : FString(Vessel.ClassName));
	}

	int32 GetPrice(int32 ListPrice, FName BuyerClassID)
	{
		return BuyerClassID == TEXT("Class_Captain") ? ListPrice - ListPrice * CaptainDiscountPercent / 100 : ListPrice;
	}

	const FShadowGodsVesselInfo* GetFlagship(const UShadowGodsInventoryComponent* Inventory, const UDataTable* Items)
	{
		if (!Inventory || !Items)
		{
			return nullptr;
		}
		const FShadowGodsVesselInfo* Best = nullptr;
		int32 BestValue = 0;
		for (const FShadowGodsVesselInfo& Vessel : GetCatalogue())
		{
			const FST_ItemDefinition* Item = Items->FindRow<FST_ItemDefinition>(Vessel.ItemID, TEXT("Flagship"), false);
			if (Item && Item->ItemType == EShadowGodsItemType::Vessel && Inventory->HasItem(Vessel.ItemID) && (!Best || Item->BaseValue >= BestValue))
			{
				Best = &Vessel;
				BestValue = Item->BaseValue;
			}
		}
		return Best;
	}

	TArray<FName> AssignBerths(TArray<FBerthClaim> Claims, int32 BerthCount)
	{
		TArray<FName> Berths;
		Berths.Init(NAME_None, FMath::Max(BerthCount, 0));
		Claims.RemoveAll([](const FBerthClaim& Claim) { return Claim.VesselID.IsNone(); });
		Claims.Sort([](const FBerthClaim& A, const FBerthClaim& B) { return A.PlayerId < B.PlayerId; });
		for (int32 Index = 0; Index < Claims.Num() && Index < Berths.Num(); ++Index)
		{
			Berths[Index] = Claims[Index].VesselID;
		}
		return Berths;
	}
}
