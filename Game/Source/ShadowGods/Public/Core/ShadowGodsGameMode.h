#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Core/ShadowGodsDifficulty.h"
#include "ShadowGodsGameMode.generated.h"

class AShadowGodsPlayerState;
class AShadowGodsPlayerController;
class AShadowGodsCharacterBase;
class AShadowGodsEnemyCharacterBase;

/**
 * AGameModeBase (not AGameMode) - this is a persistent open-world action-RPG, not a round-based
 * game, so AGameMode's match-state machine has nothing to model here.
 *
 * Session options (URL "?key=value" or command line "-key=value"):
 *   difficulty=easy|normal|hard   race=Race_*   class=Class_*   seed=<int> (deterministic AI rolls)
 *   skipmenu                      start straight away as the given/default race and class
 * Without race/class (and without -autoplay/-skipmenu) players get the start menu.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AShadowGodsGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	EShadowGodsDifficulty GetDifficulty() const { return Difficulty; }

	/** Changes difficulty for the whole session; living enemies are re-scaled. */
	void SetDifficulty(EShadowGodsDifficulty NewDifficulty);

	/** Applies race/class, quests, starting gold and potions. Called from the start menu or automatically. */
	void InitializePlayerCharacter(AShadowGodsPlayerController* Controller, FName RaceID, FName ClassID);

	void HandleEnemyKilled(AShadowGodsEnemyCharacterBase* Enemy, AActor* Killer);
	void HandlePlayerDied(AShadowGodsCharacterBase* PlayerCharacter, AActor* Killer);

	/** Shrine checkpoint: full heal, potion refill, respawn point; nearby enemies reset. */
	void RestAtShrine(AShadowGodsPlayerState* PlayerState, FName RespawnPointID);

	/** Tops potions up to the difficulty's free refill. */
	void RefillPotions(AShadowGodsPlayerState* PlayerState) const;

	/**
	 * Limits how many enemies attack the same player at once (difficulty's MaxSimultaneousAttackers).
	 * Returns true if Attacker may start an attack on Target now.
	 */
	bool RequestAttackToken(AActor* Target, AController* Attacker);

	static constexpr int32 StartingCurrency = 30;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Respawn")
	float RespawnDelaySeconds = 4.f;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Character")
	FName DefaultRaceID = TEXT("Race_Human");

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Character")
	FName DefaultClassID = TEXT("Class_Warrior");

private:
	void RespawnPlayer(TWeakObjectPtr<AController> Controller);
	FVector GetRespawnLocation(const AShadowGodsPlayerState* PlayerState) const;
	static FString GetSessionOption(const FString& Options, const TCHAR* Key);

	EShadowGodsDifficulty Difficulty = EShadowGodsDifficulty::Normal;
	bool bSkipMenu = false;

	TMap<TWeakObjectPtr<AActor>, TArray<TWeakObjectPtr<AController>>> AttackTokens;
};
