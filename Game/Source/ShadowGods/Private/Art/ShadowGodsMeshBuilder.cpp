#include "Art/ShadowGodsMeshBuilder.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"

namespace ShadowGodsMeshBuilderPrivate
{
	/**
	 * Unreal's front face for triangle (A, B, C) is the side (C - A) x (B - A) points to (see
	 * UKismetProceduralMeshLibrary::CreateGridMeshTriangles), the opposite of the textbook rule.
	 */
	static constexpr bool bFrontIsCMinusAcrossBMinusA = true;

	FVector AnyPerpendicular(const FVector& Normal)
	{
		const FVector Axis = FMath::Abs(Normal.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector;
		return FVector::CrossProduct(Axis, Normal).GetSafeNormal();
	}
}

FShadowGodsMeshBuilder::FSection& FShadowGodsMeshBuilder::Section(FName Surface)
{
	if (FSection* Existing = Sections.Find(Surface))
	{
		return *Existing;
	}
	SectionOrder.Add(Surface);
	return Sections.Add(Surface);
}

int32 FShadowGodsMeshBuilder::AddVertex(FSection& Target, const FVector& Position, const FVector& Normal, const FVector2D& UV, const FColor& Color)
{
	Target.Vertices.Add(Position);
	Target.Normals.Add(Normal);
	Target.UVs.Add(UV);
	// Vertex colours are SGDE-style masks to M_SG_Surface v2 (R occlusion, G edge wear, B and A
	// spare): the default white would put full edge wear on every builder mesh, so it becomes
	// "no masks", (255, 0, 0, 0). Only AddGrid passes real colours (terrain weights).
	Target.Colors.Add(Color == FColor::White ? FColor(255, 0, 0, 0) : Color);
	return Target.Vertices.Num() - 1;
}

void FShadowGodsMeshBuilder::AddTriangle(FSection& Target, int32 A, int32 B, int32 C, const FVector& OutwardHint)
{
	const FVector& PA = Target.Vertices[A];
	const FVector TextbookNormal = FVector::CrossProduct(Target.Vertices[B] - PA, Target.Vertices[C] - PA);
	const bool bTextbookFacesOut = FVector::DotProduct(TextbookNormal, OutwardHint) >= 0.f;
	// Emit the order whose engine front face points along the hint.
	const bool bSwap = ShadowGodsMeshBuilderPrivate::bFrontIsCMinusAcrossBMinusA ? bTextbookFacesOut : !bTextbookFacesOut;
	Target.Triangles.Add(A);
	Target.Triangles.Add(bSwap ? C : B);
	Target.Triangles.Add(bSwap ? B : C);
}

FVector2D FShadowGodsMeshBuilder::ProjectUV(const FVector& Position, const FVector& Normal)
{
	const FVector Abs = Normal.GetAbs();
	if (Abs.Z >= Abs.X && Abs.Z >= Abs.Y)
	{
		return FVector2D(Position.X, Position.Y);
	}
	if (Abs.X >= Abs.Y)
	{
		return FVector2D(Position.Y, -Position.Z);
	}
	return FVector2D(Position.X, -Position.Z);
}

void FShadowGodsMeshBuilder::AddQuad(FName Surface, const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, const FVector& OutwardHint)
{
	const FVector W[4] = { ToSpace(P0), ToSpace(P1), ToSpace(P2), ToSpace(P3) };
	const FVector Hint = ToSpaceDirection(OutwardHint);
	FVector Normal = FVector::CrossProduct(W[1] - W[0], W[3] - W[0]).GetSafeNormal();
	if (Normal.IsNearlyZero())
	{
		Normal = FVector::CrossProduct(W[2] - W[0], W[1] - W[0]).GetSafeNormal();
	}
	if (FVector::DotProduct(Normal, Hint) < 0.f)
	{
		Normal = -Normal;
	}

	// Walls: U runs horizontally and V down the wall, so textures stand upright. Floors and roofs
	// near horizontal: U along the first edge.
	FVector UAxis, VAxis;
	FVector Up = FVector::UpVector - Normal * Normal.Z;
	if (Up.SizeSquared() < 0.01f)
	{
		UAxis = (W[1] - W[0]).GetSafeNormal();
		if (UAxis.IsNearlyZero())
		{
			UAxis = ShadowGodsMeshBuilderPrivate::AnyPerpendicular(Normal);
		}
		VAxis = FVector::CrossProduct(Normal, UAxis);
	}
	else
	{
		Up.Normalize();
		UAxis = FVector::CrossProduct(Up, Normal).GetSafeNormal();
		VAxis = -Up;
	}

	FSection& Target = Section(Surface);
	int32 Index[4];
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		Index[Corner] = AddVertex(Target, W[Corner], Normal, FVector2D(FVector::DotProduct(W[Corner], UAxis), FVector::DotProduct(W[Corner], VAxis)));
	}
	AddTriangle(Target, Index[0], Index[1], Index[2], Normal);
	AddTriangle(Target, Index[0], Index[2], Index[3], Normal);
}

