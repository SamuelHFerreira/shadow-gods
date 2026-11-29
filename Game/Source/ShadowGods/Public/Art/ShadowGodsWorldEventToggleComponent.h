#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "ShadowGodsWorldEventToggleComponent.generated.h"

/**
 * Switches parts of the level art when a world event happens (AShadowGodsGameState::WorldStateTags,
 * replicated, so every machine sees it): the Shown components appear and the Hidden ones vanish once
 * EventTag is set - Galeport's beacon blazes up when its lens is relit. Polls twice a second.
 */
UCLASS(ClassGroup = (ShadowGods))
class SHADOWGODS_API UShadowGodsWorldEventToggleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShadowGodsWorldEventToggleComponent();

	FGameplayTag EventTag;
	TArray<TWeakObjectPtr<USceneComponent>> Shown;
	TArray<TWeakObjectPtr<USceneComponent>> Hidden;

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void Apply(bool bActive);

	bool bApplied = false;
	bool bActive = false;
};
