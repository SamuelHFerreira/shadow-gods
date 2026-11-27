#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Characters/ShadowGodsInteractable.h"
#include "ShadowGodsNPCActor.generated.h"

/**
 * An LLM-driven NPC placed (or spawned at runtime) in the world. Interacting with it round-trips
 * through UShadowGodsNpcDialogueProvider to the Node.js Control Plane and back - see
 * GDD/data-dictionary.md for the seeded authored NPC "npc_eric_herald" this is meant to work with
 * out of the box.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsNPCActor : public AActor, public IShadowGodsInteractable
{
	GENERATED_BODY()

public:
	AShadowGodsNPCActor();

	/**
	 * For an authored NPC, must match an id already seeded in the Control Plane's npcs table
	 * (e.g. "npc_eric_herald"). Left empty on a dynamically-spawned NPC until BeginPlay's
	 * RegisterDynamicNpc call fills it in.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FString NpcControlPlaneId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	bool bIsDynamicallySpawned = false;

	/** Only used at BeginPlay if bIsDynamicallySpawned and NpcControlPlaneId is still empty. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	FString SystemPrompt;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|NPC")
	TArray<FString> LoreTags;

	virtual void OnInteract_Implementation(APawn* Interactor) override;

	/** Hook for a speech-bubble/subtitle widget once one exists - see GDD non-goals (no UI this phase). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ShadowGods|NPC")
	void OnDialogueLineReceived(const FString& Line);

protected:
	virtual void BeginPlay() override;

private:
	void HandleDialogueLine(const FString& Line);

	/** Dialogue is produced on the server (Control Plane round-trip); this delivers it to every client. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastDialogueLine(const FString& Line);
};
