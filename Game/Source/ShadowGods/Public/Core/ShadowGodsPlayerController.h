#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Core/ShadowGodsDifficulty.h"
#include "Core/ShadowGodsMessages.h"
#include "ShadowGodsPlayerController.generated.h"

class AShadowGodsNPCActor;
class UInputComponent;

UENUM(BlueprintType)
enum class EShadowGodsMenu : uint8
{
	None,
	/** Character creation: difficulty (host only), then class, then race. */
	Start,
	Talents,
	Shop,
	/** Esc during play: resume or quit. */
	Pause,
	/** A mooring's keeper, for a ship owner: the ferry, or one's own ship to a charted mooring. */
	Voyage
};

/**
 * Owns the local player's UI state (start menu, talent menu, shop) and message feed, which the
 * HUD (ShadowGodsUI) draws, plus the server RPCs those menus call. Menus are keyboard-driven
 * (number keys pick, Esc closes) so no UMG assets are needed.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AShadowGodsPlayerController();

	/**
	 * Called once by the start menu after the player picks one of the 4 starting races and one of
	 * the 4 starting classes. Applies race/class GameplayEffects, starting talents and kit, quests.
	 */
	UFUNCTION(Server, Reliable, Category = "ShadowGods|Progression")
	void ServerSelectRaceAndClass(FName RaceID, FName ClassID);

	/** Server-only. Client -> server request to purchase/unlock a talent with earned TalentPoints. */
	UFUNCTION(Server, Reliable, Category = "ShadowGods|Progression")
	void ServerRequestPurchaseTalent(FName TalentID);

	/** Host only (ignored for remote clients). */
	UFUNCTION(Server, Reliable, Category = "ShadowGods|World")
	void ServerSetDifficulty(EShadowGodsDifficulty NewDifficulty);

	/** Buy one ItemID from Vendor; the server re-checks range, stock and gold. */
	UFUNCTION(Server, Reliable, Category = "ShadowGods|Shop")
	void ServerBuyItem(AShadowGodsNPCActor* VendorNpc, FName ItemID);

	UFUNCTION(Client, Reliable)
	void ClientReceiveMessage(EShadowGodsMessageKind Kind, const FString& Speaker, const FString& Text);

	UFUNCTION(Client, Reliable)
	void ClientShowStartMenu(bool bCanChooseDifficulty);

	UFUNCTION(Client, Reliable)
	void ClientOpenShop(AShadowGodsNPCActor* VendorNpc);

	/** Take one line of Keeper's voyage menu; the server re-checks the ship, the chart and the reach. */
	UFUNCTION(Server, Reliable, Category = "ShadowGods|Voyage")
	void ServerRequestVoyage(AShadowGodsNPCActor* Keeper, FName DestinationID, bool bFerry);

	/** Opens the voyage menu for Keeper (see UShadowGodsVoyageSubsystem::GetOptions). */
	UFUNCTION(Client, Reliable)
	void ClientOpenVoyage(AShadowGodsNPCActor* Keeper);

	/**
	 * The HUD class from the client-only ShadowGodsUI module, which this module can't link against;
	 * null where that module isn't loaded (a dedicated server).
	 */
	static UClass* LoadHUDClass();

	/** Appends to the local message feed (client-side). */
	void AddLocalMessage(EShadowGodsMessageKind Kind, const FString& Speaker, const FString& Text);
	const TArray<FShadowGodsMessage>& GetMessages() const { return Messages; }

	EShadowGodsMenu GetOpenMenu() const { return CurrentMenu; }
	int32 GetStartMenuStep() const { return StartMenuStep; }
	bool CanChooseDifficulty() const { return bStartMenuCanChooseDifficulty; }
	AShadowGodsNPCActor* GetShopVendor() const { return ShopVendor.Get(); }
	AShadowGodsNPCActor* GetVoyageKeeper() const { return VoyageKeeper.Get(); }

	/** Options shown on the current start-menu step / talent menu, in key order (1-9). */
	static const TArray<FName>& GetStartClassOptions();
	static const TArray<FName>& GetStartRaceOptions();
	TArray<FName> GetTalentMenuOptions() const;

	void ToggleTalentMenu();
	void CloseMenu();

	/**
	 * What number key Index+1 does in the open menu (start menu steps, talent purchase, shop, pause,
	 * voyage).
	 * Public so the autoplay bot answers menus through the same path as a player's key press.
	 */
	void HandleMenuKey(int32 Index);

	/** Race/class requested through login options (server-side), consumed by AShadowGodsGameMode. */
	FName PendingRaceID;
	FName PendingClassID;

	// --- Debug console commands (development builds) -----------------------------------------

	/** Completes an active quest: SGCompleteQuest Quest_BeastHunt */
	UFUNCTION(Exec)
	void SGCompleteQuest(const FString& QuestID);

	UFUNCTION(Exec)
	void SGGiveXP(int32 Amount);

	/** Teleports to a point of interest: SGTeleport POI_AshgraveHall */
	UFUNCTION(Exec)
	void SGTeleport(const FString& PointID);

	UFUNCTION(Exec)
	void SGDifficulty(const FString& Difficulty);

	/** Toggles invulnerability for the local player. */
	UFUNCTION(Exec)
	void SGGod();

	/** Starts the autoplay bot on this player: SGAutoPlay average */
	UFUNCTION(Exec)
	void SGAutoPlay(const FString& ProfileName);

	/** Sends a debug command to the server, as the SG* commands do (the sg.* time and weather commands use "World.<name>"). */
	void SendServerDebugCommand(const FString& Command, const FString& Argument) { ServerDebugCommand(Command, Argument); }

protected:
	virtual void SetupInputComponent() override;
	virtual void BeginPlay() override;

	/**
	 * The server picks the HUD class, but can only name a class from a module it has loaded. A dedicated
	 * server leaves the client-only ShadowGodsUI module out, so it names the stock AHUD and the player
	 * would get no bars or menus. This machine has the module, so use its HUD when the server's is the stock one.
	 */
	virtual void ClientSetHUD_Implementation(TSubclassOf<AHUD> NewHUDClass) override;

private:
	UFUNCTION(Server, Reliable)
	void ServerDebugCommand(const FString& Command, const FString& Argument);

	void SetMenu(EShadowGodsMenu Menu);
	void HandleMenuBack();
	void HandlePauseKey();

	UPROPERTY(Transient)
	TObjectPtr<UInputComponent> MenuInputComponent;

	TArray<FShadowGodsMessage> Messages;
	EShadowGodsMenu CurrentMenu = EShadowGodsMenu::None;
	int32 StartMenuStep = 0;
	bool bStartMenuCanChooseDifficulty = false;
	FName ChosenClassID;
	TWeakObjectPtr<AShadowGodsNPCActor> ShopVendor;
	TWeakObjectPtr<AShadowGodsNPCActor> VoyageKeeper;
	bool bGodMode = false;
};
