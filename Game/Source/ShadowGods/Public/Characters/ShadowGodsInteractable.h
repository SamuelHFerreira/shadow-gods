#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "ShadowGodsInteractable.generated.h"

UINTERFACE(BlueprintType)
class SHADOWGODS_API UShadowGodsInteractable : public UInterface
{
	GENERATED_BODY()
};

/** Implemented by anything the player can "Interact" with: vendors, quest-givers, LLM NPCs. */
class SHADOWGODS_API IShadowGodsInteractable
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, Category = "ShadowGods|Interaction")
	void OnInteract(APawn* Interactor);
};
