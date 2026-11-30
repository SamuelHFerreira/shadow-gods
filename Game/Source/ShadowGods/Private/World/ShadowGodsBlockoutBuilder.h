#pragma once

#include "CoreMinimal.h"
#include "UObject/GCObject.h"

class AActor;
class AStaticMeshActor;
class FShadowGodsMeshBuilder;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UWorld;

/**
 * Places one site's blockout: engine basic shapes (cubes, cylinders, spheres, cones) tinted by
 * colour, and generated collision meshes (hills, cliffs). Everything is authored in the site's
 * local coordinates and placed through the site's frame (IShadowGodsContinentSite::GetFrame), so
 * large world coordinates never reach a vertex buffer. The builder records every actor it spawns:
 * the art layer hides them once it replaces their look (their collision stays).
 *
 * Blocks are static and spawned deferred, so mesh, scale and collision are set before the
 * component registers. Movable bases made the server send player positions relative to the floor
 * actor, which each machine spawns on its own - clients couldn't resolve it and ignored every
 * movement correction (found by the multiplayer autoplay test).
 */
class FShadowGodsBlockoutBuilder : public FGCObject
{
public:
	/**
	 * bInBlockoutLook: nothing dresses this site here (no art layer, not a dedicated server), so
	 * purely cosmetic blocks (roofs, canopies) are spawned too.
	 */
	FShadowGodsBlockoutBuilder(UWorld& InWorld, const FTransform& InFrame, bool bInBlockoutLook);

	/** Loads the engine's basic shapes; false (and an error) when they are missing. */
	bool LoadShapes();

	/** A block at Location (site space); with no collision it only matters for the blockout look. */
	AStaticMeshActor* SpawnBlock(UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color, bool bCollision = true);
	/** A block with no collision that only matters for the blockout look (skipped when the art layer dresses the site). */
	AStaticMeshActor* SpawnCosmetic(UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color);
	AStaticMeshActor* SpawnBox(const FVector& Center, const FVector& Size, const FLinearColor& Color, float Yaw = 0.f);
	/** A solid wedge whose top face rises Rise from Foot to Head (raised by Lift: balustrades), from a floor at BaseZ. */
	void SpawnRamp(const FVector2D& Foot, const FVector2D& Head, float HalfWidth, float Rise, float Lift, const FLinearColor& Color, float BaseZ = 0.f);
	/** A wall From -> To (standing on From.Z); false (nothing spawned) when it is too short. */
	bool SpawnWallSegment(const FVector& From, const FVector& To, float Height, float Thickness, const FLinearColor& Color);
	/**
	 * A generated mesh (site space) with complex collision, such as a chunk of hills: Static like
	 * every other floor, casting no shadow, visible only with the blockout look.
	 */
	AActor* SpawnCollisionMesh(const FShadowGodsMeshBuilder& Mesh, const FLinearColor& Color, const TCHAR* ComponentName);

	UMaterialInstanceDynamic* GetColorMaterial(const FLinearColor& Color);

	/** Site space to world space. */
	FVector ToWorld(const FVector& Local) const;
	const FTransform& GetFrame() const { return Frame; }
	UWorld& GetWorld() const { return World; }
	bool IsBlockoutLook() const { return bBlockoutLook; }

	/** Every block and collision mesh placed so far. */
	const TArray<TWeakObjectPtr<AActor>>& GetActors() const { return Actors; }
	/** Hides every block's look (the art layer replaces it); collision and navigation stay. */
	void HideAll();

	UStaticMesh* GetCube() const { return CubeMesh; }
	UStaticMesh* GetCylinder() const { return CylinderMesh; }
	UStaticMesh* GetSphere() const { return SphereMesh; }
	UStaticMesh* GetCone() const { return ConeMesh; }

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("FShadowGodsBlockoutBuilder"); }

private:
	UWorld& World;
	FTransform Frame;
	bool bIdentityFrame = true;
	bool bBlockoutLook = false;

	TArray<TWeakObjectPtr<AActor>> Actors;
	TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> MaterialCache;
	TObjectPtr<UStaticMesh> CubeMesh;
	TObjectPtr<UStaticMesh> CylinderMesh;
	TObjectPtr<UStaticMesh> SphereMesh;
	TObjectPtr<UStaticMesh> ConeMesh;
	TObjectPtr<UMaterialInterface> BaseMaterial;
};
