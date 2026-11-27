#include "AI/ShadowGodsAIControllerBase.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "ShadowGodsGameplayTags.h"

namespace ShadowGodsAIBlackboardKeys
{
	static const FName TargetActor(TEXT("TargetActor"));
	static const FName IsEngaged(TEXT("IsEngaged"));
}

AShadowGodsAIControllerBase::AShadowGodsAIControllerBase()
{
	PerceptionComponent = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("PerceptionComponent"));
	SetPerceptionComponent(*PerceptionComponent);

	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = 1500.f;
	SightConfig->LoseSightRadius = 2000.f;
	SightConfig->PeripheralVisionAngleDegrees = 90.f;
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;

	PerceptionComponent->ConfigureSense(*SightConfig);
	PerceptionComponent->SetDominantSense(SightConfig->GetSenseImplementation());
	PerceptionComponent->OnTargetPerceptionUpdated.AddDynamic(this, &AShadowGodsAIControllerBase::OnTargetPerceptionUpdated);
}

void AShadowGodsAIControllerBase::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (BehaviorTreeAsset)
	{
		RunBehaviorTree(BehaviorTreeAsset);
	}
}

void AShadowGodsAIControllerBase::OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	// Only player-controlled pawns are aggro targets; enemies otherwise "see" each other because
	// there is no team setup yet and every affiliation is enabled on the sight config.
	const APawn* SensedPawn = Cast<APawn>(Actor);
	if (!SensedPawn || !SensedPawn->IsPlayerControlled())
	{
		return;
	}

	if (Stimulus.WasSuccessfullySensed())
	{
		SetEngaged(true, Actor);
		return;
	}

	// Losing sight of some other player must not drop aggro on the current target.
	const UBlackboardComponent* BB = GetBlackboardComponent();
	if (!BB || BB->GetValueAsObject(ShadowGodsAIBlackboardKeys::TargetActor) == Actor)
	{
		SetEngaged(false, nullptr);
	}
}

void AShadowGodsAIControllerBase::SetEngaged(bool bEngaged, AActor* Target)
{
	if (UBlackboardComponent* BB = GetBlackboardComponent())
	{
		BB->SetValueAsBool(ShadowGodsAIBlackboardKeys::IsEngaged, bEngaged);
		if (bEngaged)
		{
			BB->SetValueAsObject(ShadowGodsAIBlackboardKeys::TargetActor, Target);
		}
		else
		{
			BB->ClearValue(ShadowGodsAIBlackboardKeys::TargetActor);
		}
	}

	const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(GetPawn());
	UAbilitySystemComponent* ASC = AbilityInterface ? AbilityInterface->GetAbilitySystemComponent() : nullptr;
	if (!ASC)
	{
		return;
	}

	// Set (not add) counts: perception fires repeatedly, and Add would stack counts so a single
	// Remove never cleared the tag. UE 5.8 removed Add/RemoveReplicatedLooseGameplayTag; the
	// replicated variant is the EGameplayTagReplicationState parameter.
	ASC->SetLooseGameplayTagCount(ShadowGodsGameplayTags::Combat_AggroState_Engaged, bEngaged ? 1 : 0, EGameplayTagReplicationState::TagOnly);
	ASC->SetLooseGameplayTagCount(ShadowGodsGameplayTags::Combat_AggroState_Idle, bEngaged ? 0 : 1, EGameplayTagReplicationState::TagOnly);
}
