#include "World/ShadowGodsSliceArt.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/RotatingMovementComponent.h"

// Millhaven: its houses, landmarks, wall and gates, the square, and the farmsteads outside.

using namespace ShadowGodsSliceLayout;
using namespace ShadowGodsSliceArtPrivate;
using FBuilding = FShadowGodsSliceArtLayout::FBuilding;
using EBuildingStyle = FShadowGodsSliceArtLayout::EBuildingStyle;

namespace ShadowGodsSliceArtTown
{
	const FName Washes[] = { Plaster, FName(TEXT("Plaster_Daub:Ash")), FName(TEXT("Plaster_Daub:Umber")), FName(TEXT("Plaster_Daub:Pale")), FName(TEXT("Plaster_Daub:Bone")) };
	const FName Roofs[] = { Slate, Slate, FName(TEXT("Roof_Slate:Dark")), FName(TEXT("Roof_Slate:Umber")) };
	const FName Awnings[] = { FName(TEXT("Cloth_Rough:Crimson")), FName(TEXT("Cloth_Rough:Umber")), FName(TEXT("Cloth_Rough")), FName(TEXT("Cloth_Rough:Moss")), FName(TEXT("Cloth_Rough:Ash")) };
	const FName UmberPlanks(TEXT("Wood_Planks:Umber"));
}

using namespace ShadowGodsSliceArtTown;

// --- shared pieces -----------------------------------------------------------------------------

void FShadowGodsSliceArt::AddWindow(FShadowGodsMeshBuilder& Builder, const FVector& Center, const FVector& Along, const FVector& Out, float HalfWidth, float HalfHeight, bool bLit, FName Frame, bool bShutters)
{
	const FRotator Facing = FRotationMatrix::MakeFromXZ(Along, FVector::UpVector).Rotator();
	Builder.AddOrientedBox(bLit ? CandleGlow : Unlit, Center - Out * 1.f, Facing, FVector(HalfWidth, 3.f, HalfHeight));
	// Frame, sill, mullion and transom.
	const FVector Proud = Out * 4.f;
	Builder.AddBeam(Frame, Center + Proud + Along * -(HalfWidth + 5.f) + FVector(0.f, 0.f, HalfHeight + 4.f), Center + Proud + Along * (HalfWidth + 5.f) + FVector(0.f, 0.f, HalfHeight + 4.f), 9.f);
	Builder.AddBeam(Frame, Center + Out * 7.f + Along * -(HalfWidth + 9.f) - FVector(0.f, 0.f, HalfHeight + 5.f), Center + Out * 7.f + Along * (HalfWidth + 9.f) - FVector(0.f, 0.f, HalfHeight + 5.f), 10.f, 14.f);
	for (float Side : { -1.f, 1.f })
	{
		Builder.AddBeam(Frame, Center + Proud + Along * (Side * (HalfWidth + 4.f)) - FVector(0.f, 0.f, HalfHeight), Center + Proud + Along * (Side * (HalfWidth + 4.f)) + FVector(0.f, 0.f, HalfHeight), 7.f);
	}
	Builder.AddBeam(Frame, Center + Out * 3.f - FVector(0.f, 0.f, HalfHeight), Center + Out * 3.f + FVector(0.f, 0.f, HalfHeight), 4.f);
	Builder.AddBeam(Frame, Center + Out * 3.f + Along * -HalfWidth + FVector(0.f, 0.f, HalfHeight * 0.25f), Center + Out * 3.f + Along * HalfWidth + FVector(0.f, 0.f, HalfHeight * 0.25f), 4.f);
	if (bShutters)
	{
		for (float Side : { -1.f, 1.f })
		{
			const FVector Hinge = Center + Out * 4.f + Along * (Side * (HalfWidth + 8.f));
			const FVector Open = (Along * Side * FMath::Cos(PI * 0.3f) + Out * FMath::Sin(PI * 0.3f)).GetSafeNormal();
			Builder.AddOrientedBox(Planks, Hinge + Open * (HalfWidth * 0.5f), FRotationMatrix::MakeFromXZ(Open, FVector::UpVector).Rotator(), FVector(HalfWidth * 0.5f, 2.f, HalfHeight));
		}
	}
}

void FShadowGodsSliceArt::AddArchway(FShadowGodsMeshBuilder& Builder, float HalfOpening, float PierHalf, float Depth, float Spring, float Top, FName Surface)
{
	// In the builder's current space: the opening runs along Y (through the wall), across X; piers
	// either side, a blunt pointed arch of voussoirs, coursed spandrels up to Top.
	const float Outer = HalfOpening + PierHalf * 2.f;
	const float Radius = HalfOpening + 55.f;
	const float Ring = 55.f;
	const float HalfDepth = Depth * 0.5f;
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		Builder.AddRoughBox(Surface, FVector(Side * (HalfOpening + PierHalf), 0.f, Spring * 0.5f), FVector(PierHalf, HalfDepth, Spring * 0.5f), 2.f);
		Builder.AddRoughBox(Masonry, FVector(Side * (HalfOpening + PierHalf), 0.f, 20.f), FVector(PierHalf + 8.f, HalfDepth + 8.f, 20.f), 2.f);
		Builder.AddRoughBox(PaleMasonry, FVector(Side * (HalfOpening + 10.f), 0.f, Spring + 8.f), FVector(16.f, HalfDepth + 6.f, 8.f), 1.f);
	}
	const float CentreX = HalfOpening - Radius;
	const float Sweep = FMath::Acos(-CentreX / Radius);
	constexpr int32 Stones = 7;
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		for (int32 Stone = 0; Stone < Stones; ++Stone)
		{
			const float Angle = Sweep * (Stone + 0.5f) / Stones;
			const FVector Radial(Side * FMath::Cos(Angle), 0.f, FMath::Sin(Angle));
			const FVector Tangent(-Side * FMath::Sin(Angle), 0.f, FMath::Cos(Angle));
			const FVector Center = FVector(Side * CentreX, 0.f, Spring) + Radial * (Radius + Ring * 0.5f);
			Builder.AddOrientedBox(PaleMasonry, Center, FRotationMatrix::MakeFromYZ(Tangent, Radial).Rotator(), FVector(HalfDepth + 4.f, Radius * Sweep / Stones * 0.5f - 1.5f, Ring * 0.5f), 1.5f);
		}
	}
	const float Apex = Spring + FMath::Sqrt(Radius * Radius - CentreX * CentreX);
	// Spandrels: courses filling from the arch's back to the piers' outer faces, up to Top.
	for (float Z = Spring + 20.f; Z < Top; Z += 40.f)
	{
		const float Above = Z - Spring;
		const float Extrados = Radius + Ring;
		const float Opening = Above < Extrados ? FMath::Max(0.f, FMath::Sqrt(Extrados * Extrados - Above * Above) + CentreX) : 0.f;
		const float Fill = Outer - Opening;
		if (Fill > 8.f)
		{
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Builder.AddRoughBox(Surface, FVector(Side * (Opening + Fill * 0.5f), 0.f, Z), FVector(Fill * 0.5f, HalfDepth - 4.f, 21.f), 1.5f);
			}
		}
	}
	// The soffit: the arch's underside, in steps.
	Builder.AddBox(Unlit, FVector(0.f, 0.f, Apex + Ring * 0.5f), FVector(HalfOpening, HalfDepth - 6.f, 4.f));
}

void FShadowGodsSliceArt::AddLantern(FShadowGodsMeshBuilder& Builder, const FVector& Base, const FVector& ArmDirection, float FireVolume)
{
	const FVector Arm = ArmDirection.GetSafeNormal2D() * 45.f;
	Builder.AddRoughBox(Masonry, Base + FVector(0.f, 0.f, 15.f), FVector(22.f, 22.f, 15.f), 1.f);
	Builder.AddBeam(DarkPlanks, Base + FVector(0.f, 0.f, 30.f), Base + FVector(0.f, 0.f, 300.f), 14.f);
	Builder.AddBeam(DarkPlanks, Base + FVector(0.f, 0.f, 290.f), Base + Arm + FVector(0.f, 0.f, 290.f), 9.f);
	Builder.AddBeam(Rust, Base + FVector(0.f, 0.f, 250.f), Base + Arm * 0.7f + FVector(0.f, 0.f, 288.f), 4.f);
	const FVector Lantern = Base + Arm + FVector(0.f, 0.f, 255.f);
	Builder.AddBox(CandleGlow, Lantern, FVector(11.f, 11.f, 15.f));
	Builder.AddCone(Rust, Lantern + FVector(0.f, 0.f, 15.f), Lantern + FVector(0.f, 0.f, 32.f), 17.f, 4);
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			Builder.AddBeam(Rust, Lantern + FVector(SX * 12.f, SY * 12.f, -16.f), Lantern + FVector(SX * 12.f, SY * 12.f, 16.f), 2.5f);
		}
	}
	SpawnLight(Lantern, FLinearColor(1.f, 0.62f, 0.3f), 1500.f, 900.f, true, FireVolume);
}

void FShadowGodsSliceArt::AddCart(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Yaw)
{
	const FTransform Parent = Builder.GetTransform();
	Builder.SetTransform(FTransform(FRotator(0.f, Yaw, 0.f), Base) * Parent);
	// The bed and its sides, two wheels, the shafts resting on the ground, a load of sacks.
	Builder.AddRoughBox(Planks, FVector(0.f, 0.f, 95.f), FVector(150.f, 75.f, 6.f), 1.f);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		Builder.AddRoughBox(DarkPlanks, FVector(0.f, Side * 72.f, 125.f), FVector(150.f, 4.f, 26.f), 1.f);
		Builder.SetTransform(FTransform(FRotator(0.f, 0.f, 90.f), FVector(-10.f, Side * 92.f, 62.f)) * FTransform(FRotator(0.f, Yaw, 0.f), Base) * Parent);
		Builder.AddCylinder(DarkPlanks, FVector(0.f, 0.f, -6.f), 62.f, 62.f, 12.f, 14, true, true);
		Builder.AddCylinder(Rust, FVector(0.f, 0.f, -8.f), 12.f, 12.f, 16.f, 8, true, true);
		Builder.SetTransform(FTransform(FRotator(0.f, Yaw, 0.f), Base) * Parent);
		Builder.AddBeam(DarkPlanks, FVector(140.f, Side * 45.f, 95.f), FVector(330.f, Side * 35.f, 8.f), 9.f);
	}
	Builder.AddBeam(Rust, FVector(-10.f, -95.f, 62.f), FVector(-10.f, 95.f, 62.f), 6.f);
	for (int32 Sack = 0; Sack < 4; ++Sack)
	{
		Builder.AddBlob(Sackcloth, FVector(-90.f + Sack * 55.f, (Sack % 2) * 30.f - 15.f, 130.f + (Sack == 1 ? 25.f : 0.f)), FVector(30.f, 24.f, 26.f), 1, 0.15f, 2.f, -0.5f);
	}
	Builder.SetTransform(Parent);
}

