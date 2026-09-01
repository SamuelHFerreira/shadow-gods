#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ShadowGodsGameMode.generated.h"

/**
 * AGameModeBase (not AGameMode) - this is a persistent open-world action-RPG, not a round-based
 * game, so AGameMode's match-state machine has nothing to model here.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AShadowGodsGameMode();
};
