#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "ShadowGodsAIControllerBase.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Sight;
class UBehaviorTree;

/**
 * Base AI controller for every enemy archetype. Runs BehaviorTreeAsset on possession (which
 * auto-initializes the Blackboard from the BT's own BlackboardData) and drives aggro from sight
 * perception - see Game/Docs/behavior-trees-spec.md for the Blackboard keys (TargetActor,
 * IsEngaged) and node-by-node tree specs the actual .uasset Behavior Trees should implement
 * (those are visual editor assets and must be authored in-engine, not from text).
 */
UCLASS()
class SHADOWGODS_API AShadowGodsAIControllerBase : public AAIController
{
	GENERATED_BODY()

public:
	AShadowGodsAIControllerBase();

	virtual void OnPossess(APawn* InPawn) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|AI")
	TObjectPtr<UBehaviorTree> BehaviorTreeAsset;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|AI")
	TObjectPtr<UAIPerceptionComponent> PerceptionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|AI")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

private:
	UFUNCTION()
	void OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);
};