void FShadowGodsSliceArt::AddClutterPile(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Yaw, int32 Kind)
{
	const FTransform Parent = Builder.GetTransform();
	const FTransform Frame = FTransform(FRotator(0.f, Yaw, 0.f), Base) * Parent;
	FRandomStream& Random = Builder.GetRandom();
	switch (Kind)
	{
	case 0:
		Builder.ResetTransform();
		AddBarrel(Builder, Frame.TransformPosition(FVector(-40.f, 0.f, 0.f)));
		AddBarrel(Builder, Frame.TransformPosition(FVector(25.f, 8.f, 0.f)));
		Builder.SetTransform(Frame);
		Builder.AddOrientedBox(Planks, FVector(90.f, 0.f, 30.f), FRotator(0.f, Random.FRandRange(-15.f, 15.f), 0.f), FVector(30.f, 30.f, 30.f), 1.f);
		break;
	case 1:
		Builder.SetTransform(Frame);
		Builder.AddOrientedBox(Planks, FVector(-30.f, 0.f, 30.f), FRotator(0.f, Random.FRandRange(-10.f, 10.f), 0.f), FVector(32.f, 32.f, 30.f), 1.f);
		Builder.AddOrientedBox(Planks, FVector(-26.f, 2.f, 82.f), FRotator(0.f, Random.FRandRange(-20.f, 20.f), 0.f), FVector(24.f, 24.f, 22.f), 1.f);
		Builder.AddOrientedBox(UmberPlanks, FVector(40.f, 0.f, 25.f), FRotator(0.f, Random.FRandRange(-10.f, 10.f), 0.f), FVector(28.f, 25.f, 25.f), 1.f);
		Builder.AddBlob(Sackcloth, FVector(95.f, 5.f, 22.f), FVector(24.f, 20.f, 26.f), 1, 0.15f, 2.f, -0.5f);
		break;
	default:
		Builder.SetTransform(Frame);
		for (int32 Log = 0; Log < 6; ++Log)
		{
			const float Row = Log < 3 ? 0.f : (Log < 5 ? 1.f : 2.f);
			const float Column = Log < 3 ? Log : (Log < 5 ? (Log - 3) + 0.5f : 1.f);
			const FVector Start(-60.f, -20.f + Column * 24.f - 24.f, 12.f + Row * 21.f);
			Builder.AddBeam(Bark, Start, Start + FVector(125.f, 0.f, 0.f), 22.f);
		}
		Builder.ResetTransform();
		AddBarrel(Builder, Frame.TransformPosition(FVector(120.f, 0.f, 0.f)));
		break;
	}
	Builder.SetTransform(Parent);
}

void FShadowGodsSliceArt::AddStall(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& Stall, bool bTrader)
{
	// A counter, posts, a slanting awning, wares; the counter faces local -Y.
	const FTransform Frame(Stall.Rotation, Stall.Location);
	Builder.SetTransform(Frame);
	const FName Cloth = Awnings[FMath::RoundToInt(Stall.Size) % UE_ARRAY_COUNT(Awnings)];
	Builder.AddRoughBox(Planks, FVector(0.f, 0.f, 48.f), FVector(StallSize.X * 0.5f, StallSize.Y * 0.5f, 48.f), 1.5f);
	Builder.AddBox(DarkPlanks, FVector(0.f, 0.f, 99.f), FVector(StallSize.X * 0.5f + 8.f, StallSize.Y * 0.5f + 8.f, 4.f));
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			const float Top = SY > 0 ? 250.f : 205.f;
			Builder.AddBeam(DarkPlanks, FVector(SX * 78.f, SY * 128.f, 0.f), FVector(SX * 78.f, SY * 128.f, Top), 12.f);
		}
	}
	const FVector Back(0.f, 150.f, 255.f);
	const FVector Front(0.f, -190.f, 196.f);
	Builder.SetTransform(FTransform(FRotationMatrix::MakeFromYZ((Back - Front).GetSafeNormal(), FVector::UpVector).Rotator(), (Back + Front) * 0.5f) * Frame);
	Builder.AddBox(Cloth, FVector::ZeroVector, FVector(100.f, FVector::Dist(Back, Front) * 0.5f, 1.5f));
	Builder.SetTransform(Frame);
	FRandomStream& Random = Builder.GetRandom();
	for (int32 Item = 0; Item < 7; ++Item)
	{
		const FVector Spot(FMath::Lerp(-55.f, 55.f, (Item % 2) * 1.f), FMath::Lerp(-110.f, 110.f, Item / 6.f), 103.f);
		if (Item % 3 == 0)
		{
			Builder.AddCylinder(bTrader ? FName(TEXT("Glow_Ember")) : Bone, Spot, 6.f, 4.f, 16.f, 8, true, true);
		}
		else if (Item % 3 == 1 || !bTrader)
		{
			Builder.AddBlob(Random.FRand() < 0.5f ? Sackcloth : FName(TEXT("Foliage_Autumn")), Spot + FVector(0.f, 0.f, 14.f), FVector(18.f, 16.f, 16.f), 1, 0.15f, 2.f, -0.4f);
		}
		else
		{
			Builder.AddCylinder(Rust, Spot, 12.f, 10.f, 22.f, 10, false, true);
		}
	}
	Builder.ResetTransform();
	AddBarrel(Builder, Frame.TransformPosition(FVector(-60.f, -190.f, 0.f)));
	AddBarrel(Builder, Frame.TransformPosition(FVector(40.f, -205.f, 0.f)));
	Builder.SetTransform(Frame);
	Builder.AddRoughBox(Planks, FVector(115.f, 30.f, 30.f), FVector(32.f, 32.f, 30.f), 1.f);
	Builder.AddRoughBox(Planks, FVector(112.f, 32.f, 82.f), FVector(26.f, 26.f, 22.f), 1.f);
	Builder.ResetTransform();
}

// --- buildings ---------------------------------------------------------------------------------

void FShadowGodsSliceArt::AddBuilding(FShadowGodsMeshBuilder& Builder, const FBuilding& Building)
{
	switch (Building.Style)
	{
	case EBuildingStyle::Guildhall:
		AddGuildhall(Builder, Building);
		break;
	case EBuildingStyle::Chapel:
		AddChapel(Builder, Building);
		break;
	case EBuildingStyle::Farm:
	case EBuildingStyle::Barn:
		AddFarmBuilding(Builder, Building);
		break;
	default:
		AddTownhouse(Builder, Building);
		break;
	}
	Builder.ResetTransform();
}

