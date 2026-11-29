#include "Art/ShadowGodsImpactFlash.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace ShadowGodsImpactFlash
{
	const FName EmissiveParameter(TEXT("EmissiveColor"));
	const FName ColorParameter(TEXT("Color"));
}

AShadowGodsImpactFlash::AShadowGodsImpactFlash()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);

	Sparks = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Sparks"));
	Sparks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sparks->SetCastShadow(false);
	Sparks->SetCanEverAffectNavigation(false);
	RootComponent = Sparks;

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flash"));
	Light->SetupAttachment(Sparks);
	Light->SetCastShadows(false);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetAttenuationRadius(220.f);
	Light->SetIntensity(0.f);
}

AShadowGodsImpactFlash* AShadowGodsImpactFlash::SpawnAt(UWorld* World, const FVector& Location, const FVector& Toward, EShadowGodsHitFeedback Kind)
{
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(World);
	if (!World || !Art || !Art->IsAvailable() || Kind == EShadowGodsHitFeedback::Hit)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShadowGodsImpactFlash* Flash = World->SpawnActor<AShadowGodsImpactFlash>(Location, FRotator::ZeroRotator, Params);
	if (Flash)
	{
		Flash->Build(Kind, Toward);
	}
	return Flash;
}

void AShadowGodsImpactFlash::Build(EShadowGodsHitFeedback Kind, const FVector& Toward)
{
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(this);
	UMaterialInterface* Parent = Art ? Art->GetGlow(TEXT("Ember")) : nullptr;
	if (!Parent)
	{
		Destroy();
		return;
	}
	Material = UMaterialInstanceDynamic::Create(Parent, this);
	Material->SetVectorParameterValue(ShadowGodsImpactFlash::ColorParameter, FLinearColor(0.2f, 0.2f, 0.2f));

	int32 Count = 14;
	float Length = 22.f;
	switch (Kind)
	{
	case EShadowGodsHitFeedback::PerfectBlock:
		Color = FLinearColor(30.f, 24.f, 12.f);
		PeakLight = 14.f;
		Count = 26;
		Length = 34.f;
		Lifetime = 0.32f;
		break;
	case EShadowGodsHitFeedback::GuardBreak:
		Color = FLinearColor(24.f, 6.f, 1.f);
		PeakLight = 10.f;
		Count = 30;
		Length = 30.f;
		Lifetime = 0.35f;
		break;
	case EShadowGodsHitFeedback::Blocked:
	default:
		Color = FLinearColor(16.f, 7.f, 1.5f);
		PeakLight = 5.f;
		break;
	}
	Light->SetLightColor(FLinearColor(Color.R, Color.G, Color.B).GetClamped(0.f, 1.f) * 0.5f + FLinearColor(0.5f, 0.35f, 0.15f));

	// Thin streaks in a cone opening back towards the attacker.
	const FVector Axis = Toward.IsNearlyZero() ? FVector::UpVector : Toward.GetSafeNormal();
	FShadowGodsMeshBuilder Builder(static_cast<int32>(GetUniqueID()));
	FRandomStream Random(static_cast<int32>(GetUniqueID()));
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Direction = (Random.VRandCone(Axis, FMath::DegreesToRadians(75.f)) + FVector(0.f, 0.f, 0.25f)).GetSafeNormal();
		const float Start = Random.FRandRange(1.f, 5.f);
		const float End = Start + Length * Random.FRandRange(0.35f, 1.f);
		Builder.AddBeam(TEXT("Spark"), Direction * Start, Direction * End, Random.FRandRange(0.35f, 0.8f));
	}
	Builder.Commit(Sparks, [this](FName) -> UMaterialInterface* { return Material; });
	Sparks->SetRelativeScale3D(FVector(0.6f));
	// The flash sits a little towards the attacker, off the shield's surface.
	Light->SetRelativeLocation(Axis * 30.f);
}

void AShadowGodsImpactFlash::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float T = FMath::Clamp(Age / Lifetime, 0.f, 1.f);
	const float Fade = FMath::Square(1.f - T);
	Sparks->SetRelativeScale3D(FVector(0.6f + 1.4f * FMath::Sqrt(T)));
	if (Material)
	{
		Material->SetVectorParameterValue(ShadowGodsImpactFlash::EmissiveParameter, Color * Fade);
	}
	Light->SetIntensity(PeakLight * Fade * (1.f - T));
	if (T >= 1.f)
	{
		Destroy();
	}
}