void FShadowGodsMeshBuilder::AddBox(FName Surface, const FVector& Center, const FVector& HalfExtent, uint8 SkipFaces)
{
	auto C = [&](float SX, float SY, float SZ) { return Center + HalfExtent * FVector(SX, SY, SZ); };
	if (!(SkipFaces & 1))  { AddQuad(Surface, C(1, -1, -1), C(1, 1, -1), C(1, 1, 1), C(1, -1, 1), FVector(1, 0, 0)); }
	if (!(SkipFaces & 2))  { AddQuad(Surface, C(-1, 1, -1), C(-1, -1, -1), C(-1, -1, 1), C(-1, 1, 1), FVector(-1, 0, 0)); }
	if (!(SkipFaces & 4))  { AddQuad(Surface, C(1, 1, -1), C(-1, 1, -1), C(-1, 1, 1), C(1, 1, 1), FVector(0, 1, 0)); }
	if (!(SkipFaces & 8))  { AddQuad(Surface, C(-1, -1, -1), C(1, -1, -1), C(1, -1, 1), C(-1, -1, 1), FVector(0, -1, 0)); }
	if (!(SkipFaces & 16)) { AddQuad(Surface, C(-1, -1, 1), C(1, -1, 1), C(1, 1, 1), C(-1, 1, 1), FVector(0, 0, 1)); }
	if (!(SkipFaces & 32)) { AddQuad(Surface, C(-1, 1, -1), C(1, 1, -1), C(1, -1, -1), C(-1, -1, -1), FVector(0, 0, -1)); }
}

void FShadowGodsMeshBuilder::AddRoughBox(FName Surface, const FVector& Center, const FVector& HalfExtent, float Roughness)
{
	FVector Corner[8];
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const FVector Sign((Index & 1) ? 1.f : -1.f, (Index & 2) ? 1.f : -1.f, (Index & 4) ? 1.f : -1.f);
		Corner[Index] = Center + HalfExtent * Sign + FVector(Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f)) * Roughness;
	}
	auto At = [&](int32 SX, int32 SY, int32 SZ) { return Corner[(SX > 0 ? 1 : 0) | (SY > 0 ? 2 : 0) | (SZ > 0 ? 4 : 0)]; };
	AddQuad(Surface, At(1, -1, -1), At(1, 1, -1), At(1, 1, 1), At(1, -1, 1), FVector(1, 0, 0));
	AddQuad(Surface, At(-1, 1, -1), At(-1, -1, -1), At(-1, -1, 1), At(-1, 1, 1), FVector(-1, 0, 0));
	AddQuad(Surface, At(1, 1, -1), At(-1, 1, -1), At(-1, 1, 1), At(1, 1, 1), FVector(0, 1, 0));
	AddQuad(Surface, At(-1, -1, -1), At(1, -1, -1), At(1, -1, 1), At(-1, -1, 1), FVector(0, -1, 0));
	AddQuad(Surface, At(-1, -1, 1), At(1, -1, 1), At(1, 1, 1), At(-1, 1, 1), FVector(0, 0, 1));
	AddQuad(Surface, At(-1, 1, -1), At(1, 1, -1), At(1, -1, -1), At(-1, -1, -1), FVector(0, 0, -1));
}

