#include "Art/ShadowGodsLightFlickerComponent.h"
#include "Components/LightComponent.h"

UShadowGodsLightFlickerComponent::UShadowGodsLightFlickerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 1.f / 30.f;
}

void UShadowGodsLightFlickerComponent::Setup(ULightComponent* InLight, float InStrength)
{
	Light = InLight;
	BaseIntensity = InLight ? InLight->Intensity : 0.f;
	Strength = InStrength;
	Phase = FMath::FRandRange(0.f, 100.f);
}

void UShadowGodsLightFlickerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Light)
	{
		return;
	}
	Time += DeltaTime;
	const float Slow = FMath::PerlinNoise1D(Time * 2.3f + Phase);
	const float Fast = FMath::Sin(Time * 21.f + Phase) * 0.3f;
	Light->SetIntensity(BaseIntensity * FMath::Max(0.2f, 1.f + Strength * (Slow + Fast)));
}