void FShadowGodsSliceArt::AddTownhouse(FShadowGodsMeshBuilder& Builder, const FBuilding& House)
{
	// Local frame: X along the street, +Y the front (facing the street), Z up from the street.
	FRandomStream Random(House.Seed);
	const bool bTavern = House.Style == EBuildingStyle::Tavern;
	const bool bStone = House.Style == EBuildingStyle::Stone;
	const bool bShop = House.Style == EBuildingStyle::Shop;
	const FTransform Frame(FRotator(0.f, House.Yaw, 0.f), House.Location);
	Builder.SetTransform(Frame);

	const float HW = House.Width * 0.5f;
	const float HD = House.Depth * 0.5f;
	const int32 Storeys = FMath::Clamp(House.Storeys, 1, 3);
	const float Plinth = 60.f;
	auto StoreyBottom = [Plinth](int32 Storey) { return Storey == 0 ? Plinth : HouseWallHeight + (Storey - 1) * HouseUpperStory; };
	auto StoreyTop = [](int32 Storey) { return HouseWallHeight + Storey * HouseUpperStory; };
	const float Eaves = StoreyTop(Storeys - 1);
	const float Jetty = bStone ? 0.f : HouseJetty;
	const float TopJetty = (Storeys - 1) * Jetty;

	const FName Wash = Washes[Random.RandRange(0, UE_ARRAY_COUNT(Washes) - 1)];
	const FName Timber = Random.FRand() < 0.75f ? DarkPlanks : UmberPlanks;
	const FName Stonework = Random.FRand() < 0.5f ? Masonry : PaleMasonry;
	const FName Roofing = Roofs[Random.RandRange(0, UE_ARRAY_COUNT(Roofs) - 1)];
	const float LitChance = bTavern ? 0.9f : 0.4f;

	// Foundations, reaching below the street.
	Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, (Plinth - 120.f) * 0.5f), FVector(HW + 8.f, HD + 8.f, (Plinth + 120.f) * 0.5f), 2.5f);

	const int32 Slots = FMath::Max(1, FMath::FloorToInt((House.Width - 100.f) / 150.f));
	const float SlotWidth = (House.Width - 100.f) / Slots;
	const int32 DoorSlot = Slots > 2 ? Random.RandRange(0, Slots - 1) : Slots / 2;
	auto SlotX = [HW, SlotWidth](int32 Slot) { return -HW + 50.f + (Slot + 0.5f) * SlotWidth; };

	for (int32 Storey = 0; Storey < Storeys; ++Storey)
	{
		const float Z0 = StoreyBottom(Storey);
		const float Z1 = StoreyTop(Storey);
		const float J = Storey * Jetty;
		const bool bMasonry = bStone || (Storey == 0 && bShop);
		Builder.AddBox(bMasonry ? Stonework : Wash, FVector(0.f, 0.f, (Z0 + Z1) * 0.5f), FVector(HW, HD + J, (Z1 - Z0) * 0.5f));

		for (int32 Face = -1; Face <= 1; Face += 2)
		{
			const float Y = Face * (HD + J);
			const FVector Out(0.f, Face, 0.f);
			const float Proud = Y + Face * 4.f;
			if (!bMasonry)
			{
				// Timber frame: corner posts, sill and head rails, a stud between each bay, knee braces.
				for (int32 End = -1; End <= 1; End += 2)
				{
					Builder.AddBeam(Timber, FVector(End * (HW + 3.f), Proud, Z0), FVector(End * (HW + 3.f), Proud, Z1), 16.f);
					Builder.AddBeam(Timber, FVector(End * (HW - 4.f), Proud, Z0 + 12.f), FVector(End * (HW - SlotWidth * 0.32f), Proud, Z0 + (Z1 - Z0) * 0.5f), 9.f);
				}
				for (float RailZ : { Z0 + 8.f, Z1 - 7.f })
				{
					Builder.AddBeam(Timber, FVector(-HW - 3.f, Proud, RailZ), FVector(HW + 3.f, Proud, RailZ), 13.f);
				}
				for (int32 Slot = 1; Slot < Slots; ++Slot)
				{
					const float X = -HW + 50.f + Slot * SlotWidth;
					Builder.AddBeam(Timber, FVector(X, Proud, Z0), FVector(X, Proud, Z1), 11.f);
				}
				if (J > 0.f)
				{
					// The jetty: the bressumer this storey stands on, joist ends beneath it.
					Builder.AddBeam(Timber, FVector(-HW - 3.f, Y - Face * 4.f, Z0 - 2.f), FVector(HW + 3.f, Y - Face * 4.f, Z0 - 2.f), 17.f);
					for (float X = -HW + 25.f; X < HW - 10.f; X += 52.f)
					{
						Builder.AddBeam(Timber, FVector(X, Face * (HD + J - Jetty - 2.f), Z0 - 14.f), FVector(X, Face * (HD + J + 3.f), Z0 - 14.f), 10.f);
					}
				}
			}
			else
			{
				Builder.AddRoughBox(PaleMasonry, FVector(0.f, Proud, Z1 - 6.f), FVector(HW + 4.f, 6.f, 7.f), 0.8f);
			}
			for (int32 Slot = 0; Slot < Slots; ++Slot)
			{
				const bool bFront = Face > 0;
				if (Storey == 0 && bFront && (bShop || bTavern || Slot == DoorSlot))
				{
					continue; // the door, shopfront or tavern front
				}
				const float CenterZ = Storey == 0 ? 205.f : Z0 + 128.f;
				AddWindow(Builder, FVector(SlotX(Slot), Y + Face * 1.f, CenterZ), FVector(1.f, 0.f, 0.f), Out, FMath::Min(34.f, SlotWidth * 0.28f), Storey == 0 ? 42.f : 46.f,
					Random.FRand() < LitChance, bMasonry ? PaleMasonry : Timber, !bMasonry && Random.FRand() < 0.45f);
			}
		}
		// The ends (party walls where the houses touch): rails and a brace.
		if (!bMasonry)
		{
			for (int32 End = -1; End <= 1; End += 2)
			{
				const float X = End * (HW + 3.f);
				for (float RailZ : { Z0 + 8.f, Z1 - 7.f })
				{
					Builder.AddBeam(Timber, FVector(X, -HD - J, RailZ), FVector(X, HD + J, RailZ), 13.f);
				}
				Builder.AddBeam(Timber, FVector(X, -HD * 0.35f, Z0 + 12.f), FVector(X, HD * 0.1f, Z1 - 12.f), 10.f);
			}
		}
	}

	// The front at street level: a door, a shopfront under an awning, or the tavern's.
	const float FrontY = HD + 2.f;
	auto AddDoor = [&](float X)
	{
		Builder.AddBox(DarkPlanks, FVector(X, FrontY, Plinth + 100.f), FVector(50.f, 4.f, 100.f));
		Builder.AddBeam(Timber, FVector(X - 58.f, FrontY + 2.f, Plinth), FVector(X - 58.f, FrontY + 2.f, Plinth + 212.f), 12.f);
		Builder.AddBeam(Timber, FVector(X + 58.f, FrontY + 2.f, Plinth), FVector(X + 58.f, FrontY + 2.f, Plinth + 212.f), 12.f);
		Builder.AddBeam(Timber, FVector(X - 64.f, FrontY + 2.f, Plinth + 212.f), FVector(X + 64.f, FrontY + 2.f, Plinth + 212.f), 14.f);
		Builder.AddBox(Rust, FVector(X + 30.f, FrontY + 5.f, Plinth + 95.f), FVector(5.f, 2.f, 5.f));
		Builder.AddRoughBox(Masonry, FVector(X, HD + 40.f, 10.f), FVector(70.f, 32.f, 10.f), 2.f);
	};
	if (bShop || bTavern)
	{
		const float ShopHalf = FMath::Min(HW - 150.f, bTavern ? 260.f : 190.f);
		const float ShopX = bTavern ? 0.f : (DoorSlot < Slots / 2 ? HW - ShopHalf - 45.f : -HW + ShopHalf + 45.f);
		const float DoorX = bTavern ? -HW + 140.f : (ShopX > 0.f ? -HW + 100.f : HW - 100.f);
		if (ShopHalf > 80.f)
		{
			// The opening, its lintel and posts; a counter of wares; an awning on brackets.
			Builder.AddBox(bTavern ? DimGlow : Unlit, FVector(ShopX, FrontY - 1.f, 185.f), FVector(ShopHalf, 3.f, 90.f));
			Builder.AddBeam(Timber, FVector(ShopX - ShopHalf - 12.f, FrontY + 3.f, 282.f), FVector(ShopX + ShopHalf + 12.f, FrontY + 3.f, 282.f), 18.f);
			for (float Side : { -1.f, 1.f })
			{
				Builder.AddBeam(Timber, FVector(ShopX + Side * (ShopHalf + 6.f), FrontY + 3.f, 0.f), FVector(ShopX + Side * (ShopHalf + 6.f), FrontY + 3.f, 282.f), 14.f);
			}
			if (bTavern)
			{
				for (float X = ShopX - ShopHalf + 60.f; X < ShopX + ShopHalf; X += 120.f)
				{
					Builder.AddBeam(Timber, FVector(X, FrontY + 3.f, 95.f), FVector(X, FrontY + 3.f, 275.f), 8.f);
				}
				// Benches, a trestle table and barrels outside.
				Builder.AddRoughBox(Planks, FVector(ShopX, HD + 150.f, 75.f), FVector(ShopHalf * 0.6f, 40.f, 5.f), 1.f);
				for (float Side : { -1.f, 1.f })
				{
					Builder.AddBeam(DarkPlanks, FVector(ShopX + Side * ShopHalf * 0.5f, HD + 150.f, 0.f), FVector(ShopX + Side * ShopHalf * 0.5f, HD + 150.f, 72.f), 10.f, 60.f);
					Builder.AddRoughBox(Planks, FVector(ShopX, HD + 150.f + Side * 75.f, 42.f), FVector(ShopHalf * 0.55f, 15.f, 4.f), 1.f);
				}
			}
			else
			{
				Builder.AddRoughBox(Planks, FVector(ShopX, HD + 28.f, 46.f), FVector(ShopHalf - 10.f, 24.f, 46.f), 1.5f);
				for (int32 Item = 0; Item < 4; ++Item)
				{
					const FVector Spot(ShopX - ShopHalf + 40.f + Item * (ShopHalf * 2.f - 80.f) / 3.f, HD + 28.f, 94.f);
					if (Item % 2 == 0)
					{
						Builder.AddBlob(Random.FRand() < 0.5f ? Sackcloth : Leaves, Spot + FVector(0.f, 0.f, 14.f), FVector(17.f, 15.f, 15.f), 1, 0.15f, 2.f, -0.4f);
					}
					else
					{
						Builder.AddCylinder(Random.FRand() < 0.5f ? Rust : Bone, Spot, 10.f, 8.f, 20.f, 8, false, true);
					}
				}
				const FVector Back(ShopX, FrontY + 2.f, 318.f);
				const FVector Fore(ShopX, FrontY + 135.f, 262.f);
				const FTransform Saved = Builder.GetTransform();
				Builder.SetTransform(FTransform(FRotationMatrix::MakeFromYZ((Fore - Back).GetSafeNormal(), FVector::UpVector).Rotator(), (Back + Fore) * 0.5f) * Frame);
				Builder.AddBox(Awnings[Random.RandRange(0, UE_ARRAY_COUNT(Awnings) - 1)], FVector::ZeroVector, FVector(ShopHalf + 20.f, FVector::Dist(Back, Fore) * 0.5f, 1.5f));
				Builder.SetTransform(Saved);
				for (float Side : { -1.f, 1.f })
				{
					Builder.AddBeam(Rust, FVector(ShopX + Side * ShopHalf, FrontY + 2.f, 300.f), FVector(ShopX + Side * ShopHalf, FrontY + 120.f, 268.f), 3.f);
				}
			}
		}
		AddDoor(DoorX);
		// A sign on a bracket over the street.
		const float SignX = (DoorX < 0.f ? -1.f : 1.f) * (HW - 30.f);
		Builder.AddBeam(Rust, FVector(SignX, FrontY, 360.f), FVector(SignX, FrontY + 105.f, 360.f), 5.f);
		Builder.AddBeam(Rust, FVector(SignX, FrontY, 318.f), FVector(SignX, FrontY + 60.f, 358.f), 3.f);
		for (float Offset : { 40.f, 92.f })
		{
			Builder.AddBeam(Rust, FVector(SignX, FrontY + Offset, 358.f), FVector(SignX, FrontY + Offset, 334.f), 1.5f);
		}
		Builder.AddRoughBox(bTavern ? DarkPlanks : Planks, FVector(SignX, FrontY + 66.f, 305.f), FVector(4.f, 36.f, 28.f), 1.f);
		if (bTavern)
		{
			Builder.AddCylinder(Gilt, FVector(SignX + 6.f, FrontY + 66.f, 290.f), 11.f, 13.f, 30.f, 10, true, true);
		}
		else
		{
			Builder.AddBlob(Random.FRand() < 0.5f ? Gilt : Steel, FVector(SignX + 6.f, FrontY + 66.f, 305.f), FVector(4.f, 14.f, 14.f), 1, 0.1f, 2.f);
		}
	}
	else
	{
		AddDoor(SlotX(DoorSlot));
	}

	// The roof: eaves to the street (with dormers) or a gable to it (stepped, on stone houses).
	float RoofTop = Eaves;
	if (House.bRidgeAlongStreet && !bStone)
	{
		const float Span = House.Depth + 2.f * TopJetty;
		const float Rise = Span * 0.55f;
		RoofTop = Eaves + Rise;
		Builder.AddGableRoof(Roofing, Wash, FVector(0.f, 0.f, Eaves), House.Width + 4.f, Span, Rise, 34.f, 14.f);
		Builder.AddBeam(Roofing, FVector(-HW - 34.f, 0.f, RoofTop + 4.f), FVector(HW + 34.f, 0.f, RoofTop + 4.f), 18.f);
		const int32 Dormers = House.Width > 560.f ? (Random.FRand() < 0.6f ? 2 : 1) : (Random.FRand() < 0.5f ? 1 : 0);
		for (int32 Dormer = 0; Dormer < Dormers; ++Dormer)
		{
			const float X = Dormers == 1 ? Random.FRandRange(-HW * 0.25f, HW * 0.25f) : (Dormer == 0 ? -HW * 0.42f : HW * 0.42f);
			const float FaceY = Span * 0.5f * 0.5f;
			const float SurfaceZ = Eaves + Rise * 0.5f;
			Builder.AddBox(Wash, FVector(X, FaceY * 0.5f, SurfaceZ + 55.f), FVector(58.f, FaceY * 0.5f, 95.f));
			AddWindow(Builder, FVector(X, FaceY + 1.f, SurfaceZ + 70.f), FVector(1.f, 0.f, 0.f), FVector(0.f, 1.f, 0.f), 24.f, 32.f, Random.FRand() < LitChance, Timber, false);
			const FTransform Saved = Builder.GetTransform();
			Builder.SetTransform(FTransform(FRotator(0.f, 90.f, 0.f), FVector(X, FaceY * 0.5f + 6.f, SurfaceZ + 150.f)) * Frame);
			Builder.AddGableRoof(Roofing, Wash, FVector::ZeroVector, FaceY + 12.f, 128.f, 70.f, 12.f, 8.f);
			Builder.SetTransform(Saved);
		}
	}
	else
	{
		const float Span = House.Width;
		const float Rise = Span * (bStone ? 0.85f : 0.68f);
		RoofTop = Eaves + Rise;
		const FTransform Saved = Builder.GetTransform();
		Builder.SetTransform(FTransform(FRotator(0.f, 90.f, 0.f), FVector(0.f, 0.f, Eaves)) * Frame);
		Builder.AddGableRoof(Roofing, bStone ? Stonework : Wash, FVector::ZeroVector, House.Depth + 2.f * TopJetty + 4.f, Span, Rise, bStone ? 4.f : 30.f, 14.f);
		Builder.AddBeam(Roofing, FVector(-HD - TopJetty - 30.f, 0.f, Rise + 4.f), FVector(HD + TopJetty + 30.f, 0.f, Rise + 4.f), 18.f);
		Builder.SetTransform(Saved);
		if (bStone)
		{
			// Crow-stepped gables, front and back, standing proud of the roof.
			constexpr int32 Steps = 5;
			for (int32 Face = -1; Face <= 1; Face += 2)
			{
				const float Y = Face * (HD - 10.f);
				for (int32 Step = 0; Step < Steps; ++Step)
				{
					const float Inner = HW * (1.f - (Step + 1.f) / Steps);
					const float OuterEdge = HW * (1.f - static_cast<float>(Step) / Steps);
					const float StepTop = Eaves + Rise * (Step + 1.f) / Steps + 26.f;
					for (int32 Side = -1; Side <= 1; Side += 2)
					{
						Builder.AddRoughBox(Stonework, FVector(Side * (Inner + OuterEdge) * 0.5f, Y, (Eaves + StepTop) * 0.5f), FVector((OuterEdge - Inner) * 0.5f, 18.f, (StepTop - Eaves) * 0.5f), 1.f);
						Builder.AddBox(PaleMasonry, FVector(Side * (Inner + OuterEdge) * 0.5f, Y, StepTop + 3.f), FVector((OuterEdge - Inner) * 0.5f + 3.f, 21.f, 4.f));
					}
				}
				// A lit gable window and a finial.
				AddWindow(Builder, FVector(0.f, Face * (HD + 9.f), Eaves + Rise * 0.35f), FVector(1.f, 0.f, 0.f), FVector(0.f, Face, 0.f), 20.f, 30.f, Random.FRand() < LitChance, PaleMasonry, false);
				Builder.AddCone(PaleMasonry, FVector(0.f, Y, Eaves + Rise + 30.f), FVector(0.f, Y, Eaves + Rise + 110.f), 14.f, 6);
			}
		}
	}

	// A chimney through the roof, most houses.
	if (Random.FRand() < 0.75f)
	{
		const float X = (Random.FRand() < 0.5f ? -1.f : 1.f) * (HW - 55.f);
		const float Y = House.bRidgeAlongStreet && !bStone ? -HD * 0.25f : Random.FRandRange(-HD * 0.4f, HD * 0.2f);
		const float Top = RoofTop + 90.f;
		Builder.AddRoughBox(Masonry, FVector(X, Y, (Eaves - 40.f + Top) * 0.5f), FVector(30.f, 34.f, (Top - Eaves + 40.f) * 0.5f), 2.f);
		Builder.AddRoughBox(Masonry, FVector(X, Y, Top + 6.f), FVector(37.f, 41.f, 7.f), 1.f);
		Builder.AddBox(Unlit, FVector(X, Y, Top + 12.f), FVector(16.f, 18.f, 2.f));
	}
	Builder.ResetTransform();
}