void FShadowGodsMeshBuilder::AddCylinder(FName Surface, const FVector& Base, float BottomRadius, float TopRadius, float Height, int32 Sides, bool bCapBottom, bool bCapTop, float Jitter, int32 Rings)
{
	Sides = FMath::Max(3, Sides);
	Rings = FMath::Max(1, Rings);
	FSection& Target = Section(Surface);
	const float Slope = (BottomRadius - TopRadius) / FMath::Max(Height, 1.f);
	const float MeanRadius = (BottomRadius + TopRadius) * 0.5f;

	TArray<float> Offsets;
	Offsets.SetNum((Rings + 1) * Sides);
	for (float& Offset : Offsets)
	{
		Offset = Jitter > 0.f ? Random.FRandRange(-Jitter, Jitter) : 0.f;
	}

	const int32 First = Target.Vertices.Num();
	for (int32 Ring = 0; Ring <= Rings; ++Ring)
	{
		const float Alpha = static_cast<float>(Ring) / Rings;
		const float Z = Height * Alpha;
		const float Radius = FMath::Lerp(BottomRadius, TopRadius, Alpha);
		for (int32 Side = 0; Side <= Sides; ++Side)
		{
			const float Angle = 2.f * PI * Side / Sides;
			const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			const float R = FMath::Max(0.5f, Radius + Offsets[Ring * Sides + (Side % Sides)]);
			const FVector Local = Base + Radial * R + FVector(0.f, 0.f, Z);
			const FVector LocalNormal = (Radial + FVector(0.f, 0.f, Slope)).GetSafeNormal();
			const FVector World = ToSpace(Local);
			AddVertex(Target, World, ToSpaceDirection(LocalNormal), FVector2D(Angle * MeanRadius, -Z));
		}
	}
	const int32 Stride = Sides + 1;
	for (int32 Ring = 0; Ring < Rings; ++Ring)
	{
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			const int32 A = First + Ring * Stride + Side;
			const int32 B = A + 1;
			const int32 C = A + Stride + 1;
			const int32 D = A + Stride;
			const FVector Hint = Target.Normals[A] + Target.Normals[C];
			AddTriangle(Target, A, B, C, Hint);
			AddTriangle(Target, A, C, D, Hint);
		}
	}

	auto Cap = [&](bool bTop)
	{
		const float Z = bTop ? Height : 0.f;
		const float Radius = bTop ? TopRadius : BottomRadius;
		if (Radius < 0.5f)
		{
			return;
		}
		const FVector LocalNormal(0.f, 0.f, bTop ? 1.f : -1.f);
		const FVector Normal = ToSpaceDirection(LocalNormal);
		const FVector CenterWorld = ToSpace(Base + FVector(0.f, 0.f, Z));
		const int32 Center = AddVertex(Target, CenterWorld, Normal, FVector2D(CenterWorld.X, CenterWorld.Y));
		const int32 RingStart = Target.Vertices.Num();
		const int32 RingIndex = bTop ? Rings : 0;
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			const float Angle = 2.f * PI * Side / Sides;
			const float R = FMath::Max(0.5f, Radius + Offsets[RingIndex * Sides + Side]);
			const FVector World = ToSpace(Base + FVector(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, Z));
			AddVertex(Target, World, Normal, FVector2D(World.X, World.Y));
		}
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			AddTriangle(Target, Center, RingStart + Side, RingStart + (Side + 1) % Sides, Normal);
		}
	};
	if (bCapBottom)
	{
		Cap(false);
	}
	if (bCapTop)
	{
		Cap(true);
	}
}

void FShadowGodsMeshBuilder::AddCone(FName Surface, const FVector& Base, const FVector& Tip, float Radius, int32 Sides)
{
	Sides = FMath::Max(3, Sides);
	FSection& Target = Section(Surface);
	const FVector Axis = (Tip - Base).GetSafeNormal();
	const float Length = FVector::Dist(Base, Tip);
	const FVector X = ShadowGodsMeshBuilderPrivate::AnyPerpendicular(Axis);
	const FVector Y = FVector::CrossProduct(Axis, X);
	const float Slope = Radius / FMath::Max(Length, 1.f);
	for (int32 Side = 0; Side < Sides; ++Side)
	{
		const float A0 = 2.f * PI * Side / Sides;
		const float A1 = 2.f * PI * (Side + 1) / Sides;
		const FVector R0 = X * FMath::Cos(A0) + Y * FMath::Sin(A0);
		const FVector R1 = X * FMath::Cos(A1) + Y * FMath::Sin(A1);
		const FVector N0 = ToSpaceDirection((R0 + Axis * Slope).GetSafeNormal());
		const FVector N1 = ToSpaceDirection((R1 + Axis * Slope).GetSafeNormal());
		const FVector NTip = ToSpaceDirection(((R0 + R1).GetSafeNormal() + Axis * Slope).GetSafeNormal());
		const int32 V0 = AddVertex(Target, ToSpace(Base + R0 * Radius), N0, FVector2D(A0 * Radius, 0.f));
		const int32 V1 = AddVertex(Target, ToSpace(Base + R1 * Radius), N1, FVector2D(A1 * Radius, 0.f));
		const int32 VT = AddVertex(Target, ToSpace(Tip), NTip, FVector2D((A0 + A1) * 0.5f * Radius, -Length));
		AddTriangle(Target, V0, V1, VT, NTip);
	}
}

