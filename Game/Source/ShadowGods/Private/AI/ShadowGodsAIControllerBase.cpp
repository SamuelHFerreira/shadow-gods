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
	if (!Actor)
	{
		return;
	}

	const bool bSensed = Stimulus.WasSuccessfullySensed();

	if (UBlackboardComponent* BB = GetBlackboardComponent())
	{
		BB->SetValueAsBool(ShadowGodsAIBlackboardKeys::IsEngaged, bSensed);
		if (bSensed)
		{
			BB->SetValueAsObject(ShadowGodsAIBlackboardKeys::TargetActor, Actor);
		}
	}

	if (APawn* ControlledPawn = GetPawn())
	{
		if (IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(ControlledPawn))
		{
			if (UAbilitySystemComponent* ASC = AbilityInterface->GetAbilitySystemComponent())
			{
				if (bSensed)
				{
					ASC->AddReplicatedLooseGameplayTag(ShadowGodsGameplayTags::Combat_AggroState_Engaged);
					ASC->RemoveReplicatedLooseGameplayTag(ShadowGodsGameplayTags::Combat_AggroState_Idle);
				}
				else
				{
					ASC->RemoveReplicatedLooseGameplayTag(ShadowGodsGameplayTags::Combat_AggroState_Engaged);
					ASC->AddReplicatedLooseGameplayTag(ShadowGodsGameplayTags::Combat_AggroState_Idle);
				}
			}
		}
	}
}