void FShadowGodsSliceArt::AddGuildhall(FShadowGodsMeshBuilder& Builder, const FBuilding& Hall)
{
	// The square's guildhall: an arcade of pointed arches below, a hall of tall lit windows above,
	// buttresses, the king's banners, a steep slate roof and a bell turret on its ridge.
	using namespace ShadowGodsCastleArt;
	const FTransform Frame(FRotator(0.f, Hall.Yaw, 0.f), Hall.Location);
	Builder.SetTransform(Frame);
	const float HW = Hall.Width * 0.5f;
	const float HD = Hall.Depth * 0.5f;
	const float H = Hall.GetWallHeight();
	const FName Walls = PaleMasonry;
	const FVector Along(1.f, 0.f, 0.f);
	const FVector Out(0.f, 1.f, 0.f);

	Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, -40.f), FVector(HW + 14.f, HD + 14.f, 80.f), 2.f);
	Builder.AddBox(Walls, FVector(0.f, -40.f, H * 0.5f), FVector(HW, HD - 40.f, H * 0.5f));
	Builder.AddBox(Walls, FVector(0.f, HD - 20.f, (H + 470.f) * 0.5f), FVector(HW, 20.f, (H - 470.f) * 0.5f));
	constexpr int32 Bays = 5;
	const float Bay = Hall.Width / Bays;
	for (int32 Index = 0; Index <= Bays; ++Index)
	{
		const float X = -HW + Index * Bay;
		// Piers and buttresses.
		Builder.AddRoughBox(Walls, FVector(X, HD - 40.f, 235.f), FVector(48.f, 40.f, 235.f), 1.5f);
		Builder.AddRoughBox(Stone, FVector(X, HD + 22.f, H * 0.5f), FVector(30.f, 24.f, H * 0.5f), 1.5f);
		AddPinnacle(Builder, FVector(X, HD + 22.f, H + 20.f), 22.f, 260.f);
	}
	for (int32 Index = 0; Index < Bays; ++Index)
	{
		const float X = -HW + (Index + 0.5f) * Bay;
		// The arcade's arch (open dark beneath), the hall's lancet above.
		AddArchedPanel(Builder, Trim, FVector(X, HD + 2.f, 0.f), Along, Bay - 70.f, 440.f, 8.f);
		AddArchedPanel(Builder, Unlit, FVector(X, HD + 6.f, 0.f), Along, Bay - 120.f, 410.f, 6.f);
		AddLancet(Builder, Index % 2 == 0 ? DimGlow : Unlit, FVector(X, HD, 560.f), Along, Out, 96.f, 380.f, Trim);
		if (Index == 1 || Index == 3)
		{
			AddBanner(Builder, FVector(X + Bay * 0.5f, HD + 52.f, H - 60.f), 90.f, 330.f, TEXT("Cloth_Rough:Crimson"), true);
		}
	}
	Builder.AddRoughBox(Trim, FVector(0.f, HD + 8.f, 480.f), FVector(HW + 6.f, 14.f, 9.f), 1.f);
	Builder.AddRoughBox(Trim, FVector(0.f, 0.f, H + 8.f), FVector(HW + 10.f, HD + 10.f, 10.f), 1.f);
	// Lit windows on the back and the ends too.
	for (int32 Index = 0; Index < Bays; ++Index)
	{
		AddLancet(Builder, Index % 2 == 1 ? DimGlow : Unlit, FVector(-HW + (Index + 0.5f) * Bay, -HD, 520.f), Along, -Out, 80.f, 320.f, Trim);
	}
	for (int32 End = -1; End <= 1; End += 2)
	{
		AddLancet(Builder, DimGlow, FVector(End * HW, 0.f, 540.f), FVector(0.f, 1.f, 0.f), FVector(End, 0.f, 0.f), 90.f, 360.f, Trim);
	}
	// The roof and its turret.
	const float Rise = Hall.Depth * 0.72f;
	Builder.AddGableRoof(TEXT("Roof_Slate:Dark"), Walls, FVector(0.f, 0.f, H + 16.f), Hall.Width + 10.f, Hall.Depth + 10.f, Rise, 30.f, 16.f);
	const FVector Turret(0.f, 0.f, H + Rise * 0.55f);
	Builder.AddCylinder(Walls, Turret, 125.f, 120.f, Rise * 0.45f + 420.f, 8, false, false);
	const float Belfry = H + Rise + 150.f;
	for (int32 Face = 0; Face < 8; ++Face)
	{
		const float Angle = PI / 8.f + 2.f * PI * Face / 8;
		const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		AddArchedPanel(Builder, Unlit, FVector(0.f, 0.f, Belfry) + Dir * 112.f, FVector(-Dir.Y, Dir.X, 0.f), 52.f, 170.f, 6.f);
	}
	Builder.AddCylinder(Trim, FVector(0.f, 0.f, Belfry + 230.f), 140.f, 140.f, 16.f, 8, false, true);
	AddSpire(Builder, FVector(0.f, 0.f, Belfry + 240.f), 135.f, 760.f, 8);
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			AddPinnacle(Builder, FVector(SX * (HW + 8.f), SY * (HD + 8.f), H + 20.f), 26.f, 330.f);
		}
	}
	Builder.ResetTransform();
}