void FShadowGodsMeshBuilder::AddTube(FName Surface, const TArray<FVector>& Points, const TArray<float>& Radii, int32 Sides, bool bCapEnds)
{
	const int32 Count = Points.Num();
	if (Count < 2 || Radii.Num() != Count)
	{
		return;
	}
	Sides = FMath::Max(3, Sides);
	FSection& Target = Section(Surface);

	// Parallel-transported frames along the path so the tube doesn't twist.
	TArray<FVector> Tangents, Frames;
	Tangents.SetNum(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Prev = Points[FMath::Max(0, Index - 1)];
		const FVector Next = Points[FMath::Min(Count - 1, Index + 1)];
		Tangents[Index] = (Next - Prev).GetSafeNormal();
	}
	Frames.SetNum(Count);
	Frames[0] = ShadowGodsMeshBuilderPrivate::AnyPerpendicular(Tangents[0]);
	for (int32 Index = 1; Index < Count; ++Index)
	{
		const FVector Projected = Frames[Index - 1] - Tangents[Index] * FVector::DotProduct(Frames[Index - 1], Tangents[Index]);
		Frames[Index] = Projected.IsNearlyZero() ? ShadowGodsMeshBuilderPrivate::AnyPerpendicular(Tangents[Index]) : Projected.GetSafeNormal();
	}

	float MeanRadius = 0.f;
	for (float Radius : Radii)
	{
		MeanRadius += Radius / Count;
	}

	const int32 First = Target.Vertices.Num();
	float Distance = 0.f;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (Index > 0)
		{
			Distance += FVector::Dist(Points[Index - 1], Points[Index]);
		}
		const FVector X = Frames[Index];
		const FVector Y = FVector::CrossProduct(Tangents[Index], X);
		for (int32 Side = 0; Side <= Sides; ++Side)
		{
			const float Angle = 2.f * PI * Side / Sides;
			const FVector Radial = X * FMath::Cos(Angle) + Y * FMath::Sin(Angle);
			AddVertex(Target, ToSpace(Points[Index] + Radial * Radii[Index]), ToSpaceDirection(Radial), FVector2D(Angle * MeanRadius, -Distance));
		}
	}
	const int32 Stride = Sides + 1;
	for (int32 Index = 0; Index < Count - 1; ++Index)
	{
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			const int32 A = First + Index * Stride + Side;
			const FVector Hint = Target.Normals[A] + Target.Normals[A + Stride + 1];
			AddTriangle(Target, A, A + 1, A + Stride + 1, Hint);
			AddTriangle(Target, A, A + Stride + 1, A + Stride, Hint);
		}
	}

	if (bCapEnds)
	{
		for (int32 End = 0; End < 2; ++End)
		{
			const int32 Index = End == 0 ? 0 : Count - 1;
			if (Radii[Index] < 0.5f)
			{
				continue;
			}
			const FVector Normal = ToSpaceDirection(End == 0 ? -Tangents[Index] : Tangents[Index]);
			const FVector CenterWorld = ToSpace(Points[Index]);
			const int32 Center = AddVertex(Target, CenterWorld, Normal, ProjectUV(CenterWorld, Normal));
			const int32 RingStart = Target.Vertices.Num();
			const FVector X = Frames[Index];
			const FVector Y = FVector::CrossProduct(Tangents[Index], X);
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				const float Angle = 2.f * PI * Side / Sides;
				const FVector World = ToSpace(Points[Index] + (X * FMath::Cos(Angle) + Y * FMath::Sin(Angle)) * Radii[Index]);
				AddVertex(Target, World, Normal, ProjectUV(World, Normal));
			}
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				AddTriangle(Target, Center, RingStart + Side, RingStart + (Side + 1) % Sides, Normal);
			}
		}
	}
}

