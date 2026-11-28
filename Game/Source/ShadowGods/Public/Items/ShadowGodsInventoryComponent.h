#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "ShadowGodsInventoryComponent.generated.h"

USTRUCT(BlueprintType)
struct FShadowGodsInventoryEntry : public FFastArraySerializerItem
{
	GENERATED_BODY()

	UPROPERTY()
	FName ItemID;

	UPROPERTY()
	int32 Quantity = 0;
};

USTRUCT(BlueprintType)
struct FShadowGodsInventoryList : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FShadowGodsInventoryEntry> Entries;

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FShadowGodsInventoryEntry, FShadowGodsInventoryList>(Entries, DeltaParms, *this);
	}
};

template<>
struct TStructOpsTypeTraits<FShadowGodsInventoryList> : public TStructOpsTypeTraitsBase2<FShadowGodsInventoryList>
{
	enum { WithNetDeltaSerializer = true };
};

DECLARE_MULTICAST_DELEGATE(FShadowGodsInventoryChangedSignature);

/** Lives on AShadowGodsPlayerState (see its InventoryComponent) so it survives respawn/re-possession. */
UCLASS(ClassGroup = (ShadowGods), meta = (BlueprintSpawnableComponent))
class SHADOWGODS_API UShadowGodsInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShadowGodsInventoryComponent();

	/** Server-only. */
	void AddItem(FName ItemID, int32 Quantity);

	/** Server-only. Returns false if ItemID isn't held or Quantity exceeds what's held. */
	bool RemoveItem(FName ItemID, int32 Quantity);

	UFUNCTION(BlueprintPure, Category = "ShadowGods|Items")
	bool HasItem(FName ItemID) const;

	UFUNCTION(BlueprintPure, Category = "ShadowGods|Items")
	int32 GetItemQuantity(FName ItemID) const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Every item ID held, with its quantity. */
	TArray<TPair<FName, int32>> GetAllItems() const;

	/** Server-only: fires after any AddItem/RemoveItem (equipment refresh listens to it). */
	FShadowGodsInventoryChangedSignature OnInventoryChanged;

private:
	UPROPERTY(Replicated)
	FShadowGodsInventoryList Items;
};