void FShadowGodsSliceArt::AddChapel(FShadowGodsMeshBuilder& Builder, const FBuilding& Chapel)
{
	// A stone nave with buttresses and lit lancets, a portal under a rose window in the gable that
	// faces the street, and a belfry tower with a spire at its front corner.
	using namespace ShadowGodsCastleArt;
	const FTransform Frame(FRotator(0.f, Chapel.Yaw, 0.f), Chapel.Location);
	Builder.SetTransform(Frame);
	const float HW = Chapel.Width * 0.5f;
	const float HD = Chapel.Depth * 0.5f;
	const float H = Chapel.GetWallHeight();
	const FName Walls = Masonry;
	const FVector Front(0.f, 1.f, 0.f);
	const FVector Across(1.f, 0.f, 0.f);

	Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, -40.f), FVector(HW + 12.f, HD + 12.f, 80.f), 2.f);
	Builder.AddBox(Walls, FVector(0.f, 0.f, H * 0.5f), FVector(HW, HD, H * 0.5f));
	for (float Y = -HD + 160.f; Y < HD - 300.f; Y += 290.f)
	{
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Builder.AddRoughBox(Walls, FVector(Side * (HW + 24.f), Y, H * 0.42f), FVector(26.f, 34.f, H * 0.42f), 1.5f);
			AddPinnacle(Builder, FVector(Side * (HW + 24.f), Y, H * 0.84f), 18.f, 220.f, Walls);
			AddLancet(Builder, DimGlow, FVector(Side * HW, Y + 145.f, 320.f), FVector(0.f, 1.f, 0.f), FVector(Side, 0.f, 0.f), 70.f, 420.f, PaleMasonry);
		}
	}
	// The roof, its gable to the street.
	const float Rise = Chapel.Width * 0.8f;
	const FTransform Saved = Builder.GetTransform();
	Builder.SetTransform(FTransform(FRotator(0.f, 90.f, 0.f), FVector(0.f, 0.f, H)) * Frame);
	Builder.AddGableRoof(TEXT("Roof_Slate:Dark"), Walls, FVector::ZeroVector, Chapel.Depth + 10.f, Chapel.Width + 10.f, Rise, 26.f, 14.f);
	Builder.SetTransform(Saved);
	// The front: portal, rose window, a cross on the gable.
	AddArchedPanel(Builder, PaleMasonry, FVector(80.f, HD + 4.f, 0.f), Across, 230.f, 430.f, 10.f);
	AddArchedPanel(Builder, DarkPlanks, FVector(80.f, HD + 9.f, 0.f), Across, 170.f, 380.f, 6.f);
	AddRoseWindow(Builder, DimGlow, FVector(80.f, HD + 6.f, H - 160.f + Rise * 0.3f), Front, 120.f);
	Builder.AddBeam(PaleMasonry, FVector(0.f, HD - 10.f, H + Rise + 10.f), FVector(0.f, HD - 10.f, H + Rise + 150.f), 14.f);
	Builder.AddBeam(PaleMasonry, FVector(-45.f, HD - 10.f, H + Rise + 105.f), FVector(45.f, HD - 10.f, H + Rise + 105.f), 13.f);
	// The belfry at the front corner.
	const float TowerHalf = 170.f;
	AddBelfryTower(Builder, FVector(-HW + TowerHalf, HD - TowerHalf, 0.f), TowerHalf, 2100.f, 1300.f, DimGlow, Walls);
	Builder.ResetTransform();
}

void FShadowGodsSliceArt::AddFarmBuilding(FShadowGodsMeshBuilder& Builder, const FBuilding& Farm)
{
	// A low farmhouse (wattle and timber under deep thatch) or a plank barn with wide doors.
	FRandomStream Random(Farm.Seed);
	const bool bBarn = Farm.Style == EBuildingStyle::Barn;
	const FTransform Frame(FRotator(0.f, Farm.Yaw, 0.f), Farm.Location);
	Builder.SetTransform(Frame);
	const float HW = Farm.Width * 0.5f;
	const float HD = Farm.Depth * 0.5f;
	const float H = Farm.GetWallHeight();

	// A plinth deep enough for the slope.
	Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, -110.f), FVector(HW + 10.f, HD + 10.f, 150.f), 3.f);
	if (bBarn)
	{
		Builder.AddBox(DarkPlanks, FVector(0.f, 0.f, (40.f + H) * 0.5f), FVector(HW, HD, (H - 40.f) * 0.5f));
		for (int32 Face = -1; Face <= 1; Face += 2)
		{
			for (float X = -HW + 40.f; X < HW; X += 80.f)
			{
				Builder.AddBeam(Planks, FVector(X, Face * (HD + 3.f), 40.f), FVector(X, Face * (HD + 3.f), H), 9.f, 4.f);
			}
		}
		// The wide doors, ajar.
		Builder.AddBox(Unlit, FVector(0.f, HD + 4.f, 190.f), FVector(150.f, 2.f, 150.f));
		Builder.AddOrientedBox(Planks, FVector(-150.f + 40.f, HD + 60.f, 190.f), FRotator(0.f, 60.f, 0.f), FVector(75.f, 4.f, 150.f), 1.f);
		Builder.AddOrientedBox(Planks, FVector(150.f - 75.f, HD + 6.f, 190.f), FRotator::ZeroRotator, FVector(75.f, 4.f, 150.f), 1.f);
		Builder.AddBeam(DarkPlanks, FVector(-170.f, HD + 8.f, 345.f), FVector(170.f, HD + 8.f, 345.f), 16.f);
	}
	else
	{
		const FName Wash = Random.FRand() < 0.5f ? FName(TEXT("Plaster_Daub:Umber")) : Plaster;
		Builder.AddBox(Wash, FVector(0.f, 0.f, (40.f + H) * 0.5f), FVector(HW, HD, (H - 40.f) * 0.5f));
		for (int32 Face = -1; Face <= 1; Face += 2)
		{
			const float Y = Face * (HD + 4.f);
			for (float X : { -HW - 3.f, -HW * 0.33f, HW * 0.33f, HW + 3.f })
			{
				Builder.AddBeam(DarkPlanks, FVector(X, Y, 40.f), FVector(X, Y, H), 15.f);
			}
			Builder.AddBeam(DarkPlanks, FVector(-HW - 3.f, Y, H - 6.f), FVector(HW + 3.f, Y, H - 6.f), 14.f);
			for (float X : { -HW * 0.66f, HW * 0.66f })
			{
				AddWindow(Builder, FVector(X, Face * (HD + 1.f), 190.f), FVector(1.f, 0.f, 0.f), FVector(0.f, Face, 0.f), 28.f, 32.f, Random.FRand() < 0.6f, DarkPlanks, true);
			}
		}
		Builder.AddBox(DarkPlanks, FVector(0.f, HD + 4.f, 145.f), FVector(48.f, 4.f, 100.f));
		const FVector Chimney(HW - 60.f, -HD * 0.2f, H);
		Builder.AddRoughBox(Masonry, Chimney + FVector(0.f, 0.f, 200.f), FVector(32.f, 32.f, 240.f), 2.f);
	}
	const float Rise = Farm.Depth * (bBarn ? 0.62f : 0.78f);
	Builder.AddGableRoof(bBarn && Random.FRand() < 0.5f ? FName(TEXT("Roof_Slate:Umber")) : Thatch, bBarn ? DarkPlanks : Plaster, FVector(0.f, 0.f, H), Farm.Width + 10.f, Farm.Depth + 10.f, Rise, bBarn ? 40.f : 70.f, bBarn ? 14.f : 34.f);
	Builder.ResetTransform();
}

// --- the town ----------------------------------------------------------------------------------

void FShadowGodsSliceArt::BuildTown()
{
	// Houses batched by block, so each block culls on its own.
	TMap<FIntPoint, TArray<int32>> Blocks;
	for (int32 Index = 0; Index < Layout.Buildings.Num(); ++Index)
	{
		const FBuilding& Building = Layout.Buildings[Index];
		if (Building.Style != EBuildingStyle::Farm && Building.Style != EBuildingStyle::Barn)
		{
			Blocks.FindOrAdd(FIntPoint(FMath::FloorToInt(Building.Location.X / 2500.f), FMath::FloorToInt(Building.Location.Y / 2500.f))).Add(Index);
		}
	}
	for (const TPair<FIntPoint, TArray<int32>>& Block : Blocks)
	{
		FShadowGodsMeshBuilder Builder(1000 + Block.Value[0]);
		for (int32 Index : Block.Value)
		{
			AddBuilding(Builder, Layout.Buildings[Index]);
		}
		Spawn(Builder, TEXT("Houses"));
	}

	// Lamp posts along the main streets and the ring street.
	{
		FShadowGodsMeshBuilder Builder(1500);
		for (const FShadowGodsSliceArtLayout::FPlacement& Lamp : Layout.Lamps)
		{
			AddLantern(Builder, Lamp.Location, Lamp.Rotation.Vector());
		}
		Spawn(Builder, TEXT("Lamps"), false, true, FVector::ZeroVector, 16000.f);
	}

	// Barrels, crates and woodpiles at the house fronts; trees in the yards.
	{
		FShadowGodsMeshBuilder Builder(1700);
		for (const FShadowGodsSliceArtLayout::FPlacement& Pile : Layout.Clutter)
		{
			AddClutterPile(Builder, Pile.Location, Pile.Rotation.Yaw, FMath::RoundToInt(Pile.Size));
		}
		Spawn(Builder, TEXT("Clutter"), false, true, FVector::ZeroVector, 12000.f);
	}
	{
		FShadowGodsMeshBuilder Builder(1800);
		int32 Index = 0;
		for (const FShadowGodsSliceArtLayout::FPlacement& Tree : Layout.TownTrees)
		{
			AddTree(Builder, Tree.Location, Tree.Height, Tree.Size, 1800 + Index++, false);
		}
		Spawn(Builder, TEXT("TownTrees"));
	}

	BuildTownWall();
	BuildSquare();
}