void FShadowGodsMeshBuilder::AddBlob(FName Surface, const FVector& Center, const FVector& Radii, int32 Subdivisions, float NoiseAmplitude, float NoiseFrequency, float FlattenBottom, bool bWrapUV)
{
	// Icosphere.
	const float T = (1.f + FMath::Sqrt(5.f)) * 0.5f;
	TArray<FVector> Unit = {
		FVector(-1, T, 0), FVector(1, T, 0), FVector(-1, -T, 0), FVector(1, -T, 0),
		FVector(0, -1, T), FVector(0, 1, T), FVector(0, -1, -T), FVector(0, 1, -T),
		FVector(T, 0, -1), FVector(T, 0, 1), FVector(-T, 0, -1), FVector(-T, 0, 1) };
	for (FVector& Point : Unit)
	{
		Point.Normalize();
	}
	TArray<FIntVector> Faces = {
		{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
		{3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1} };
	for (int32 Level = 0; Level < FMath::Clamp(Subdivisions, 0, 4); ++Level)
	{
		TMap<uint64, int32> Midpoints;
		auto Midpoint = [&](int32 A, int32 B)
		{
			const uint64 Key = (static_cast<uint64>(FMath::Min(A, B)) << 32) | static_cast<uint64>(FMath::Max(A, B));
			if (const int32* Found = Midpoints.Find(Key))
			{
				return *Found;
			}
			const int32 Index = Unit.Add(((Unit[A] + Unit[B]) * 0.5f).GetSafeNormal());
			Midpoints.Add(Key, Index);
			return Index;
		};
		TArray<FIntVector> Next;
		for (const FIntVector& Face : Faces)
		{
			const int32 AB = Midpoint(Face.X, Face.Y);
			const int32 BC = Midpoint(Face.Y, Face.Z);
			const int32 CA = Midpoint(Face.Z, Face.X);
			Next.Add({ Face.X, AB, CA });
			Next.Add({ Face.Y, BC, AB });
			Next.Add({ Face.Z, CA, BC });
			Next.Add({ AB, BC, CA });
		}
		Faces = MoveTemp(Next);
	}

	// Displace, then smooth normals from the displaced faces.
	const FVector NoiseOffset(Random.FRandRange(0.f, 100.f), Random.FRandRange(0.f, 100.f), Random.FRandRange(0.f, 100.f));
	TArray<FVector> Positions;
	Positions.SetNum(Unit.Num());
	for (int32 Index = 0; Index < Unit.Num(); ++Index)
	{
		const FVector Direction = Unit[Index];
		const float Noise = FMath::PerlinNoise3D(Direction * NoiseFrequency + NoiseOffset)
			+ 0.5f * FMath::PerlinNoise3D(Direction * NoiseFrequency * 2.3f + NoiseOffset * 1.7f);
		FVector Local = Direction * (1.f + NoiseAmplitude * Noise) * Radii;
		if (FlattenBottom > -1.f)
		{
			Local.Z = FMath::Max(Local.Z, FlattenBottom * Radii.Z);
		}
		Positions[Index] = ToSpace(Center + Local);
	}
	TArray<FVector> Normals;
	Normals.SetNumZeroed(Unit.Num());
	const FVector CenterWorld = ToSpace(Center);
	for (const FIntVector& Face : Faces)
	{
		FVector FaceNormal = FVector::CrossProduct(Positions[Face.Y] - Positions[Face.X], Positions[Face.Z] - Positions[Face.X]);
		const FVector Outward = (Positions[Face.X] + Positions[Face.Y] + Positions[Face.Z]) / 3.f - CenterWorld;
		if (FVector::DotProduct(FaceNormal, Outward) < 0.f)
		{
			FaceNormal = -FaceNormal;
		}
		Normals[Face.X] += FaceNormal;
		Normals[Face.Y] += FaceNormal;
		Normals[Face.Z] += FaceNormal;
	}
	for (FVector& Normal : Normals)
	{
		Normal.Normalize();
	}

	// Unshared vertices per face: each face either projects on its own dominant axis, or (bWrapUV)
	// wraps continuously around the vertical axis, with the seam fixed up face by face.
	FSection& Target = Section(Surface);
	const float WrapRadius = FMath::Max(1.f, static_cast<float>((Radii.X + Radii.Y) * 0.5f));
	auto Wrap = [&](const FVector& Position)
	{
		const FVector Local = Position - CenterWorld;
		return FVector2D(FMath::Atan2(Local.Y, Local.X) * WrapRadius, -Local.Z);
	};
	for (const FIntVector& Face : Faces)
	{
		const FVector FaceNormal = (Normals[Face.X] + Normals[Face.Y] + Normals[Face.Z]).GetSafeNormal();
		FVector2D UV[3];
		const int32 Corners[3] = { Face.X, Face.Y, Face.Z };
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			UV[Corner] = bWrapUV ? Wrap(Positions[Corners[Corner]]) : ProjectUV(Positions[Corners[Corner]], FaceNormal);
		}
		if (bWrapUV)
		{
			const double Period = 2.0 * PI * WrapRadius;
			const double MaxU = FMath::Max3(UV[0].X, UV[1].X, UV[2].X);
			for (FVector2D& Value : UV)
			{
				if (MaxU - Value.X > Period * 0.5)
				{
					Value.X += Period;
				}
			}
		}
		const int32 A = AddVertex(Target, Positions[Face.X], Normals[Face.X], UV[0]);
		const int32 B = AddVertex(Target, Positions[Face.Y], Normals[Face.Y], UV[1]);
		const int32 C = AddVertex(Target, Positions[Face.Z], Normals[Face.Z], UV[2]);
		AddTriangle(Target, A, B, C, FaceNormal);
	}
}

