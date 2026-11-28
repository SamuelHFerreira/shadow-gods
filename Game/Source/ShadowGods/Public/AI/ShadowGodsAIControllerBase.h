#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "ShadowGodsAIControllerBase.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Sight;
class UBehaviorTree;
class AShadowGodsCharacterBase;
class AShadowGodsEnemyCharacterBase;

UENUM(BlueprintType)
enum class EShadowGodsAIState : uint8
{
	Idle,
	Engaged,
	Attacking,
	Recovering,
	ReturningHome
};

/**
 * Base AI controller for every enemy archetype.
 *
 * If BehaviorTreeAsset is set it runs that tree (Game/Docs/behavior-trees-spec.md describes the
 * Blackboard keys TargetActor/IsEngaged it keeps up to date). Otherwise a native combat brain
 * drives the enemy, so the vertical slice needs no authored AI assets:
 *   Idle -> notice a visible player within AggroRadius (or whoever hits it)
 *   Engaged -> close in (melee) or hold PreferredRange (casters); pick an in-range attack and
 *              start it once the target's attack token is free (difficulty's MaxSimultaneousAttackers)
 *   Attacking -> the ability owns the timing (telegraphed wind-up, hit, recovery)
 *   Recovering -> a short random pause, so there is a window to punish
 *   ReturningHome -> leashed or target lost: walk home and fully heal (Souls-like reset)
 */
UCLASS()
class SHADOWGODS_API AShadowGodsAIControllerBase : public AAIController
{
	GENERATED_BODY()

public:
	AShadowGodsAIControllerBase();

	virtual void OnPossess(APawn* InPawn) override;
	virtual void Tick(float DeltaSeconds) override;

	/**
	 * Drops the current target and walks home. bHealOnArrival restores full health once home - the
	 * Souls-like reset after the player dies. A leashed boss keeps its wounds, so kiting it out of
	 * its arena doesn't undo the fight.
	 */
	void ResetAggro(bool bHealOnArrival = true);

	/** Engage Target immediately (e.g. it hit us from outside our sight cone). */
	void EngageTarget(AShadowGodsCharacterBase* NewTarget);

	UFUNCTION(BlueprintPure, Category = "ShadowGods|AI")
	EShadowGodsAIState GetBrainState() const { return BrainState; }

	AShadowGodsCharacterBase* GetCurrentTarget() const { return Target.Get(); }

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|AI")
	TObjectPtr<UBehaviorTree> BehaviorTreeAsset;

	// Perception uses AAIController's inherited PerceptionComponent member (redeclaring it here
	// is a UHT "shadowing is not allowed" error).

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|AI")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

private:
	UFUNCTION()
	void OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	void HandlePawnDamaged(AShadowGodsCharacterBase* Victim, AActor* DamageInstigator, float Damage);

	void SetEngaged(bool bEngaged, AActor* NewTarget);
	void SetBrainState(EShadowGodsAIState NewState);

	void TickBrain(float DeltaSeconds);
	void TickEngaged(AShadowGodsEnemyCharacterBase* Enemy, AShadowGodsCharacterBase* CurrentTarget);
	AShadowGodsCharacterBase* FindVisibleTarget(const AShadowGodsEnemyCharacterBase* Enemy) const;
	bool HasLineOfSight(const AActor* Other) const;
	bool TryStartAttack(AShadowGodsEnemyCharacterBase* Enemy, AShadowGodsCharacterBase* CurrentTarget, float Distance);
	float GetMeleeEngageDistance(const AShadowGodsEnemyCharacterBase* Enemy) const;

	/** Path-finds when a navmesh exists, otherwise steers straight at the goal. */
	void MoveTowards(const FVector& Goal, float AcceptanceRadius);
	void Strafe(const AShadowGodsCharacterBase* Around, float DeltaSeconds);

	TWeakObjectPtr<AShadowGodsCharacterBase> Target;
	EShadowGodsAIState BrainState = EShadowGodsAIState::Idle;
	double StateEnteredAt = 0.0;
	double NextScanTime = 0.0;
	double RecoverUntil = 0.0;
	double NextRepathTime = 0.0;
	float StrafeSign = 1.f;
	bool bUseNativeBrain = true;
	bool bHealWhenHome = true;
};
