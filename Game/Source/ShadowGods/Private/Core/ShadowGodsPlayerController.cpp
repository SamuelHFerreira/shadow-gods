#include "Core/ShadowGodsPlayerController.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

void AShadowGodsPlayerController::ServerSelectRaceAndClass_Implementation(FName RaceID, FName ClassID)
{
	UShadowGodsProgressionSubsystem* Progression = GetGameInstance() ? GetGameInstance()->GetSubsystem<UShadowGodsProgressionSubsystem>() : nullptr;
	if (Progression)
	{
		Progression->InitializeCharacter(GetPlayerState<AShadowGodsPlayerState>(), Cast<AShadowGodsCharacterBase>(GetPawn()), RaceID, ClassID);
	}
}

void AShadowGodsPlayerController::ServerRequestPurchaseTalent_Implementation(FName TalentID)
{
	UShadowGodsProgressionSubsystem* Progression = GetGameInstance() ? GetGameInstance()->GetSubsystem<UShadowGodsProgressionSubsystem>() : nullptr;
	if (Progression)
	{
		Progression->RequestPurchaseTalent(GetPlayerState<AShadowGodsPlayerState>(), Cast<AShadowGodsCharacterBase>(GetPawn()), TalentID);
	}
}