void FShadowGodsMeshBuilder::AddGableRoof(FName RoofSurface, FName GableSurface, const FVector& Base, float Length, float Width, float Height, float Overhang, float Thickness)
{
	const float HalfL = Length * 0.5f + Overhang;
	const float HalfW = Width * 0.5f;
	const float Slope = Height / FMath::Max(HalfW, 1.f);
	const float EaveY = HalfW + Overhang;
	const float EaveZ = -Overhang * Slope;
	const FVector Ridge = Base + FVector(0.f, 0.f, Height);

	for (int32 SideSign = -1; SideSign <= 1; SideSign += 2)
	{
		const FVector Out = FVector(0.f, SideSign * Slope, 1.f).GetSafeNormal();
		const FVector EaveA = Base + FVector(-HalfL, SideSign * EaveY, EaveZ);
		const FVector EaveB = Base + FVector(HalfL, SideSign * EaveY, EaveZ);
		const FVector RidgeA = Ridge + FVector(-HalfL, 0.f, 0.f);
		const FVector RidgeB = Ridge + FVector(HalfL, 0.f, 0.f);
		const FVector Down = -Out * Thickness;
		// Top, underside, eave edge, and the two end edges of this slab.
		AddQuad(RoofSurface, EaveA, EaveB, RidgeB, RidgeA, Out);
		AddQuad(RoofSurface, EaveA + Down, RidgeA + Down, RidgeB + Down, EaveB + Down, -Out);
		AddQuad(RoofSurface, EaveA + Down, EaveB + Down, EaveB, EaveA, FVector(0.f, SideSign, -0.3f));
		AddQuad(RoofSurface, EaveA + Down, EaveA, RidgeA, RidgeA + Down, FVector(-1.f, 0.f, 0.f));
		AddQuad(RoofSurface, EaveB, EaveB + Down, RidgeB + Down, RidgeB, FVector(1.f, 0.f, 0.f));
	}

	// Gable end walls (triangles) under the roof, flush with the footprint.
	for (int32 EndSign = -1; EndSign <= 1; EndSign += 2)
	{
		const float X = EndSign * Length * 0.5f;
		const FVector A = Base + FVector(X, -HalfW, 0.f);
		const FVector B = Base + FVector(X, HalfW, 0.f);
		const FVector Top = Base + FVector(X, 0.f, Height - Thickness);
		AddQuad(GableSurface, A, B, Top, Top, FVector(EndSign, 0.f, 0.f));
	}
}

void FShadowGodsMeshBuilder::AddExtrudedPolygon(FName Surface, const TArray<FVector2D>& Outline, float Thickness, float BevelInset)
{
	const int32 Count = Outline.Num();
	if (Count < 3)
	{
		return;
	}
	FVector2D Centroid = FVector2D::ZeroVector;
	for (const FVector2D& Point : Outline)
	{
		Centroid += Point / Count;
	}
	const float Half = Thickness * 0.5f;
	const float EdgeHalf = BevelInset > 0.f ? Half * 0.35f : Half;
	auto Inset = [&](const FVector2D& Point)
	{
		const FVector2D ToCenter = Centroid - Point;
		const float Distance = ToCenter.Size();
		return Distance > BevelInset ? Point + ToCenter / Distance * BevelInset : Centroid;
	};

	for (int32 Face = 0; Face < 2; ++Face)
	{
		const float Sign = Face == 0 ? 1.f : -1.f;
		const FVector Normal(0.f, 0.f, Sign);
		// Flat face (on the inset outline), then the bevel ring down to the edge.
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector2D A = Inset(Outline[Index]);
			const FVector2D B = Inset(Outline[(Index + 1) % Count]);
			AddQuad(Surface, FVector(Centroid, Sign * Half), FVector(A, Sign * Half), FVector(B, Sign * Half), FVector(B, Sign * Half), Normal);
			if (BevelInset > 0.f)
			{
				const FVector2D OA = Outline[Index];
				const FVector2D OB = Outline[(Index + 1) % Count];
				const FVector2D Mid = (OA + OB) * 0.5f - Centroid;
				const FVector Out = FVector(Mid.GetSafeNormal(), Sign * 0.8f).GetSafeNormal();
				AddQuad(Surface, FVector(OA, Sign * EdgeHalf), FVector(OB, Sign * EdgeHalf), FVector(B, Sign * Half), FVector(A, Sign * Half), Out);
			}
		}
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector2D A = Outline[Index];
		const FVector2D B = Outline[(Index + 1) % Count];
		const FVector2D Mid = (A + B) * 0.5f - Centroid;
		AddQuad(Surface, FVector(A, -EdgeHalf), FVector(B, -EdgeHalf), FVector(B, EdgeHalf), FVector(A, EdgeHalf), FVector(Mid.GetSafeNormal(), 0.f));
	}
}

