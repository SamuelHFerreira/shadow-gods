#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Characters/ShadowGodsInteractable.h"
#include "ShadowGodsNPCActor.generated.h"

class APlayerState;
class UCapsuleComponent;
class UStaticMeshComponent;
class UShadowGodsVendorComponent;

UENUM(BlueprintType)
enum class EShadowGodsNpcRole : uint8
{
	/** Talks (quest hand-ins, LLM dialogue). */
	Storyteller,
	/** Talks and opens its UShadowGodsVendorComponent's shop. */
	Vendor,
	/** A checkpoint: resting refills health and potions and sets the respawn point. */
	Shrine,
	/** A ferry master: talking takes the player by airship to FerryDestinationID (Millhaven <-> Galeport); a ship owner gets the voyage menu. */
	Ferry,
	/** An object to use rather than a person (a valve, a lens): no figure; the level art shows it. */
	Fixture,
	/** Keeps a mooring with no ferry: ship owners sail from here (see UShadowGodsVoyageSubsystem). */
	Dockhand
};

/**
 * An interactable NPC placed (or spawned at runtime) in the world. Interacting with it:
 *  1. advances any TalkToNpc quest objective targeting QuestNpcID (authored lines, always offline-safe),
 *  2. opens the shop (Vendor), rests the player (Shrine), or at a mooring (Ferry, Dockhand) takes
 *     the ferry - or, for a ship owner, opens the voyage menu (UShadowGodsVoyageSubsystem),
 *  3. if NpcControlPlaneId is set and a dialogue provider exists (server builds with the Control
 *     Plane client), round-trips through UShadowGodsNpcDialogueProvider for an LLM-voiced line.
 * See GDD/data-dictionary.md for the seeded authored NPC "npc_eric_herald".
 */
UCLASS()
class SHADOWGODS_API AShadowGodsNPCActor : public AActor, public IShadowGodsInteractable
{
	GENERATED_BODY()

public:
	AShadowGodsNPCActor();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/**
	 * For an authored NPC, must match an id already seeded in the Control Plane's npcs table
	 * (e.g. "npc_eric_herald"). Left empty on a dynamically-spawned NPC until BeginPlay's
	 * RegisterDynamicNpc call fills it in.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FString NpcControlPlaneId;

	/** Matched by DT_Quests.csv TalkToNpc objectives (ObjectiveTargetID). */
	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FName QuestNpcID;

	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly, Category = "ShadowGods|NPC")
	EShadowGodsNpcRole NpcRole = EShadowGodsNpcRole::Storyteller;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	bool bIsDynamicallySpawned = false;

	/** Shown on the HUD; also the display name used when registering a dynamic NPC. */
	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FString SystemPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	TArray<FString> LoreTags;

	/** Spoken (in rotation) when there is no quest line and no LLM line. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	TArray<FString> FallbackLines;

	/** Shrines: the point of interest the player respawns at after resting here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FName RespawnPointID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FLinearColor BodyColor = FLinearColor(0.8f, 0.7f, 0.3f);

	/** The figure's look (UShadowGodsCharacterArtComponent archetype, e.g. Npc_Mayor); None = by role. */
	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FName ArtLook;

	/** Ferry masters: the point of interest the ferry carries the player to. */
	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FName FerryDestinationID;

	/**
	 * Ferry masters and dockhands: the mooring they keep (its landing's point of interest, see
	 * UShadowGodsVoyageSubsystem). Talking to them charts it; a ship owner gets the voyage menu.
	 */
	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FName MooringID;

	/** Ferry masters: shown when the ferry sets off, e.g. "The ferry climbs to Galeport". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FString FerryVoyageLine;

	/** Ferry: the way the passenger faces on arrival (world yaw). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	float FerryArrivalYaw = 0.f;

	UShadowGodsVendorComponent* GetVendor() const { return Vendor; }

	/** True while the server waits for this NPC's LLM-voiced line (replicated, for the HUD and the autoplay bot). */
	bool IsAwaitingDialogue() const { return bAwaitingDialogue; }

	/**
	 * What Player has done so far, for the LLM-voiced line to react to: their completed quests and the
	 * world's events, most relevant first (ShadowGodsNpcDialogue::BuildWorldContextTags).
	 */
	TArray<FString> GetWorldContextTags(const APlayerState* Player) const;

	virtual void OnInteract_Implementation(APawn* Interactor) override;
	virtual FText GetInteractPrompt_Implementation() const override;

	/** Hook for a speech-bubble/subtitle widget. The HUD message feed already shows the line. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ShadowGods|NPC")
	void OnDialogueLineReceived(const FString& Line);

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "ShadowGods|NPC")
	TObjectPtr<UCapsuleComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "ShadowGods|NPC")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "ShadowGods|NPC")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	TObjectPtr<UShadowGodsVendorComponent> Vendor;

private:
	void HandleDialogueLine(const FString& Line);
	void RequestLlmLine(APawn* Interactor);

	/** Dialogue is produced on the server (Control Plane round-trip); this delivers it to every client. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastDialogueLine(const FString& Line);

	int32 NextFallbackLine = 0;

	/** One LLM request in flight per NPC: interacting again while it's composing a line doesn't queue another. */
	UPROPERTY(Replicated)
	bool bAwaitingDialogue = false;
};
