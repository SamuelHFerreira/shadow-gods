#include "World/ShadowGodsBlockoutBuilder.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "ShadowGods.h"

FShadowGodsBlockoutBuilder::FShadowGodsBlockoutBuilder(UWorld& InWorld, const FTransform& InFrame, bool bInBlockoutLook)
	: World(InWorld)
	, Frame(InFrame)
	, bIdentityFrame(InFrame.Equals(FTransform::Identity, 0.0))
	, bBlockoutLook(bInBlockoutLook)
{
}

bool FShadowGodsBlockoutBuilder::LoadShapes()
{
	CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	ConeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	BaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!CubeMesh || !CylinderMesh || !SphereMesh || !ConeMesh)
	{
		UE_LOG(LogShadowGods, Error, TEXT("Slice builder: engine basic shapes are missing; cannot build the vertical slice."));
		return false;
	}
	return true;
}

void FShadowGodsBlockoutBuilder::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObjects(MaterialCache);
	Collector.AddReferencedObject(CubeMesh);
	Collector.AddReferencedObject(CylinderMesh);
	Collector.AddReferencedObject(SphereMesh);
	Collector.AddReferencedObject(ConeMesh);
	Collector.AddReferencedObject(BaseMaterial);
}

FVector FShadowGodsBlockoutBuilder::ToWorld(const FVector& Local) const
{
	return bIdentityFrame ? Local : Frame.TransformPosition(Local);
}

UMaterialInstanceDynamic* FShadowGodsBlockoutBuilder::GetColorMaterial(const FLinearColor& Color)
{
	if (!BaseMaterial || World.GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}

	const uint32 Key = Color.ToFColor(true).ToPackedARGB();
	if (TObjectPtr<UMaterialInstanceDynamic>* Found = MaterialCache.Find(Key))
	{
		return *Found;
	}

	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMaterial, &World);
	Material->SetVectorParameterValue(TEXT("Color"), Color);
	MaterialCache.Add(Key, Material);
	return Material;
}

AStaticMeshActor* FShadowGodsBlockoutBuilder::SpawnBlock(UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color, bool bCollision)
{
	const FTransform Local(Rotation, Location, Scale);
	const FTransform Transform = bIdentityFrame ? Local : Local * Frame;
	AStaticMeshActor* Actor = World.SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Actor)
	{
		return nullptr;
	}

	UStaticMeshComponent* Component = Actor->GetStaticMeshComponent();
	// Once the world has begun play, a registered static component refuses a new mesh: a site built
	// late (the Proving, a continent on arrival) sets its blocks up unregistered.
	const bool bReregister = World.HasBegunPlay() && Component->IsRegistered();
	if (bReregister)
	{
		Component->UnregisterComponent();
	}
	Component->SetMobility(EComponentMobility::Static);
	Component->SetStaticMesh(Mesh);
	if (UMaterialInstanceDynamic* Material = GetColorMaterial(Color))
	{
		Component->SetMaterial(0, Material);
	}
	if (!bCollision)
	{
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
	}
	if (bReregister)
	{
		Component->RegisterComponent();
	}
	Actor->SetFlags(RF_Transient);
	Actor->FinishSpawning(Transform);
	if (bReregister && !bCollision)
	{
		// ...and a late cosmetic block keeps no collision once spawned.
		Actor->SetActorEnableCollision(false);
	}
	Actors.Add(Actor);
	return Actor;
}

AStaticMeshActor* FShadowGodsBlockoutBuilder::SpawnCosmetic(UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color)
{
	return bBlockoutLook ? SpawnBlock(Mesh, Location, Rotation, Scale, Color, false) : nullptr;
}

AStaticMeshActor* FShadowGodsBlockoutBuilder::SpawnBox(const FVector& Center, const FVector& Size, const FLinearColor& Color, float Yaw)
{
	// The engine cube is 100 cm with its pivot at the centre.
	return SpawnBlock(CubeMesh, Center, FRotator(0.f, Yaw, 0.f), Size / 100.f, Color);
}

bool FShadowGodsBlockoutBuilder::SpawnWallSegment(const FVector& From, const FVector& To, float Height, float Thickness, const FLinearColor& Color)
{
	const FVector Delta = To - From;
	const float Length = Delta.Size2D();
	if (Length < 1.f)
	{
		return false;
	}
	const FVector Center = (From + To) * 0.5f + FVector(0.f, 0.f, Height * 0.5f);
	SpawnBox(Center, FVector(Length, Thickness, Height), Color, Delta.Rotation().Yaw);
	return true;
}

void FShadowGodsBlockoutBuilder::SpawnRamp(const FVector2D& Foot, const FVector2D& Head, float HalfWidth, float Rise, float Lift, const FLinearColor& Color, float BaseZ)
{
	// A solid wedge, not a thin slab: with a slab, characters could walk underneath its upper end
	// and get wedged (found by autoplay). The box is thick enough that its underside sits below the
	// ground everywhere; only its top face is exposed. Lift raises the top face (balustrades).
	const FVector2D Delta = Head - Foot;
	const float Run = static_cast<float>(Delta.Size());
	const FVector2D Along = Delta / FMath::Max(Run, 1.f);
	const float Length = FMath::Sqrt(Run * Run + Rise * Rise);
	const float Pitch = FMath::Atan2(Rise, Run);
	const float Thickness = 600.f;
	const FVector SurfaceCenter(FVector2D((Foot + Head) * 0.5f), BaseZ + Rise * 0.5f);
	const FVector SurfaceNormal(-FMath::Sin(Pitch) * Along.X, -FMath::Sin(Pitch) * Along.Y, FMath::Cos(Pitch));
	SpawnBlock(CubeMesh, SurfaceCenter + SurfaceNormal * (Lift - Thickness * 0.5f), FRotator(FMath::RadiansToDegrees(Pitch), FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)), 0.f),
		FVector(Length / 100.f + 0.4f, HalfWidth * 2.f / 100.f, Thickness / 100.f), Color);
}

AActor* FShadowGodsBlockoutBuilder::SpawnCollisionMesh(const FShadowGodsMeshBuilder& Builder, const FLinearColor& Color, const TCHAR* ComponentName)
{
	UMaterialInterface* Material = GetColorMaterial(Color);
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), Frame, Params);
	if (!Actor)
	{
		return nullptr;
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Actor, ComponentName);
	// Static, like every other floor (see SpawnBlock).
	Mesh->SetMobility(EComponentMobility::Static);
	Mesh->bUseComplexAsSimpleCollision = true;
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Mesh->SetCastShadow(false);
	Mesh->SetVisibility(bBlockoutLook);
	Actor->SetRootComponent(Mesh);
	Builder.Commit(Mesh, [Material](FName) { return Material; }, true);
	Mesh->RegisterComponent();
	Actors.Add(Actor);
	return Actor;
}

void FShadowGodsBlockoutBuilder::HideAll()
{
	for (const TWeakObjectPtr<AActor>& Block : Actors)
	{
		if (AActor* Actor = Block.Get())
		{
			Actor->ForEachComponent<UPrimitiveComponent>(false, [](UPrimitiveComponent* Component) { Component->SetVisibility(false); });
		}
	}
}