void FShadowGodsSliceArt::BuildTownWall()
{
	// Sixteen sides of grey masonry - warmer than the citadel's black stone - with a crenellated
	// walk, round towers with slate caps on the corners, and a gatehouse on each road: the
	// passage under a pointed arch, its portcullis raised, the king's banners, lanterns.
	FShadowGodsMeshBuilder Walls(7500);
	FRandomStream& Random = Walls.GetRandom();
	const float T = CityWallThickness * 0.5f;
	const float H = CityWallHeight;
	for (int32 Side = 0; Side < CityWallSides; ++Side)
	{
		const FVector2D A = CityWallCorner(Side);
		const FVector2D B = CityWallCorner(Side + 1);
		const FVector2D Middle = (A + B) * 0.5f;
		const float HalfLength = static_cast<float>(FVector2D::Distance(A, B)) * 0.5f;
		// Local frame: X along the wall, +Y out of town.
		const FVector2D OutDir = Middle.GetSafeNormal();
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(OutDir.Y, OutDir.X)) - 90.f;
		const FTransform Frame(FRotator(0.f, Yaw, 0.f), FVector(Middle, 0.f));
		Walls.SetTransform(Frame);
		const bool bGate = IsCityGateSide(Side);
		auto Clear = [bGate](float X, float Margin) { return !bGate || FMath::Abs(X) > CityGatehouseHalfWidth + Margin; };

		// The curtain, in up to two runs either side of the gatehouse.
		for (int32 Run = 0; Run < (bGate ? 2 : 1); ++Run)
		{
			const float From = bGate ? (Run == 0 ? -HalfLength : CityGatehouseHalfWidth) : -HalfLength;
			const float To = bGate ? (Run == 0 ? -CityGatehouseHalfWidth : HalfLength) : HalfLength;
			const float Center = (From + To) * 0.5f;
			const float Half = (To - From) * 0.5f;
			Walls.AddBox(Masonry, FVector(Center, 0.f, H * 0.5f), FVector(Half, T, H * 0.5f));
			Walls.AddQuad(Masonry, FVector(From, T + 45.f, 0.f), FVector(To, T + 45.f, 0.f), FVector(To, T, 180.f), FVector(From, T, 180.f), FVector(0.f, 1.f, 0.25f));
			Walls.AddRoughBox(PaleMasonry, FVector(Center, T + 4.f, 186.f), FVector(Half, 8.f, 7.f), 1.f);
			Walls.AddRoughBox(PaleMasonry, FVector(Center, 0.f, H + 6.f), FVector(Half, T + 8.f, 8.f), 1.f);
			// Merlons on the outer edge, a low parapet on the inner.
			for (float X = From + 60.f; X < To - 40.f; X += 115.f)
			{
				Walls.AddRoughBox(Masonry, FVector(X, T - 22.f, H + 52.f), FVector(32.f, 22.f, 40.f), 1.5f);
			}
			Walls.AddRoughBox(Masonry, FVector(Center, -T + 15.f, H + 30.f), FVector(Half, 15.f, 25.f), 1.f);
			// Arrow slits; buttresses on the town side.
			for (float X = From + 250.f; X < To - 150.f; X += 420.f)
			{
				Walls.AddBox(Unlit, FVector(X, T + 1.f, 560.f), FVector(7.f, 4.f, 44.f));
				Walls.AddRoughBox(Masonry, FVector(X + 200.f, -T - 22.f, H * 0.4f), FVector(32.f, 24.f, H * 0.4f), 2.f);
			}
		}

		if (bGate)
		{
			// The gatehouse block over the road, the arch through it.
			const float Depth = 600.f;
			const float GateTop = 1300.f;
			const float Spring = 350.f;
			const float ArchTop = 800.f;
			Walls.SetTransform(FTransform(FVector(0.f, 50.f, 0.f)) * Frame);
			const float PierHalf = (CityGatehouseHalfWidth - CityGateHalfWidth) * 0.5f;
			AddArchway(Walls, CityGateHalfWidth, PierHalf, Depth, Spring, ArchTop, Masonry);
			Walls.AddBox(Masonry, FVector(0.f, 0.f, (ArchTop + GateTop) * 0.5f), FVector(CityGatehouseHalfWidth, Depth * 0.5f, (GateTop - ArchTop) * 0.5f));
			for (int32 Flank = -1; Flank <= 1; Flank += 2)
			{
				Walls.AddBox(Masonry, FVector(Flank * (CityGatehouseHalfWidth - PierHalf), 0.f, (GateTop + 0.f) * 0.5f), FVector(PierHalf, Depth * 0.5f - 2.f, GateTop * 0.5f));
			}
			Walls.AddRoughBox(PaleMasonry, FVector(0.f, 0.f, GateTop + 8.f), FVector(CityGatehouseHalfWidth + 10.f, Depth * 0.5f + 10.f, 10.f), 1.f);
			for (float X = -CityGatehouseHalfWidth + 55.f; X < CityGatehouseHalfWidth - 30.f; X += 110.f)
			{
				for (int32 Face = -1; Face <= 1; Face += 2)
				{
					Walls.AddRoughBox(Masonry, FVector(X, Face * (Depth * 0.5f - 20.f), GateTop + 58.f), FVector(30.f, 20.f, 42.f), 1.5f);
				}
			}
			// Machicolations over the outer arch; the portcullis's teeth showing under its head.
			Walls.AddBox(Masonry, FVector(0.f, Depth * 0.5f + 40.f, 1050.f), FVector(CityGateHalfWidth + 120.f, 40.f, 55.f));
			for (float X = -CityGateHalfWidth - 100.f; X <= CityGateHalfWidth + 101.f; X += 55.f)
			{
				Walls.AddBox(PaleMasonry, FVector(X, Depth * 0.5f + 32.f, 975.f), FVector(10.f, 30.f, 22.f));
			}
			for (float X = -CityGateHalfWidth + 25.f; X < CityGateHalfWidth - 10.f; X += 38.f)
			{
				Walls.AddBeam(Rust, FVector(X, Depth * 0.5f - 30.f, 640.f), FVector(X, Depth * 0.5f - 30.f, 700.f), 6.f);
				Walls.AddCone(Rust, FVector(X, Depth * 0.5f - 30.f, 640.f), FVector(X, Depth * 0.5f - 30.f, 612.f), 5.f, 4);
			}
			Walls.AddBeam(Rust, FVector(-CityGateHalfWidth, Depth * 0.5f - 30.f, 660.f), FVector(CityGateHalfWidth, Depth * 0.5f - 30.f, 660.f), 7.f);
			// The king's banners on the outer face, the town's lanterns either side of the arch.
			for (int32 Flank = -1; Flank <= 1; Flank += 2)
			{
				AddBanner(Walls, FVector(Flank * (CityGateHalfWidth + 170.f), Depth * 0.5f + 12.f, 1180.f), 90.f, 420.f, TEXT("Cloth_Rough:Crimson"), true);
			}
			// A lantern hung in the passage; lantern posts either side of its inner mouth.
			{
				const FVector Hang(0.f, 0.f, 560.f); // in the gatehouse's space (50 cm out from the wall's)
				Walls.AddBeam(Rust, Hang + FVector(0.f, 0.f, 16.f), Hang + FVector(0.f, 0.f, 150.f), 2.5f);
				Walls.AddBox(CandleGlow, Hang, FVector(13.f, 13.f, 17.f));
				Walls.AddCone(Rust, Hang + FVector(0.f, 0.f, 17.f), Hang + FVector(0.f, 0.f, 36.f), 19.f, 4);
				SpawnLight(Frame.TransformPosition(Hang + FVector(0.f, 50.f, 0.f)), FLinearColor(1.f, 0.62f, 0.3f), 1800.f, 1100.f, true);
			}
			for (int32 Flank = -1; Flank <= 1; Flank += 2)
			{
				const FVector Local(Flank * (CityGateHalfWidth + 90.f), 50.f - Depth * 0.5f - 70.f, 0.f);
				Walls.ResetTransform();
				AddLantern(Walls, Frame.TransformPosition(Local), Frame.TransformVector(FVector(-Flank, 0.f, 0.f)));
			}
			Walls.SetTransform(Frame);
			// The gate towers, standing out from the wall either side.
			Walls.ResetTransform();
			for (int32 Flank = -1; Flank <= 1; Flank += 2)
			{
				const FVector Base = Frame.TransformPosition(FVector(Flank * (CityGatehouseHalfWidth - 60.f), 330.f, 0.f));
				AddRoundTower(Walls, Base, CityGateTowerRadius, CityGateTowerHeight, 950.f, Frame.TransformVector(FVector(Flank * 0.4f, 1.f, 0.f)).GetSafeNormal(), CandleGlow, Masonry, true);
			}
		}
		Walls.ResetTransform();

		// The tower on this side's first corner.
		const FVector Corner(A, 0.f);
		AddRoundTower(Walls, Corner, CityTowerRadius, CityTowerHeight, 760.f, Corner.GetSafeNormal2D(), Random.FRand() < 0.4f ? CandleGlow : Unlit, Masonry, true);
	}
	Spawn(Walls, TEXT("TownWall"));
}

