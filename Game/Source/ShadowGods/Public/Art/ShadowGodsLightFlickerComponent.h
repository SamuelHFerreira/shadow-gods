#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ShadowGodsLightFlickerComponent.generated.h"

class ULightComponent;

/** Makes a fire's light breathe: smooth noise plus a faster flutter around its base intensity. */
UCLASS()
class SHADOWGODS_API UShadowGodsLightFlickerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShadowGodsLightFlickerComponent();

	void Setup(ULightComponent* InLight, float InStrength = 0.25f);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<ULightComponent> Light;

	float BaseIntensity = 0.f;
	float Strength = 0.25f;
	float Phase = 0.f;
	float Time = 0.f;
};
