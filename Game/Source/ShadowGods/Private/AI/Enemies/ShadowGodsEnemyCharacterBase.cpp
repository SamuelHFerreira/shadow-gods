#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ShadowGodsGameplayTags.h"
#include "AI/ShadowGodsAIControllerBase.h"

AShadowGodsEnemyCharacterBase::AShadowGodsEnemyCharacterBase()
{
	// Without this, enemies were possessed by the engine's default AAIController, so the
	// behavior tree and sight perception in AShadowGodsAIControllerBase never ran. Per-archetype
	// Blueprints can still override AIControllerClass with a subclass that sets BehaviorTreeAsset.
	AIControllerClass = AShadowGodsAIControllerBase::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void AShadowGodsEnemyCharacterBase::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority() || !AbilitySystemComponent)
	{
		return;
	}

	if (DefaultAttributesEffect)
	{
		const FGameplayEffectContextHandle ContextHandle = AbilitySystemComponent->MakeEffectContext();
		AbilitySystemComponent->BP_ApplyGameplayEffectToSelf(DefaultAttributesEffect, 1, ContextHandle);
	}

	AbilitySystemComponent->RegisterGameplayTagEvent(ShadowGodsGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(this, &AShadowGodsEnemyCharacterBase::HandleDeathTagChanged);
}

void AShadowGodsEnemyCharacterBase::HandleDeathTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (NewCount <= 0)
	{
		return;
	}

	// No death animation/ragdoll/loot-drop flow this phase (see GDD non-goals) - just stop the
	// corpse from moving or being hittable so combat doesn't feel broken in the meantime.
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->DisableMovement();
	}
	SetActorEnableCollision(false);
}
