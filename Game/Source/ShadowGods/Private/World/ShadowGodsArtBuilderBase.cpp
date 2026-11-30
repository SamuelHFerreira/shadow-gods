#include "World/ShadowGodsArtBuilderBase.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Art/ShadowGodsLightFlickerComponent.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "Audio/ShadowGodsAudioSubsystem.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"

FShadowGodsArtBuilderBase::FShadowGodsArtBuilderBase(UWorld& InWorld, UShadowGodsArtSubsystem& InArt, const FTransform& InFrame)
	: World(InWorld)
	, Art(InArt)
	, SiteFrame(InFrame)
	, bIdentityFrame(InFrame.Equals(FTransform::Identity, 0.0))
{
}

AActor* FShadowGodsArtBuilderBase::Spawn(const FShadowGodsMeshBuilder& Builder, const TCHAR* Label, bool bMovable, bool bCastShadow, const FVector& Offset, float CullDistance, const FVector& Scale)
{
	if (Builder.IsEmpty())
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Name = MakeUniqueObjectName(World.PersistentLevel, AActor::StaticClass(), FName(FString::Printf(TEXT("Art_%s"), Label)));
	AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Actor)
	{
		return nullptr;
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Actor, TEXT("Mesh"));
	Mesh->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(bCastShadow);
	// The root's relative transform is its world transform: the offset in site space, then the frame.
	if (bIdentityFrame)
	{
		Mesh->SetRelativeLocation(Offset);
		Mesh->SetRelativeScale3D(Scale);
	}
	else
	{
		Mesh->SetRelativeTransform(SiteToWorld(FTransform(FQuat::Identity, Offset, Scale)));
	}
	if (CullDistance > 0.f)
	{
		Mesh->SetCullDistance(CullDistance);
	}
	Actor->SetRootComponent(Mesh);
	Mesh->RegisterComponent();
	Builder.Commit(Mesh, [this](FName Surface) { return MaterialFor(Surface); });
	Triangles += Builder.NumTriangles();
	return Actor;
}

UStaticMeshComponent* FShadowGodsArtBuilderBase::SpawnKitProp(UStaticMesh& Mesh, const FTransform& Transform, const TCHAR* Label)
{
	const FTransform Placed = SiteToWorld(Transform);
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Name = MakeUniqueObjectName(World.PersistentLevel, AActor::StaticClass(), FName(FString::Printf(TEXT("Art_%s"), Label)));
	AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), Placed, Params);
	if (!Actor)
	{
		return nullptr;
	}
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Actor, TEXT("Mesh"));
	Component->SetMobility(EComponentMobility::Static);
	Component->SetStaticMesh(&Mesh);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Component->SetCanEverAffectNavigation(false);
	Component->SetGenerateOverlapEvents(false);
	Actor->SetRootComponent(Component);
	Component->SetWorldTransform(Placed);
	Component->RegisterComponent();
	return Component;
}

AActor* FShadowGodsArtBuilderBase::SpawnStaticMesh(UStaticMesh* Mesh, const TCHAR* Label, const FVector& Offset, bool bCastShadow)
{
	if (!Mesh)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Name = MakeUniqueObjectName(World.PersistentLevel, AActor::StaticClass(), FName(FString::Printf(TEXT("Art_%s"), Label)));
	AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Actor)
	{
		return nullptr;
	}
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Actor, TEXT("Mesh"));
	Component->SetMobility(EComponentMobility::Static);
	Component->SetStaticMesh(Mesh);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(bCastShadow);
	Component->SetRelativeLocation(SiteToWorld(Offset));
	Actor->SetRootComponent(Component);
	Component->RegisterComponent();
	return Actor;
}

UMaterialInterface* FShadowGodsArtBuilderBase::MaterialFor(FName Surface)
{
	if (UMaterialInterface** Found = Materials.Find(Surface))
	{
		return *Found;
	}
	UMaterialInterface* Result = Art.ResolveBuilderSurface(Surface);
	Materials.Add(Surface, Result);
	return Result;
}

void FShadowGodsArtBuilderBase::SpawnLight(const FVector& Location, const FLinearColor& Color, float Intensity, float Radius, bool bFlicker, float FireVolume)
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	APointLight* Point = World.SpawnActor<APointLight>(SiteToWorld(Location), FRotator::ZeroRotator, Params);
	if (!Point)
	{
		return;
	}
	UPointLightComponent* Light = Cast<UPointLightComponent>(Point->GetLightComponent());
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetLightColor(Color);
	Light->SetIntensity(Intensity);
	Light->SetAttenuationRadius(Radius);
	Light->SetCastShadows(false);
	if (bFlicker)
	{
		UShadowGodsLightFlickerComponent* Flicker = NewObject<UShadowGodsLightFlickerComponent>(Point);
		Flicker->RegisterComponent();
		Flicker->Setup(Light);
	}
	if (FireVolume > 0.f)
	{
		if (UShadowGodsAudioSubsystem* Audio = UShadowGodsAudioSubsystem::Get(&World))
		{
			Audio->AttachLoop(Point->GetRootComponent(), TEXT("Loop_Fire"), FireVolume);
		}
	}
}