void FShadowGodsSliceArt::BuildSquare()
{
	// The market stalls (the trader's first).
	{
		FShadowGodsMeshBuilder Builder(1200);
		for (int32 Index = 0; Index < Layout.Stalls.Num(); ++Index)
		{
			AddStall(Builder, Layout.Stalls[Index], Index == 0);
		}
		// Carts by the stalls, and market piles round the square's edges.
		for (const FShadowGodsSliceArtLayout::FPlacement& Prop : Layout.FarmProps)
		{
			if (Prop.Size == 1.f && FVector2D(Prop.Location).Size() < CityWallRadius)
			{
				AddCart(Builder, Prop.Location, Prop.Rotation.Yaw);
			}
		}
		const FVector Piles[] = { FVector(2150.f, -3900.f, 0.f), FVector(-2150.f, -3700.f, 0.f), FVector(-1150.f, -5000.f, 0.f), FVector(1050.f, -5000.f, 0.f), FVector(1500.f, -2550.f, 0.f) };
		int32 Kind = 0;
		for (const FVector& Pile : Piles)
		{
			AddClutterPile(Builder, Pile, Kind * 37.f, Kind % 3);
			++Kind;
		}
		Spawn(Builder, TEXT("Market"));
	}

	// The fountain: an octagonal basin, two bowls on a column, water in all three.
	{
		FShadowGodsMeshBuilder Builder(1250);
		const FVector C = FountainCenter;
		Builder.AddCylinder(PaleMasonry, C, FountainRadius + 10.f, FountainRadius, 70.f, 8, false, false, 1.f);
		Builder.AddCylinder(PaleMasonry, C + FVector(0.f, 0.f, 70.f), FountainRadius + 16.f, FountainRadius + 16.f, 14.f, 8, true, true);
		Builder.AddCylinder(Masonry, C + FVector(0.f, 0.f, 6.f), FountainRadius - 25.f, FountainRadius - 25.f, 52.f, 8, false, false);
		Builder.AddCylinder(Water, C + FVector(0.f, 0.f, 58.f), FountainRadius - 22.f, FountainRadius - 22.f, 1.f, 16, false, true);
		Builder.AddCylinder(PaleMasonry, C + FVector(0.f, 0.f, 50.f), 58.f, 44.f, 110.f, 10, false, false, 1.f);
		Builder.AddCylinder(PaleMasonry, C + FVector(0.f, 0.f, 160.f), 40.f, 120.f, 30.f, 12, true, true);
		Builder.AddCylinder(Water, C + FVector(0.f, 0.f, 190.f), 108.f, 108.f, 1.f, 12, false, true);
		Builder.AddCylinder(PaleMasonry, C + FVector(0.f, 0.f, 190.f), 26.f, 22.f, 110.f, 8, false, false);
		Builder.AddCylinder(PaleMasonry, C + FVector(0.f, 0.f, 300.f), 20.f, 58.f, 20.f, 10, true, true);
		Builder.AddCylinder(Water, C + FVector(0.f, 0.f, 320.f), 50.f, 50.f, 1.f, 10, false, true);
		Builder.AddCone(Gilt, C + FVector(0.f, 0.f, 320.f), C + FVector(0.f, 0.f, 390.f), 10.f, 6);
		Spawn(Builder, TEXT("Fountain"));
	}

	// The well on the ring street: a stone ring, dark water, a little roof and a bucket.
	{
		FShadowGodsMeshBuilder Builder(1300);
		const FVector C = WellCenter;
		Builder.AddCylinder(Masonry, C, WellRadius + 8.f, WellRadius + 4.f, WellHeight - 8.f, 20, false, false, 2.f, 2);
		for (int32 Block = 0; Block < 14; ++Block)
		{
			const float Angle = 2.f * PI * Block / 14;
			const FVector Spot = C + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * (WellRadius - 4.f) + FVector(0.f, 0.f, WellHeight - 4.f);
			Builder.AddOrientedBox(Masonry, Spot, FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FVector(14.f, 19.f, 7.f), 1.5f);
		}
		Builder.AddCylinder(Water, C + FVector(0.f, 0.f, 60.f), WellRadius - 12.f, WellRadius - 12.f, 1.f, 20, false, true);
		Builder.AddBeam(DarkPlanks, C + FVector(0.f, -WellRadius - 6.f, 0.f), C + FVector(0.f, -WellRadius - 6.f, 240.f), 14.f);
		Builder.AddBeam(DarkPlanks, C + FVector(0.f, WellRadius + 6.f, 0.f), C + FVector(0.f, WellRadius + 6.f, 240.f), 14.f);
		Builder.AddBeam(Planks, C + FVector(0.f, -WellRadius - 20.f, 205.f), C + FVector(0.f, WellRadius + 20.f, 205.f), 10.f);
		Builder.SetTransform(FTransform(FRotator(0.f, 90.f, 0.f), C + FVector(0.f, 0.f, 236.f)));
		Builder.AddGableRoof(Slate, Planks, FVector::ZeroVector, 230.f, 80.f, 55.f, 25.f, 8.f);
		Builder.ResetTransform();
		Builder.AddBeam(Bark, C + FVector(0.f, 20.f, 205.f), C + FVector(0.f, 20.f, 150.f), 2.f);
		Builder.AddCylinder(Planks, C + FVector(0.f, 20.f, 128.f), 12.f, 14.f, 22.f, 10, true, false);
		Spawn(Builder, TEXT("Well"));
	}

	// The Shrine of the Vale: stepped base, banded pillar, a held light, candles.
	if (const FVector* ShrinePoint = PointsOfInterest.Find(UShadowGodsSliceWorldSubsystem::POI_MillhavenShrine))
	{
		FShadowGodsMeshBuilder Builder(1400);
		const FVector P = *ShrinePoint + ShrinePillarOffset - FVector(0.f, 0.f, ShrinePoint->Z);
		Builder.AddCylinder(Masonry, P, 112.f, 108.f, 18.f, 20, false, true, 1.5f);
		Builder.AddCylinder(Masonry, P + FVector(0.f, 0.f, 18.f), 86.f, 82.f, 18.f, 20, false, true, 1.5f);
		Builder.AddCylinder(Masonry, P + FVector(0.f, 0.f, 36.f), 62.f, 58.f, 16.f, 20, false, true, 1.f);
		Builder.AddCylinder(Masonry, P + FVector(0.f, 0.f, 52.f), 34.f, 30.f, 222.f, 16, false, false, 1.f, 4);
		for (float Z : { 80.f, 160.f, 250.f })
		{
			Builder.AddCylinder(Rock, P + FVector(0.f, 0.f, Z), 37.f - Z * 0.012f, 37.f - Z * 0.012f, 9.f, 16, true, true);
		}
		Builder.AddCylinder(Masonry, P + FVector(0.f, 0.f, 274.f), 30.f, 46.f, 22.f, 16, false, true);
		Builder.AddBlob(TEXT("Glow_Shrine"), P + FVector(0.f, 0.f, 334.f), FVector(28.f), 2, 0.06f, 2.f);
		for (int32 Prong = 0; Prong < 3; ++Prong)
		{
			const float Angle = 2.f * PI * Prong / 3;
			const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			Builder.AddCone(Steel, P + Out * 40.f + FVector(0.f, 0.f, 294.f), P + Out * 18.f + FVector(0.f, 0.f, 370.f), 5.f, 6);
		}
		for (int32 Candle = 0; Candle < 9; ++Candle)
		{
			const float Angle = 2.f * PI * Candle / 9 + 0.3f;
			const float Height = 10.f + (Candle % 3) * 6.f;
			const FVector Spot = P + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * 74.f + FVector(0.f, 0.f, 36.f);
			Builder.AddCylinder(Bone, Spot, 3.5f, 3.2f, Height, 8, false, true);
			Builder.AddBlob(CandleGlow, Spot + FVector(0.f, 0.f, Height + 3.f), FVector(1.6f, 1.6f, 3.f), 1, 0.f, 1.f);
		}
		Spawn(Builder, TEXT("Shrine"));
		SpawnLight(P + FVector(0.f, 0.f, 60.f), FLinearColor(1.f, 0.7f, 0.35f), 900.f, 350.f, true);
	}

	// Lanterns along the processional way to the stair, and round the square's edges; tall
	// banner poles at its corners.
	{
		FShadowGodsMeshBuilder Builder(1550);
		struct FPost { FVector2D Spot; FVector2D Arm; };
		const FPost Posts[] = {
			{ FVector2D(620.f, -3700.f), FVector2D(-1.f, 0.f) },
			{ FVector2D(-620.f, -3700.f), FVector2D(1.f, 0.f) },
			{ FVector2D(620.f, -4750.f), FVector2D(-1.f, 0.f) },
			{ FVector2D(-620.f, -4750.f), FVector2D(1.f, 0.f) },
			{ FVector2D(2200.f, -2500.f), FVector2D(-1.f, 0.f) },
			{ FVector2D(-2200.f, -2500.f), FVector2D(1.f, 0.f) },
			{ FVector2D(CastleRingOuter - 150.f, 900.f), FVector2D(-1.f, 0.f) },
			{ FVector2D(-CastleRingOuter + 150.f, 900.f), FVector2D(1.f, 0.f) },
			{ FVector2D(900.f, CastleRingOuter - 150.f), FVector2D(0.f, -1.f) },
			{ FVector2D(-900.f, CastleRingOuter - 150.f), FVector2D(0.f, -1.f) },
		};
		for (const FPost& Post : Posts)
		{
			AddLantern(Builder, FVector(Post.Spot, 0.f), FVector(Post.Arm, 0.f));
		}
		for (int32 SX = -1; SX <= 1; SX += 2)
		{
			const FVector Pole(SX * 2150.f, GateSquareY.X + 150.f, 0.f);
			Builder.AddRoughBox(Masonry, Pole + FVector(0.f, 0.f, 25.f), FVector(35.f, 35.f, 25.f), 1.f);
			Builder.AddBeam(DarkPlanks, Pole + FVector(0.f, 0.f, 50.f), Pole + FVector(0.f, 0.f, 820.f), 12.f);
			Builder.AddCone(Gilt, Pole + FVector(0.f, 0.f, 820.f), Pole + FVector(0.f, 0.f, 870.f), 9.f, 6);
			AddBanner(Builder, Pole + FVector(0.f, 0.f, 790.f), 90.f, 380.f, TEXT("Cloth_Rough:Crimson"), true);
		}
		Spawn(Builder, TEXT("SquareLamps"));
	}
}

// --- outside the walls -------------------------------------------------------------------------

