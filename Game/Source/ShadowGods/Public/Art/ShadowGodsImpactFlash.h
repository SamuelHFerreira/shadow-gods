#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "ShadowGodsImpactFlash.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UProceduralMeshComponent;

/**
 * A short burst of glowing sparks and a light flash where a blocked hit lands (cosmetic, client
 * side): orange on a block, a bright white-gold ring on a perfect block, a heavy red-orange spray on
 * a guard break. Spawned by UShadowGodsCharacterArtComponent from the replicated hit feedback; it
 * expands, fades and destroys itself in a fraction of a second.
 */
UCLASS(NotPlaceable, Transient)
class SHADOWGODS_API AShadowGodsImpactFlash : public AActor
{
	GENERATED_BODY()

public:
	AShadowGodsImpactFlash();

	/** Spawns a burst at Location, the sparks flying back towards Toward (the attacker). Null without the art plugin. */
	static AShadowGodsImpactFlash* SpawnAt(UWorld* World, const FVector& Location, const FVector& Toward, EShadowGodsHitFeedback Kind);

	virtual void Tick(float DeltaSeconds) override;

private:
	void Build(EShadowGodsHitFeedback Kind, const FVector& Toward);

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Sparks;

	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	FLinearColor Color = FLinearColor::White;
	float PeakLight = 0.f;
	float Lifetime = 0.25f;
	float Age = 0.f;
};
