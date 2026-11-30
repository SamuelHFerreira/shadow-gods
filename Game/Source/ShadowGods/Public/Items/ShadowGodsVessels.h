#pragma once

#include "CoreMinimal.h"

class UDataTable;
class UShadowGodsInventoryComponent;

/**
 * Galeport's airship classes (Game/Docs/galeport.md, "Ships of one's own"): every fact about a
 * vessel that isn't its item row lives here - class, kind, length, crew, the broker's line about
 * her, the kit mesh she is drawn with, and the procedural stand-in drawn until that mesh exists.
 *
 * Each entry is also an item (DT_Items.csv, ItemType Vessel, EquipSlot None) whose DisplayName must
 * read GetDisplayName(); the price and any class restriction live with the item and the shipyard's
 * shop rows (DT_Shop_Starting.csv, Shop_Galeport_Shipyard). ShadowGods.Data.VesselsResolve checks
 * the rows agree with this catalogue, so renaming or retuning a class starts here.
 */
struct FShadowGodsVesselInfo
{
	FName ItemID;
	/** The class ("Tern"); also names the kit mesh, SM_Airship_<ClassName>. */
	const TCHAR* ClassName = nullptr;
	/** What she is ("Courier Cutter"). */
	const TCHAR* Kind = nullptr;
	/** A named ship ("Wren's Lantern"); nullptr for one off the broker's list. */
	const TCHAR* ShipName = nullptr;
	/** Length overall, bowsprit and envelope included (m). */
	float LengthMeters = 0.f;
	/** Crew, as the broker quotes it ("6 (+24 passengers)"). */
	const TCHAR* Crew = nullptr;
	/** The broker's line about her. */
	const TCHAR* RoleLine = nullptr;

	// The procedural stand-in (FShadowGodsSliceArt::AddVesselFallback): one of the harbour's ship
	// designs, scaled to LengthMeters, in this livery (builder surface names; nullptr keeps the design's).
	const TCHAR* FallbackDesign = nullptr;
	const TCHAR* FallbackHull = nullptr;
	const TCHAR* FallbackEnvelope = nullptr;
	const TCHAR* FallbackBands = nullptr;

	/** A named ship's own livery of her class's kit mesh (SM_Airship_<ClassName>_<KitLivery>); nullptr: the class's. */
	const TCHAR* KitLivery = nullptr;
};

namespace ShadowGodsVessels
{
	/** Captains pay this much less for a ship (one price for the shop's list and the purchase). */
	inline constexpr int32 CaptainDiscountPercent = 25;

	/** The broker's six classes, smallest first, then the named ships. */
	SHADOWGODS_API const TArray<FShadowGodsVesselInfo>& GetCatalogue();
	SHADOWGODS_API const FShadowGodsVesselInfo* Find(FName ItemID);

	/** "Tern-class Courier Cutter", or a named ship's name ("Wren's Lantern"). */
	SHADOWGODS_API FString GetDisplayName(const FShadowGodsVesselInfo& Vessel);

	/**
	 * The kit mesh's object path: /ShadowGodsArt/Meshes/Airships/SM_Airship_<ClassName>[_<KitLivery>]
	 * (UShadowGodsAirshipComponent). Bow along +X, deck edge amidships at the origin.
	 */
	SHADOWGODS_API FString GetKitMeshPath(const FShadowGodsVesselInfo& Vessel);

	/** What a ship listed at ListPrice costs a buyer of this class: Captains get CaptainDiscountPercent off. */
	SHADOWGODS_API int32 GetPrice(int32 ListPrice, FName BuyerClassID);

	/**
	 * A player's flagship: the most valuable vessel the inventory holds (Items' BaseValue); on a tie
	 * the later catalogue entry, so a named ship outranks a stock one of her class. Null for none.
	 * Inventories replicate to every machine, so every client can tell every player's flagship.
	 */
	SHADOWGODS_API const FShadowGodsVesselInfo* GetFlagship(const UShadowGodsInventoryComponent* Inventory, const UDataTable* Items);

	/** One player's claim on a berth: their PlayerId and flagship (None: no ship). */
	struct FBerthClaim
	{
		int32 PlayerId = 0;
		FName VesselID;
	};

	/**
	 * Which flagship moors at each of BerthCount berths (None: the berth stays empty). Owners take
	 * the berths in PlayerId order, so every machine fills them the same way from replicated state;
	 * owners beyond BerthCount have no berth.
	 */
	SHADOWGODS_API TArray<FName> AssignBerths(TArray<FBerthClaim> Claims, int32 BerthCount);
}