void FShadowGodsSliceArt::BuildOutskirts()
{
	// The windmill on its hill: a stone tower, thatched cap and turning sails facing the town.
	{
		const float Ground = GetGroundHeight(MillCenter);
		const FVector Mill(MillCenter.X, MillCenter.Y, Ground);
		FShadowGodsMeshBuilder Builder(1100);
		Builder.AddCylinder(Masonry, Mill - FVector(0.f, 0.f, 120.f), MillRadius + 22.f, MillRadius + 15.f, 120.f, 24, false, false, 4.f);
		Builder.AddCylinder(Masonry, Mill, MillRadius + 15.f, MillRadius - 10.f, MillHeight - 20.f, 24, false, false, 4.f, 6);
		for (float Z : { 280.f, 600.f })
		{
			Builder.AddCylinder(Rock, Mill + FVector(0.f, 0.f, Z), MillRadius + 14.f - Z * 0.028f, MillRadius + 12.f - Z * 0.028f, 22.f, 24, false, true);
		}
		Builder.AddCylinder(Thatch, Mill + FVector(0.f, 0.f, MillHeight - 30.f), MillRadius + 45.f, MillRadius + 40.f, 40.f, 24, true, false);
		Builder.AddCone(Thatch, Mill + FVector(0.f, 0.f, MillHeight + 10.f), Mill + FVector(0.f, 0.f, MillHeight + 330.f), MillRadius + 40.f, 24);

		const FVector ToTown = (-Mill).GetSafeNormal2D();
		const FVector Right(-ToTown.Y, ToTown.X, 0.f);
		const FVector DoorBase = Mill + ToTown * (MillRadius + 8.f);
		Builder.SetTransform(FTransform(ToTown.Rotation(), DoorBase));
		Builder.AddBox(DarkPlanks, FVector(0.f, 0.f, 110.f), FVector(6.f, 55.f, 110.f));
		Builder.AddBeam(Planks, FVector(4.f, -62.f, 0.f), FVector(4.f, -62.f, 228.f), 14.f);
		Builder.AddBeam(Planks, FVector(4.f, 62.f, 0.f), FVector(4.f, 62.f, 228.f), 14.f);
		Builder.AddBeam(Planks, FVector(4.f, -68.f, 228.f), FVector(4.f, 68.f, 228.f), 16.f);
		Builder.AddBox(CandleGlow, FVector(-6.f, 0.f, 470.f), FVector(4.f, 22.f, 30.f));
		Builder.ResetTransform();
		AddBarrel(Builder, DoorBase + Right * 110.f + ToTown * 30.f);
		for (int32 Sack = 0; Sack < 3; ++Sack)
		{
			Builder.AddBlob(Sackcloth, DoorBase - Right * (100.f + Sack * 30.f) + ToTown * 40.f + FVector(0.f, 0.f, 22.f + (Sack == 2 ? 30.f : 0.f)), FVector(24.f, 20.f, 26.f), 1, 0.15f, 2.f, -0.5f);
		}
		Spawn(Builder, TEXT("Mill"));

		// Sails: their own movable actor, turning slowly.
		FShadowGodsMeshBuilder Sails(1101);
		Sails.AddCylinder(DarkPlanks, FVector(-30.f, 0.f, 0.f), 26.f, 22.f, 1.f, 12, false, false);
		Sails.SetTransform(FTransform(FRotator(90.f, 0.f, 0.f), FVector::ZeroVector));
		Sails.AddCylinder(DarkPlanks, FVector(0.f, 0.f, -40.f), 24.f, 24.f, 80.f, 12, true, true);
		Sails.ResetTransform();
		for (int32 Arm = 0; Arm < 4; ++Arm)
		{
			const float Angle = Arm * 90.f + 15.f;
			const FVector Direction(0.f, FMath::Cos(FMath::DegreesToRadians(Angle)), FMath::Sin(FMath::DegreesToRadians(Angle)));
			const FVector Across(0.f, -Direction.Z, Direction.Y);
			Sails.AddBeam(DarkPlanks, Direction * 20.f, Direction * 480.f, 14.f);
			for (float Distance = 120.f; Distance <= 460.f; Distance += 68.f)
			{
				Sails.AddBeam(Planks, Direction * Distance, Direction * Distance + Across * 95.f, 6.f);
			}
			Sails.AddBeam(Planks, Direction * 110.f + Across * 95.f, Direction * 470.f + Across * 95.f, 6.f);
			Sails.SetTransform(FTransform(FRotationMatrix::MakeFromXZ(FVector::ForwardVector, Direction).Rotator(), Direction * 290.f + Across * 50.f + FVector(4.f, 0.f, 0.f)));
			Sails.AddBox(TEXT("Cloth_Rough:Umber"), FVector::ZeroVector, FVector(1.5f, 44.f, 170.f));
			Sails.ResetTransform();
		}
		if (AActor* SailActor = Spawn(Sails, TEXT("MillSails"), true))
		{
			SailActor->SetActorLocationAndRotation(Mill + ToTown * (MillRadius + 40.f) + FVector(0.f, 0.f, 760.f), ToTown.Rotation());
			URotatingMovementComponent* Rotation = NewObject<URotatingMovementComponent>(SailActor);
			Rotation->RotationRate = FRotator(0.f, 0.f, 9.f);
			Rotation->RegisterComponent();
		}
	}

	// The farmsteads: farmhouses and barns, haystacks, carts, paddock fences.
	{
		FShadowGodsMeshBuilder Builder(9000);
		FRandomStream& Random = Builder.GetRandom();
		for (const FBuilding& Building : Layout.Buildings)
		{
			if (Building.Style == EBuildingStyle::Farm || Building.Style == EBuildingStyle::Barn)
			{
				AddFarmBuilding(Builder, Building);
			}
		}
		for (const FShadowGodsSliceArtLayout::FPlacement& Prop : Layout.FarmProps)
		{
			const int32 Kind = FMath::RoundToInt(Prop.Size);
			const FVector Base = Prop.Location;
			if (Kind == 0)
			{
				// A haystack: a thatched drum under a cone, a pole through it.
				Builder.AddCylinder(Thatch, Base - FVector(0.f, 0.f, 20.f), 150.f, 165.f, 200.f, 12, false, false, 6.f, 2);
				Builder.AddCone(Thatch, Base + FVector(0.f, 0.f, 175.f), Base + FVector(0.f, 0.f, 360.f), 175.f, 12);
				Builder.AddBeam(DarkPlanks, Base + FVector(0.f, 0.f, 300.f), Base + FVector(0.f, 0.f, 430.f), 8.f);
			}
			else if (Kind == 1 && FVector2D(Base).Size() > CityWallRadius)
			{
				AddCart(Builder, Base, Prop.Rotation.Yaw);
			}
			else if (Kind == 2)
			{
				// A paddock: three sides of posts and rails, following the ground.
				const FTransform Frame(Prop.Rotation, FVector(FVector2D(Base), 0.f));
				const float Half = Prop.Height * 0.5f;
				const FVector Corners[] = { FVector(-Half, -500.f, 0.f), FVector(-Half, 500.f, 0.f), FVector(Half, 500.f, 0.f), FVector(Half, -500.f, 0.f) };
				for (int32 Edge = 0; Edge < 3; ++Edge)
				{
					const FVector From = Frame.TransformPosition(Corners[Edge]);
					const FVector To = Frame.TransformPosition(Corners[Edge + 1]);
					const int32 Posts = FMath::Max(1, FMath::RoundToInt(FVector::Dist2D(From, To) / 260.f));
					FVector Previous;
					for (int32 Post = 0; Post <= Posts; ++Post)
					{
						FVector Spot = FMath::Lerp(From, To, static_cast<float>(Post) / Posts);
						Spot.Z = GetGroundHeight(Spot);
						Builder.AddBeam(DarkPlanks, Spot - FVector(0.f, 0.f, 20.f), Spot + FVector(Random.FRandRange(-4.f, 4.f), Random.FRandRange(-4.f, 4.f), 125.f), 11.f);
						if (Post > 0)
						{
							for (float RailZ : { 55.f, 105.f })
							{
								Builder.AddBeam(Planks, Previous + FVector(0.f, 0.f, RailZ), Spot + FVector(0.f, 0.f, RailZ + Random.FRandRange(-6.f, 6.f)), 7.f);
							}
						}
						Previous = Spot;
					}
				}
			}
			else if (Kind == 3)
			{
				// The gallows: two posts, a beam, a noose; a crow-picked cage.
				const FTransform Frame(Prop.Rotation, Base);
				Builder.SetTransform(Frame);
				Builder.AddRoughBox(Planks, FVector(0.f, 0.f, 40.f), FVector(150.f, 110.f, 40.f), 1.5f);
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					Builder.AddBeam(DarkPlanks, FVector(Side * 120.f, 0.f, 80.f), FVector(Side * 120.f, 0.f, 420.f), 16.f);
				}
				Builder.AddBeam(DarkPlanks, FVector(-150.f, 0.f, 410.f), FVector(150.f, 0.f, 410.f), 18.f);
				Builder.AddBeam(Sackcloth, FVector(-40.f, 0.f, 400.f), FVector(-40.f, 0.f, 300.f), 2.5f);
				TArray<FVector> Loop;
				TArray<float> Radii;
				for (int32 Step = 0; Step <= 12; ++Step)
				{
					const float Angle = 2.f * PI * Step / 12;
					Loop.Add(FVector(-40.f + FMath::Cos(Angle) * 12.f, 0.f, 288.f + FMath::Sin(Angle) * 14.f));
					Radii.Add(2.5f);
				}
				Builder.AddTube(Sackcloth, Loop, Radii, 5, false);
				Builder.AddBeam(Rust, FVector(70.f, 0.f, 400.f), FVector(70.f, 0.f, 330.f), 2.f);
				for (int32 Bar = 0; Bar < 8; ++Bar)
				{
					const float Angle = 2.f * PI * Bar / 8;
					Builder.AddBeam(Rust, FVector(70.f + FMath::Cos(Angle) * 32.f, FMath::Sin(Angle) * 32.f, 200.f), FVector(70.f + FMath::Cos(Angle) * 30.f, FMath::Sin(Angle) * 30.f, 330.f), 2.5f);
				}
				Builder.ResetTransform();
			}
			else if (Kind == 4)
			{
				// A wayside shrine: a stone post with a niche and a candle, a little roof.
				const FTransform Frame(Prop.Rotation, Base);
				Builder.SetTransform(Frame);
				Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, 20.f), FVector(70.f, 70.f, 20.f), 2.f);
				Builder.AddRoughBox(Masonry, FVector(0.f, 0.f, 140.f), FVector(32.f, 32.f, 110.f), 2.f);
				Builder.AddBox(Unlit, FVector(0.f, 30.f, 190.f), FVector(16.f, 4.f, 26.f));
				Builder.AddBlob(CandleGlow, FVector(0.f, 30.f, 175.f), FVector(3.f, 3.f, 5.f), 1, 0.f, 1.f);
				Builder.SetTransform(FTransform(FRotator(0.f, 90.f, 0.f), FVector(0.f, 0.f, 250.f)) * Frame);
				Builder.AddGableRoof(Slate, Masonry, FVector::ZeroVector, 80.f, 80.f, 45.f, 10.f, 6.f);
				Builder.ResetTransform();
			}
		}
		Spawn(Builder, TEXT("Farms"), false, true, FVector::ZeroVector, 30000.f);
	}

	// Hedgerows and the odd scarecrow round the fields.
	{
		FShadowGodsMeshBuilder Builder(9100);
		FRandomStream& Random = Builder.GetRandom();
		for (const FShadowGodsSliceArtLayout::FPlacement& Field : Layout.Fields)
		{
			const FTransform Frame(Field.Rotation, FVector(FVector2D(Field.Location), 0.f));
			const FVector Corners[] = { FVector(-Field.Height, -Field.Size, 0.f), FVector(Field.Height, -Field.Size, 0.f), FVector(Field.Height, Field.Size, 0.f), FVector(-Field.Height, Field.Size, 0.f) };
			for (int32 Edge = 0; Edge < 4; ++Edge)
			{
				if (Edge == 3 && Random.FRand() < 0.6f)
				{
					continue; // the gate side
				}
				const FVector From = Frame.TransformPosition(Corners[Edge]);
				const FVector To = Frame.TransformPosition(Corners[(Edge + 1) % 4]);
				const float Length = FVector::Dist2D(From, To);
				for (float Distance = 0.f; Distance < Length; Distance += Random.FRandRange(85.f, 115.f))
				{
					FVector Spot = FMath::Lerp(From, To, Distance / Length);
					Spot.Z = GetGroundHeight(Spot);
					const float Size = Random.FRandRange(105.f, 150.f);
					Builder.AddBlob(Random.FRand() < 0.75f ? FName(TEXT("Foliage_Autumn:Dark")) : Needles, Spot + FVector(0.f, 0.f, Size * 0.4f), FVector(Size * 1.15f, Size * 1.05f, Size * 0.85f), 1, 0.35f, 2.6f, -0.5f);
					if (Random.FRand() < 0.1f)
					{
						AddTree(Builder, Spot, Random.FRandRange(380.f, 520.f), Random.FRandRange(150.f, 210.f), static_cast<int32>(Distance) + Edge * 97, false, true);
					}
				}
			}
			if (Random.FRand() < 0.6f)
			{
				FVector Spot = Frame.TransformPosition(FVector(Random.FRandRange(-0.5f, 0.5f) * Field.Height, Random.FRandRange(-0.5f, 0.5f) * Field.Size, 0.f));
				Spot.Z = GetGroundHeight(Spot);
				Builder.AddBeam(DarkPlanks, Spot - FVector(0.f, 0.f, 20.f), Spot + FVector(0.f, 0.f, 220.f), 8.f);
				Builder.AddBeam(DarkPlanks, Spot + FVector(0.f, -70.f, 170.f), Spot + FVector(0.f, 70.f, 170.f), 6.f);
				Builder.AddBox(Sackcloth, Spot + FVector(0.f, 0.f, 150.f), FVector(10.f, 30.f, 40.f));
				Builder.AddBlob(Sackcloth, Spot + FVector(0.f, 0.f, 215.f), FVector(13.f), 1, 0.15f, 2.f);
				Builder.AddCone(Thatch, Spot + FVector(0.f, 0.f, 222.f), Spot + FVector(0.f, 0.f, 255.f), 26.f, 8);
			}
		}
		Spawn(Builder, TEXT("Hedgerows"), false, true, FVector::ZeroVector, 30000.f);
	}
}
