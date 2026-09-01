#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "ShadowGodsGameInstance.generated.h"

/**
 * Project GameInstance (see Config/DefaultEngine.ini). No custom behaviour yet - exists as the
 * anchor point for UShadowGodsProgressionSubsystem and (on the server target only)
 * UShadowGodsBalanceSubsystem, both of which are GameInstanceSubsystems and need no wiring here.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsGameInstance : public UGameInstance
{
	GENERATED_BODY()
};
