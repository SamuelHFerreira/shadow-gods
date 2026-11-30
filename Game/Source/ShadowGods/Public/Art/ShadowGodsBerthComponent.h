#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ShadowGodsBerthComponent.generated.h"

class UPrimitiveComponent;
struct FShadowGodsVesselInfo;

/**
 * Draws the players' flagships at Galeport's berths (ShadowGodsGaleport::FPlan::Berths). Purely
 * visual and client-side (the art layer adds it; nothing spawns on a dedicated server): twice a
 * second it reads every player's flagship from the replicated inventories, gives the berths out in
 * PlayerId order (ShadowGodsVessels::AssignBerths, the same on every machine) and, where a berth's
 * ship changed, swaps her in - the class's kit mesh when the art plugin has it, else the procedural
 * stand-in - fitted to the berth. The harbour's own ship moored at a player's berth is hidden
 * while the player's ship is there.
 *
 * -SGBerthPreview=<ItemID,...> fills the berths with those vessels instead (art review). A kit ship
 * is a UShadowGodsAirshipComponent (her screws idling), tagged with her item ID.
 */
UCLASS(ClassGroup = (ShadowGods))
class SHADOWGODS_API UShadowGodsBerthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShadowGodsBerthComponent();

	/** A berth of the Galeport plan to draw, and the harbour's own ship moored there (or null). Before registering. */
	void AddBerth(int32 BerthIndex, AActor* MooredShip);

	/** Fills the berths with these vessels (berth order) instead of the players' flagships; empty: the players' again (art review). */
	void SetPreview(const TArray<FName>& Vessels);

	/** The vessel drawn at each added berth (None: empty). */
	TArray<FName> GetShownVessels() const;

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FSlot
	{
		int32 BerthIndex = INDEX_NONE;
		TWeakObjectPtr<AActor> MooredShip;
		FName Shown;
	};

	/** Which vessel each berth of the plan should show now. */
	TArray<FName> GetWantedVessels() const;
	void Show(int32 SlotIndex, FName VesselID);
	/** Her kit mesh, or the procedural stand-in; null if neither can be made. */
	UPrimitiveComponent* MakeVisual(const FShadowGodsVesselInfo& Vessel, FBox& OutBounds);

	TArray<FSlot> Slots;

	/** One per slot (null when empty). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> Visuals;

	TArray<FName> Preview;
};
