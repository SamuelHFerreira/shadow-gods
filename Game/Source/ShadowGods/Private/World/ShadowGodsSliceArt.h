#pragma once

#include "CoreMinimal.h"
#include "World/ShadowGodsSliceLayout.h"

class AActor;
class FShadowGodsMeshBuilder;
class UMaterialInterface;
class UShadowGodsArtSubsystem;
class UWorld;

/**
 * Dresses the Emberfall Vale blockout with generated meshes and the ShadowGodsArt materials:
 * a blended terrain, rock cliffs instead of boundary walls, half-timbered Millhaven round its
 * gothic citadel, the windmill,
 * the battlefield's graves and broken columns, Thornhollow's gnarled trees, the ruined Duskwatch
 * tower and its cult circle, the barrow's masonry, and the eclipse. Purely visual: every mesh has
 * collision disabled and follows the blockout's footprints (FShadowGodsSliceArtLayout), which keep
 * their collision. Client-side only (see UShadowGodsSliceWorldSubsystem::BuildArt).
 */
class FShadowGodsSliceArt
{
public:
	FShadowGodsSliceArt(UWorld& InWorld, UShadowGodsArtSubsystem& InArt, const FShadowGodsSliceArtLayout& InLayout, const TMap<FName, FVector>& InPointsOfInterest);

	/** Builds everything; returns the number of triangles generated. */
	int32 Build();

private:
	AActor* Spawn(const FShadowGodsMeshBuilder& Builder, const TCHAR* Label, bool bMovable = false, bool bCastShadow = true);
	UMaterialInterface* MaterialFor(FName Surface);
	/** A point light; flickering ones are flames, and FireVolume > 0 gives them a crackling loop. */
	void SpawnLight(const FVector& Location, const FLinearColor& Color, float Intensity, float Radius, bool bFlicker, float FireVolume = 0.f);

	void BuildTerrain();
	void BuildBoundary();
	void BuildMillhaven();
	/** Millhaven's citadel: curtain wall, towers and gatehouse, and the gothic keep within. */
	void BuildCastle();
	void BuildTownArch();
	void BuildSunkenField();
	void BuildThornhollow();
	void BuildDuskwatch();
	void BuildBarrow();
	void BuildSky();

	void AddHouse(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& House, int32 Index);
	void AddTree(FShadowGodsMeshBuilder& Builder, const FVector& Base, float TrunkHeight, float CanopyRadius, int32 Seed, bool bDead);
	void AddGrave(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& Grave, int32 Index);
	void AddBrokenColumn(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& Pillar);
	void AddMasonryWall(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FWall& Wall, bool bCrenellated, bool bRuined);
	void AddBarrel(FShadowGodsMeshBuilder& Builder, const FVector& Base);
	void AddBrazier(FShadowGodsMeshBuilder& Builder, const FVector& Base);
	void AddBanner(FShadowGodsMeshBuilder& Builder, const FVector& Top, float Yaw, float Height, FName Cloth, bool bSigil);

	UWorld& World;
	UShadowGodsArtSubsystem& Art;
	const FShadowGodsSliceArtLayout& Layout;
	const TMap<FName, FVector>& PointsOfInterest;
	TMap<FName, UMaterialInterface*> Materials;
	int32 Triangles = 0;
};
