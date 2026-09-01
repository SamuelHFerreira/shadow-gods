#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "ShadowGodsPlayerController.generated.h"

UCLASS()
class SHADOWGODS_API AShadowGodsPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/**
	 * Called once by the (not-yet-built, see GDD non-goals) character-creation UI after the
	 * player picks one of the 4 starting races and one of the 4 starting classes. Delegates to
	 * UShadowGodsProgressionSubsystem::InitializeCharacter to set PlayerState fields, apply race/
	 * class GameplayEffects, grant starting talents/abilities, and populate the starting kit.
	 */
	UFUNCTION(Server, Reliable, Category = "ShadowGods|Progression")
	void ServerSelectRaceAndClass(FName RaceID, FName ClassID);

	/** Server-only. Client -> server request to purchase/unlock a talent with earned TalentPoints. */
	UFUNCTION(Server, Reliable, Category = "ShadowGods|Progression")
	void ServerRequestPurchaseTalent(FName TalentID);
};
