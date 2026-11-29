#include "Art/ShadowGodsWorldEventToggleComponent.h"
#include "Components/LightComponent.h"
#include "Components/SceneComponent.h"
#include "Core/ShadowGodsGameState.h"
#include "Engine/World.h"

UShadowGodsWorldEventToggleComponent::UShadowGodsWorldEventToggleComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.5f;
}

void UShadowGodsWorldEventToggleComponent::BeginPlay()
{
	Super::BeginPlay();
	Apply(false);
}

void UShadowGodsWorldEventToggleComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const UWorld* World = GetWorld();
	const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
	const bool bNow = GameState && EventTag.IsValid() && GameState->WorldStateTags.HasTagExact(EventTag);
	if (!bApplied || bNow != bActive)
	{
		Apply(bNow);
	}
}

void UShadowGodsWorldEventToggleComponent::Apply(bool bInActive)
{
	bActive = bInActive;
	bApplied = true;
	auto Set = [](const TArray<TWeakObjectPtr<USceneComponent>>& Components, bool bVisible)
	{
		for (const TWeakObjectPtr<USceneComponent>& Component : Components)
		{
			if (USceneComponent* Scene = Component.Get())
			{
				Scene->SetVisibility(bVisible, true);
				if (ULightComponent* Light = Cast<ULightComponent>(Scene))
				{
					Light->SetActive(bVisible);
				}
			}
		}
	};
	Set(Shown, bActive);
	Set(Hidden, !bActive);
}
