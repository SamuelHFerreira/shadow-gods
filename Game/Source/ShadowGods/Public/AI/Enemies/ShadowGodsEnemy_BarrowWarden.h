#pragma once

#include "CoreMinimal.h"
#include "AI/Enemies/ShadowGodsEnemy_Undead.h"
#include "ShadowGodsEnemy_BarrowWarden.generated.h"

/**
 * Enemy_Barrow_Warden: the armoured dead captain at the bottom of Ashgrave Barrow - the vertical
 * slice's climax encounter (GDD/continents/continent-01-valcrest.md). A bigger, tougher Wight with
 * a wide cleave and a lunging thrust.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsEnemy_BarrowWarden : public AShadowGodsEnemy_Undead
{
	GENERATED_BODY()

public:
	AShadowGodsEnemy_BarrowWarden();
};
