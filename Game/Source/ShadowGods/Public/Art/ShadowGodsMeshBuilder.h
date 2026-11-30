#pragma once

#include "CoreMinimal.h"

class UProceduralMeshComponent;
class UMaterialInterface;

/**
 * Builds procedural meshes for the art layer (see UShadowGodsArtSubsystem). Positions and UVs are
 * in centimetres - the ShadowGodsArt surface materials divide UVs by their texture's real-world
 * tile size - and each surface name becomes one mesh section. Triangles are oriented from an
 * outward hint, and tangents are derived from the UVs on Commit, so normal maps light correctly on
 * every shape. Everything added is transformed by the current transform (SetTransform).
 */
class SHADOWGODS_API FShadowGodsMeshBuilder
{
public:
	explicit FShadowGodsMeshBuilder(int32 Seed = 0) : Random(Seed) {}

	void SetTransform(const FTransform& InTransform) { Current = InTransform; }
	void ResetTransform() { Current = FTransform::Identity; }
	const FTransform& GetTransform() const { return Current; }
	FRandomStream& GetRandom() { return Random; }

	/** A flat quad; P0..P3 go around its edge. UVs project onto the quad's plane, V running down Up. */
	void AddQuad(FName Surface, const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, const FVector& OutwardHint);

	/** A box centred at Center (current space). Faces in SkipFaces (bit per face: +X -X +Y -Y +Z -Z) are left out. */
	void AddBox(FName Surface, const FVector& Center, const FVector& HalfExtent, uint8 SkipFaces = 0);

	/** A box whose corners are nudged randomly by up to Roughness cm (rough-cut stone, crooked boards). */
	void AddRoughBox(FName Surface, const FVector& Center, const FVector& HalfExtent, float Roughness);

	/** A tapered cylinder along +Z from Base; Jitter randomly displaces the rings radially (cm). */
	void AddCylinder(FName Surface, const FVector& Base, float BottomRadius, float TopRadius, float Height, int32 Sides, bool bCapBottom, bool bCapTop, float Jitter = 0.f, int32 Rings = 1);

	/** A cone from a circular base to a tip (spikes, horn tips, spires). */
	void AddCone(FName Surface, const FVector& Base, const FVector& Tip, float Radius, int32 Sides);

	/** A smooth tube through Points (branches, roots, horns, staffs). Radii has one entry per point. */
	void AddTube(FName Surface, const TArray<FVector>& Points, const TArray<float>& Radii, int32 Sides, bool bCapEnds = true);

	/**
	 * A noisy ellipsoid (rocks, canopy clumps, mounds). Subdivisions 0..4; noise displaces along the
	 * normal. UVs: each face projects on its own dominant axis (fine for small shapes), or with
	 * bWrapUV a continuous wrap around the vertical axis - no seams between faces, for big shapes.
	 */
	void AddBlob(FName Surface, const FVector& Center, const FVector& Radii, int32 Subdivisions, float NoiseAmplitude, float NoiseFrequency, float FlattenBottom = -1.f, bool bWrapUV = false);

	/** A gable roof over a Length (X) x Width (Y) footprint at Base, ridge Height above it, slabs Thickness thick. */
	void AddGableRoof(FName RoofSurface, FName GableSurface, const FVector& Base, float Length, float Width, float Height, float Overhang, float Thickness);

	/** A convex outline in the XY plane, extruded symmetrically along Z (shields, blades, tablets). */
	void AddExtrudedPolygon(FName Surface, const TArray<FVector2D>& Outline, float Thickness, float BevelInset = 0.f);

	/** A rectangular beam between two points (Depth defaults to Thickness). */
	void AddBeam(FName Surface, const FVector& From, const FVector& To, float Thickness, float Depth = -1.f);

	/** A box rotated about its own centre; Roughness > 0 makes it a rough box. */
	void AddOrientedBox(FName Surface, const FVector& Center, const FRotator& Rotation, const FVector& HalfExtent, float Roughness = 0.f);

	/** A sword along +Z: blade from -Buried to Length - Buried (pointed at the bottom), guard, grip and pommel. */
	void AddBlade(FName BladeSurface, FName GripSurface, float Length, float Width, float Buried = 0.f);

	/**
	 * A height-field grid in the XY plane with a per-vertex colour (terrain layer weights). Cells
	 * wholly inside Hole are left out (a finer grid covers them).
	 */
	void AddGrid(FName Surface, const FVector2D& Min, const FVector2D& Max, int32 CellsX, int32 CellsY,
		TFunctionRef<float(const FVector2D&)> Height, TFunctionRef<FColor(const FVector2D&)> Color, const FBox2D* Hole = nullptr);

	bool IsEmpty() const { return Sections.Num() == 0; }
	int32 NumTriangles() const;

	/** The box round everything added so far (in the space the vertices were added to). */
	FBox GetBounds() const;

	/** Creates one section per surface on Mesh, computing tangents from the UVs; bCollision gives the sections collision. */
	void Commit(UProceduralMeshComponent* Mesh, TFunctionRef<UMaterialInterface*(FName)> MaterialFor, bool bCollision = false) const;

private:
	struct FSection
	{
		TArray<FVector> Vertices;
		TArray<int32> Triangles;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FColor> Colors;
	};

	FSection& Section(FName Surface);
	int32 AddVertex(FSection& Target, const FVector& Position, const FVector& Normal, const FVector2D& UV, const FColor& Color = FColor::White);
	/** Adds triangle (A, B, C) wound so its front faces along OutwardHint. */
	static void AddTriangle(FSection& Target, int32 A, int32 B, int32 C, const FVector& OutwardHint);
	/** UVs for a point on a smooth surface: planar projection on the dominant axis of its normal. */
	static FVector2D ProjectUV(const FVector& Position, const FVector& Normal);

	FVector ToSpace(const FVector& Local) const { return Current.TransformPosition(Local); }
	FVector ToSpaceDirection(const FVector& Local) const { return Current.TransformVectorNoScale(Local).GetSafeNormal(); }

	TMap<FName, FSection> Sections;
	TArray<FName> SectionOrder;
	FTransform Current = FTransform::Identity;
	FRandomStream Random;
};