void FShadowGodsMeshBuilder::AddBeam(FName Surface, const FVector& From, const FVector& To, float Thickness, float Depth)
{
	const FVector Delta = To - From;
	const float Length = Delta.Size();
	if (Length < 0.1f)
	{
		return;
	}
	const FTransform Parent = Current;
	Current = FTransform(FRotationMatrix::MakeFromX(Delta / Length).Rotator(), (From + To) * 0.5f) * Parent;
	AddBox(Surface, FVector::ZeroVector, FVector(Length * 0.5f, Thickness * 0.5f, (Depth > 0.f ? Depth : Thickness) * 0.5f));
	Current = Parent;
}

void FShadowGodsMeshBuilder::AddOrientedBox(FName Surface, const FVector& Center, const FRotator& Rotation, const FVector& HalfExtent, float Roughness)
{
	const FTransform Parent = Current;
	Current = FTransform(Rotation, Center) * Parent;
	if (Roughness > 0.f)
	{
		AddRoughBox(Surface, FVector::ZeroVector, HalfExtent, Roughness);
	}
	else
	{
		AddBox(Surface, FVector::ZeroVector, HalfExtent);
	}
	Current = Parent;
}

void FShadowGodsMeshBuilder::AddBlade(FName BladeSurface, FName GripSurface, float Length, float Width, float Buried)
{
	const float W = Width * 0.5f;
	const float Bottom = -Buried;
	const float Top = Length - Buried;
	// Outline in the X-Z plane: outline X -> local Y, outline Y -> local Z, extrusion -> local X.
	const FTransform Parent = Current;
	Current = FTransform(FMatrix(FVector(0.f, 1.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(1.f, 0.f, 0.f), FVector::ZeroVector)) * Parent;
	AddExtrudedPolygon(BladeSurface, { FVector2D(0.f, Bottom - W * 2.5f), FVector2D(W, Bottom), FVector2D(W * 0.85f, Top), FVector2D(-W * 0.85f, Top), FVector2D(-W, Bottom) },
		FMath::Max(1.f, Width * 0.22f), W * 0.55f);
	Current = Parent;
	AddBeam(BladeSurface, FVector(0.f, -W * 3.6f, Top + W * 0.4f), FVector(0.f, W * 3.6f, Top + W * 0.4f), W * 0.8f);
	AddBeam(GripSurface, FVector(0.f, 0.f, Top + W * 0.8f), FVector(0.f, 0.f, Top + W * 0.8f + Length * 0.2f), W * 0.65f);
	AddBlob(BladeSurface, FVector(0.f, 0.f, Top + W * 1.1f + Length * 0.2f), FVector(W * 0.75f), 1, 0.f, 1.f);
}

void FShadowGodsMeshBuilder::AddGrid(FName Surface, const FVector2D& Min, const FVector2D& Max, int32 CellsX, int32 CellsY,
	TFunctionRef<float(const FVector2D&)> Height, TFunctionRef<FColor(const FVector2D&)> Color, const FBox2D* Hole)
{
	CellsX = FMath::Max(1, CellsX);
	CellsY = FMath::Max(1, CellsY);
	FSection& Target = Section(Surface);
	const FVector2D Step((Max.X - Min.X) / CellsX, (Max.Y - Min.Y) / CellsY);
	const int32 First = Target.Vertices.Num();
	for (int32 Y = 0; Y <= CellsY; ++Y)
	{
		for (int32 X = 0; X <= CellsX; ++X)
		{
			const FVector2D Point(Min.X + Step.X * X, Min.Y + Step.Y * Y);
			const float H = Height(Point);
			const float HX = Height(Point + FVector2D(Step.X, 0.f)) - Height(Point - FVector2D(Step.X, 0.f));
			const float HY = Height(Point + FVector2D(0.f, Step.Y)) - Height(Point - FVector2D(0.f, Step.Y));
			const FVector LocalNormal = FVector(-HX / (2.f * Step.X), -HY / (2.f * Step.Y), 1.f).GetSafeNormal();
			const FVector World = ToSpace(FVector(Point, H));
			AddVertex(Target, World, ToSpaceDirection(LocalNormal), FVector2D(World.X, World.Y), Color(Point));
		}
	}
	const int32 Stride = CellsX + 1;
	const FVector Up = ToSpaceDirection(FVector::UpVector);
	for (int32 Y = 0; Y < CellsY; ++Y)
	{
		for (int32 X = 0; X < CellsX; ++X)
		{
			if (Hole && Hole->IsInsideOrOn(FVector2D(Min.X + Step.X * X, Min.Y + Step.Y * Y)) && Hole->IsInsideOrOn(FVector2D(Min.X + Step.X * (X + 1), Min.Y + Step.Y * (Y + 1))))
			{
				continue; // a finer grid covers this cell
			}
			const int32 A = First + Y * Stride + X;
			AddTriangle(Target, A, A + 1, A + Stride + 1, Up);
			AddTriangle(Target, A, A + Stride + 1, A + Stride, Up);
		}
	}
}

int32 FShadowGodsMeshBuilder::NumTriangles() const
{
	int32 Count = 0;
	for (const TPair<FName, FSection>& Pair : Sections)
	{
		Count += Pair.Value.Triangles.Num() / 3;
	}
	return Count;
}

FBox FShadowGodsMeshBuilder::GetBounds() const
{
	FBox Bounds(ForceInit);
	for (const TPair<FName, FSection>& Pair : Sections)
	{
		for (const FVector& Vertex : Pair.Value.Vertices)
		{
			Bounds += Vertex;
		}
	}
	return Bounds;
}

void FShadowGodsMeshBuilder::Commit(UProceduralMeshComponent* Mesh, TFunctionRef<UMaterialInterface*(FName)> MaterialFor, bool bCollision) const
{
	if (!Mesh)
	{
		return;
	}
	int32 SectionIndex = 0;
	for (const FName& Surface : SectionOrder)
	{
		const FSection& Source = Sections.FindChecked(Surface);
		if (Source.Triangles.Num() == 0)
		{
			continue;
		}

		// Tangents from UV derivatives, accumulated per vertex, then orthogonalised to the normal.
		TArray<FVector> TangentSum, BitangentSum;
		TangentSum.SetNumZeroed(Source.Vertices.Num());
		BitangentSum.SetNumZeroed(Source.Vertices.Num());
		for (int32 Index = 0; Index + 2 < Source.Triangles.Num(); Index += 3)
		{
			const int32 I0 = Source.Triangles[Index];
			const int32 I1 = Source.Triangles[Index + 1];
			const int32 I2 = Source.Triangles[Index + 2];
			const FVector E1 = Source.Vertices[I1] - Source.Vertices[I0];
			const FVector E2 = Source.Vertices[I2] - Source.Vertices[I0];
			const FVector2D D1 = Source.UVs[I1] - Source.UVs[I0];
			const FVector2D D2 = Source.UVs[I2] - Source.UVs[I0];
			const float Det = D1.X * D2.Y - D2.X * D1.Y;
			if (FMath::Abs(Det) < KINDA_SMALL_NUMBER)
			{
				continue;
			}
			const float InvDet = 1.f / Det;
			const FVector Tangent = (E1 * D2.Y - E2 * D1.Y) * InvDet;
			const FVector Bitangent = (E2 * D1.X - E1 * D2.X) * InvDet;
			for (int32 Corner : { I0, I1, I2 })
			{
				TangentSum[Corner] += Tangent;
				BitangentSum[Corner] += Bitangent;
			}
		}
		TArray<FProcMeshTangent> Tangents;
		Tangents.SetNum(Source.Vertices.Num());
		for (int32 Vertex = 0; Vertex < Source.Vertices.Num(); ++Vertex)
		{
			const FVector& Normal = Source.Normals[Vertex];
			FVector Tangent = TangentSum[Vertex] - Normal * FVector::DotProduct(Normal, TangentSum[Vertex]);
			if (!Tangent.Normalize())
			{
				Tangent = ShadowGodsMeshBuilderPrivate::AnyPerpendicular(Normal);
			}
			// The engine derives the bitangent as Normal x Tangent; flip it when the UVs run the other way.
			const bool bFlip = FVector::DotProduct(FVector::CrossProduct(Normal, Tangent), BitangentSum[Vertex]) < 0.f;
			Tangents[Vertex] = FProcMeshTangent(Tangent, bFlip);
		}

		Mesh->CreateMeshSection(SectionIndex, Source.Vertices, Source.Triangles, Source.Normals, Source.UVs, Source.Colors, Tangents, bCollision);
		Mesh->SetMaterial(SectionIndex, MaterialFor(Surface));
		++SectionIndex;
	}
}
