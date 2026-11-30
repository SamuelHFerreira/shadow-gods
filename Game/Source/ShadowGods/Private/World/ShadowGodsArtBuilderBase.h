#pragma once

#include "CoreMinimal.h"

class AActor;
class FShadowGodsMeshBuilder;
class UMaterialInterface;
class UShadowGodsArtSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
class UWorld;

/**
 * What every site's art builder spawns with (FShadowGodsSliceArt for Valcrest, FShadowGodsArt_<C>
 * for the continents): generated meshes, the art plugin's static meshes and kit props, point
 * lights, and the plugin's surfaces by name (Game/Tools/art/generate_textures.py). Everything is
 * placed in the site's space through its frame (IShadowGodsContinentSite::GetFrame) and is purely
 * visual: no collision, never affecting navigation. Client-side only.
 */
class FShadowGodsArtBuilderBase
{
public:
	FShadowGodsArtBuilderBase(UWorld& InWorld, UShadowGodsArtSubsystem& InArt, const FTransform& InFrame = FTransform::Identity);
	virtual ~FShadowGodsArtBuilderBase() = default;

	/** Triangles generated so far. */
	int32 GetTriangles() const { return Triangles; }

protected:
	/** Spawns the builder's mesh; Offset moves it, CullDistance > 0 hides it beyond that range, Scale scales it about Offset. */
	AActor* Spawn(const FShadowGodsMeshBuilder& Builder, const TCHAR* Label, bool bMovable = false, bool bCastShadow = true, const FVector& Offset = FVector::ZeroVector, float CullDistance = 0.f, const FVector& Scale = FVector::OneVector);
	/** Spawns a static mesh from the art plugin (no collision, static) at Offset. */
	AActor* SpawnStaticMesh(UStaticMesh* Mesh, const TCHAR* Label, const FVector& Offset = FVector::ZeroVector, bool bCastShadow = true);
	/** A static mesh from the art plugin at Transform (site space): no collision, never moves. */
	UStaticMeshComponent* SpawnKitProp(UStaticMesh& Mesh, const FTransform& Transform, const TCHAR* Label);
	UMaterialInterface* MaterialFor(FName Surface);
	/** A point light; flickering ones are flames, and FireVolume > 0 gives them a crackling loop. */
	void SpawnLight(const FVector& Location, const FLinearColor& Color, float Intensity, float Radius, bool bFlicker, float FireVolume = 0.f);

	/** Site space to world space. */
	FTransform SiteToWorld(const FTransform& Local) const { return bIdentityFrame ? Local : Local * SiteFrame; }
	FVector SiteToWorld(const FVector& Local) const { return bIdentityFrame ? Local : SiteFrame.TransformPosition(Local); }

	UWorld& World;
	UShadowGodsArtSubsystem& Art;
	FTransform SiteFrame;
	bool bIdentityFrame = true;
	TMap<FName, UMaterialInterface*> Materials;
	int32 Triangles = 0;
};
