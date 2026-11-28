#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "ShadowGodsInteractable.generated.h"

UINTERFACE(BlueprintType)
class SHADOWGODS_API UShadowGodsInteractable : public UInterface
{
	GENERATED_BODY()
};

/** Implemented by anything the player can "Interact" with: vendors, quest-givers, LLM NPCs, shrines. */
class SHADOWGODS_API IShadowGodsInteractable
{
	GENERATED_BODY()

public:
	/** Server-only. */
	UFUNCTION(BlueprintNativeEvent, Category = "ShadowGods|Interaction")
	void OnInteract(APawn* Interactor);

	/** Short prompt the HUD shows while this is the focused interactable, e.g. "Talk to Eric's Herald". */
	UFUNCTION(BlueprintNativeEvent, Category = "ShadowGods|Interaction")
	FText GetInteractPrompt() const;
};
