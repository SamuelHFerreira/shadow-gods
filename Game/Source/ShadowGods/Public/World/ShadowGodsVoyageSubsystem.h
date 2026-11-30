#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ShadowGodsVoyageSubsystem.generated.h"

class AShadowGodsNPCActor;
class AShadowGodsPlayerState;
class APawn;
class UDataTable;

/** A place a ship can moor: the Grand Pier, the ferry's mast below Millhaven, and the Vale's two other masts. */
struct FShadowGodsMooring
{
	/** The landing's point of interest (UShadowGodsSliceWorldSubsystem), where travellers step off; also the mooring's ID. */
	FName LandingID;
	/** As the voyage menu names it: "Galeport's Grand Pier". */
	FString Name;
	/** QuestNpcID of the ferry master or dockhand who keeps it. */
	FName KeeperID;
	/** The way a traveller faces on arrival (world yaw). */
	float ArrivalYaw = 0.f;
};

/** One line of the voyage menu. */
struct FShadowGodsVoyageOption
{
	FName DestinationID;
	/** The public ferry (anyone), rather than one's own ship. */
	bool bFerry = false;
	/** "Take the ferry to Galeport's Grand Pier", "Sail the Wren's Lantern to the Duskwatch mast". */
	FString Label;
};

/**
 * Voyages (Game/Docs/galeport.md, "Ships of one's own"). The ferry masters keep running their ferry
 * for everyone. A player who owns a vessel gets a voyage menu from any mooring's keeper instead:
 * the ferry where one runs, and their flagship to every other mooring they have charted. Talking to
 * a keeper or arriving at a mooring charts it (AShadowGodsPlayerState::DiscoveredMoorings). The
 * server checks every request - the ship, the chart and the keeper within reach - and makes the trip
 * as the ferry does: the screen fades, the traveller steps off at the landing facing inland.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsVoyageSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UShadowGodsVoyageSubsystem* Get(const UObject* WorldContextObject);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Every mooring, in the menu's order. */
	static const TArray<FShadowGodsMooring>& GetMoorings();
	static const FShadowGodsMooring* FindMooring(FName LandingID);

	/**
	 * What Keeper offers Player, in key order: the ferry, where one runs from here, then - if Player
	 * owns a vessel - their flagship to each other mooring they have charted. The menu (client) and
	 * the server's check share it.
	 */
	static TArray<FShadowGodsVoyageOption> GetOptions(const AShadowGodsPlayerState* Player, const AShadowGodsNPCActor* Keeper, const UDataTable* Items);

	/**
	 * Server: Traveller talked to a mooring's keeper. Charts the mooring; then opens the voyage menu
	 * for a ship owner, takes anyone else on the ferry, or (a dockhand) tells them they need a ship.
	 */
	void HandleKeeperTalk(AShadowGodsNPCActor& Keeper, APawn& Traveller, TArray<FString>& OutLines);

	/** Server: a chosen line of the voyage menu. Checked against GetOptions and the keeper's reach; false if refused. */
	bool RequestVoyage(APawn* Traveller, AShadowGodsNPCActor* Keeper, FName DestinationID, bool bFerry);

	/** Server: charts a mooring for Player (a message if they have a ship to sail there). */
	void Discover(AShadowGodsPlayerState* Player, FName LandingID);

	/** Server: the airship ride - the screen fades, Traveller steps off at the landing facing ArrivalYaw, which is then charted. */
	bool Travel(APawn& Traveller, FName LandingID, float ArrivalYaw, const FString& Speaker, const FString& Line);

	/** How far from the keeper a request may come (the shop's reach). */
	static constexpr float MaxKeeperDistance = 700.f;
	/** Walking this close to a landing charts it. */
	static constexpr float DiscoveryRadius = 1500.f;

	/** Server, twice a second: charts the moorings players have walked up to. */
	void TickDiscovery();

private:
	FTimerHandle DiscoveryTimer;
};
