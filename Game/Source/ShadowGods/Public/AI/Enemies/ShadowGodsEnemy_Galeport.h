#pragma once

#include "CoreMinimal.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "ShadowGodsEnemy_Galeport.generated.h"

/**
 * Galeport's foes (GDD/continents/continent-01-valcrest.md, "Galeport"; GDD/bestiary.md): the sky
 * pirates of the Black Gannet and their captain, the smugglers who feed them aether, the wraiths
 * of a spoiled batch in the Aether Works, and the Gilded Gull's champion duellist. Like the Vale's
 * enemies they differ only in data: stats, moveset and look.
 */

/** A Black Gannet boarder: cutlass, middling everything. */
UCLASS()
class SHADOWGODS_API AShadowGodsEnemy_SkyPirate : public AShadowGodsEnemyCharacterBase
{
	GENERATED_BODY()
public:
	AShadowGodsEnemy_SkyPirate();
};

/** A Black Gannet gunner: keeps its distance and shoots after a visible aim. */
UCLASS()
class SHADOWGODS_API AShadowGodsEnemy_PirateGunner : public AShadowGodsEnemyCharacterBase
{
	GENERATED_BODY()
public:
	AShadowGodsEnemy_PirateGunner();
};

/** A warehouse smuggler: quick, fragile, knife in hand. */
UCLASS()
class SHADOWGODS_API AShadowGodsEnemy_Smuggler : public AShadowGodsEnemyCharacterBase
{
	GENERATED_BODY()
public:
	AShadowGodsEnemy_Smuggler();
};

/** A wraith of spoiled lift-gas: drifts, lances from range. */
UCLASS()
class SHADOWGODS_API AShadowGodsEnemy_AetherWraith : public AShadowGodsEnemyCharacterBase
{
	GENERATED_BODY()
public:
	AShadowGodsEnemy_AetherWraith();
};

/** Iron Mags, the Gilded Gull's champion: a fast duellist with a long lunge. */
UCLASS()
class SHADOWGODS_API AShadowGodsEnemy_Duelist : public AShadowGodsEnemyCharacterBase
{
	GENERATED_BODY()
public:
	AShadowGodsEnemy_Duelist();
};

/** Captain Sorrel Vex of the Black Gannet: Galeport's boss - sabre sweeps and a blunderbuss. */
UCLASS()
class SHADOWGODS_API AShadowGodsEnemy_PirateLord : public AShadowGodsEnemyCharacterBase
{
	GENERATED_BODY()
public:
	AShadowGodsEnemy_PirateLord();
};
