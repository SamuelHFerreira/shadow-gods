#include "World/ShadowGodsSliceArt.h"
#include "World/ShadowGodsGaleportLayout.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "Art/ShadowGodsWorldEventToggleComponent.h"
#include "Art/ShadowGodsAirshipComponent.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Art/ShadowGodsBerthComponent.h"
#include "Items/ShadowGodsVessels.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/PointLight.h"
#include "Engine/World.h"
#include "GameFramework/RotatingMovementComponent.h"
#include "GameplayTagContainer.h"
#include "ProceduralMeshComponent.h"
#include "ShadowGods.h"

// Greyspire and Galeport: the mountain's cliffs and crag, the sky-harbour on its summit - pale
// limestone and whitewash under verdigris copper, brass and aether light - its piers and the
// airships moored and circling, the players' ships at their berths, and the mooring masts down in
// the Vale. Original designs: the reference boards only set the mood (warm stone, copper, canvas
// envelopes, teal glow).

using namespace ShadowGodsSliceLayout;
using namespace ShadowGodsSliceArtPrivate;
using namespace ShadowGodsGaleport;
using FBuilding = FShadowGodsSliceArtLayout::FBuilding;
using EBuildingStyle = FShadowGodsSliceArtLayout::EBuildingStyle;

namespace ShadowGodsGaleportArt
{
	const FName Ashlar(TEXT("Stone_Masonry:Pale"));
	const FName Ashlar2(TEXT("Stone_Masonry:Bone"));
	const FName Granite(TEXT("Stone_Masonry:Ash"));
	const FName Brick(TEXT("Stone_Masonry:Crimson"));
	const FName Copper(TEXT("Roof_Slate:Copper"));
	const FName DarkSlate(TEXT("Roof_Slate:Dark"));
	const FName Brass(TEXT("Metal_DarkSteel:Gold"));
	const FName Iron(TEXT("Metal_DarkSteel"));
	const FName Aether(TEXT("Glow_Aether"));
	const FName AetherDim(TEXT("Glow_Aether:Dim"));
	/** Light through tall windows, which would blaze even dimmed. */
	const FName FaintGlow(TEXT("Glow_Candle:Faint"));
	const FName AetherFaint(TEXT("Glow_Aether:Faint"));
	/** Beaten copper (the stills); verdigris copper is the roofs' Copper. */
	const FName CopperMetal(TEXT("Metal_DarkSteel:Umber"));
	const FName Navy(TEXT("Cloth_Rough:Navy"));
	const FName Crimson(TEXT("Cloth_Rough:Crimson"));
	const FName Canvas(TEXT("Cloth_Rough:Pale"));
	const FName Ochre(TEXT("Cloth_Rough:Umber"));
	const FName Rope(TEXT("Cloth_Rough:Umber"));
	const FName Moss(TEXT("Foliage_Dark:Ash"));
	const FName Washes[] = { FName(TEXT("Plaster_Daub:Pale")), FName(TEXT("Plaster_Daub:Bone")), FName(TEXT("Plaster_Daub")), FName(TEXT("Plaster_Daub:Ash")), FName(TEXT("Plaster_Daub:Pale")) };
	const FName Roofs[] = { Copper, Copper, Copper, DarkSlate, FName(TEXT("Roof_Slate:Teal")) };
	const FName Awnings[] = { Navy, Crimson, Canvas, Ochre, FName(TEXT("Cloth_Rough:Teal")) };

	/** A unit vector across Out in the horizontal plane (Out itself horizontal). */
	FVector Across(const FVector& Out)
	{
		return FVector::CrossProduct(FVector::UpVector, Out).GetSafeNormal();
	}

	/** A horizontal ring of radius Radius round Center, as tube points. */
	TArray<FVector> Ring(const FVector& Center, float RadiusX, float RadiusY, int32 Steps, float StartAngle = 0.f)
	{
		TArray<FVector> Points;
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const float Angle = StartAngle + 2.f * PI * Step / Steps;
			Points.Add(Center + FVector(FMath::Cos(Angle) * RadiusX, FMath::Sin(Angle) * RadiusY, 0.f));
		}
		return Points;
	}

	TArray<float> Same(int32 Count, float Value)
	{
		TArray<float> Out;
		Out.Init(Value, Count);
		return Out;
	}
}

using namespace ShadowGodsGaleportArt;

struct FShadowGodsSliceArt::FAirship
{
	float Length = 2600.f;
	float Beam = 520.f;
	float Depth = 250.f;
	float EnvelopeLength = 2900.f;
	float EnvelopeRadius = 430.f;
	/** The envelope's axis above the deck. */
	float EnvelopeHeight = 900.f;
	FName Hull = DarkPlanks;
	FName Trim = Brass;
	FName Envelope = Canvas;
	FName Bands = Navy;
	FName Cells = Aether;
	/** 2: twin envelopes side by side (a heavy hauler). */
	int32 Envelopes = 1;
	bool bFigurehead = false;
	bool bGuns = false;
	/** The hull on the slipway: keel and ribs, half planked, no envelope or rigging. */
	bool bFrameOnly = false;
	int32 Seed = 0;
	/** The kit ship drawn instead when the art plugin has her (UShadowGodsAirshipComponent::GetKitPath). */
	const TCHAR* Kit = nullptr;
};

// --- shared pieces ------------------------------------------------------------------------------

void FShadowGodsSliceArt::AddPorthole(FShadowGodsMeshBuilder& Builder, const FVector& Center, const FVector& Out, float Radius, bool bLit)
{
	const FVector Side = Across(Out);
	TArray<FVector> Rim;
	for (int32 Step = 0; Step <= 16; ++Step)
	{
		const float Angle = 2.f * PI * Step / 16;
		Rim.Add(Center + Out * 3.f + Side * FMath::Cos(Angle) * Radius + FVector::UpVector * FMath::Sin(Angle) * Radius);
	}
	Builder.AddTube(Brass, Rim, Same(Rim.Num(), 4.5f), 6, false);
	Builder.AddBlob(bLit ? DimGlow : Unlit, Center, FVector(2.f, 2.f, 2.f) + (Side.GetAbs() + FVector::UpVector) * (Radius - 2.f), 1, 0.f, 1.f);
	// The cross of glazing bars.
	Builder.AddBeam(Brass, Center + Out * 2.f - Side * Radius, Center + Out * 2.f + Side * Radius, 2.f);
	Builder.AddBeam(Brass, Center + Out * 2.f - FVector::UpVector * Radius, Center + Out * 2.f + FVector::UpVector * Radius, 2.f);
}

void FShadowGodsSliceArt::AddAetherLamp(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Height, bool bLight)
{
	if (const UStaticMesh* Lamp = GetHarbourProp(TEXT("LampPost")))
	{
		// The kit's lamp, scaled whole so its globe stands where this one's would.
		const FTransform& Space = Builder.GetTransform();
		const UStaticMeshSocket* Light = Lamp->FindSocket(TEXT("light"));
		const float Scale = (Height - 20.f) / FMath::Max(Light ? static_cast<float>(Light->RelativeLocation.Z) : 384.5f, 1.f);
		KitLamps.Add(FTransform(Space.GetRotation(), Space.TransformPosition(Base), FVector(Scale)));
		if (bLight)
		{
			SpawnLight(Base + FVector(0.f, 0.f, Height - 20.f), FLinearColor(0.35f, 1.f, 0.9f), 900.f, 1100.f, false);
		}
		return;
	}
	Builder.AddCylinder(Granite, Base, 22.f, 18.f, 30.f, 8, false, true);
	Builder.AddCylinder(Iron, Base + FVector(0.f, 0.f, 30.f), 7.f, 5.f, Height - 70.f, 8, false, false);
	for (float Z : { 60.f, Height * 0.6f })
	{
		Builder.AddCylinder(Brass, Base + FVector(0.f, 0.f, Z), 9.f, 9.f, 6.f, 8, true, true);
	}
	const FVector Globe = Base + FVector(0.f, 0.f, Height - 20.f);
	Builder.AddBlob(Aether, Globe, FVector(17.f, 17.f, 21.f), 1, 0.f, 1.f);
	for (int32 Strut = 0; Strut < 4; ++Strut)
	{
		const FVector Out = FRotator(0.f, 45.f + 90.f * Strut, 0.f).Vector();
		Builder.AddBeam(Brass, Globe + Out * 17.f - FVector(0.f, 0.f, 22.f), Globe + Out * 18.f + FVector(0.f, 0.f, 18.f), 2.f);
	}
	Builder.AddCone(Iron, Globe + FVector(0.f, 0.f, 20.f), Globe + FVector(0.f, 0.f, 44.f), 22.f, 8);
	Builder.AddBlob(Brass, Globe + FVector(0.f, 0.f, 48.f), FVector(4.f), 1, 0.f, 1.f);
	if (bLight)
	{
		SpawnLight(Globe, FLinearColor(0.35f, 1.f, 0.9f), 900.f, 1100.f, false);
	}
}

void FShadowGodsSliceArt::SpawnKitLamps()
{
	UStaticMesh* Lamp = GetHarbourProp(TEXT("LampPost"));
	if (!Lamp || KitLamps.Num() == 0)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.Name = MakeUniqueObjectName(World.PersistentLevel, AActor::StaticClass(), TEXT("Art_GaleportLamps"));
	AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Actor)
	{
		return;
	}
	// One component per lamp, not an instanced mesh: the kit's material (M_SG_Kit) isn't flagged for
	// instanced static meshes, and a game build would draw them with the default material.
	USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	for (const FTransform& Transform : KitLamps)
	{
		UStaticMeshComponent* Post = NewObject<UStaticMeshComponent>(Actor);
		Post->SetMobility(EComponentMobility::Static);
		Post->SetStaticMesh(Lamp);
		Post->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Post->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Post->SetCanEverAffectNavigation(false);
		Post->SetupAttachment(Root);
		Post->SetWorldTransform(Transform);
		Post->RegisterComponent();
	}
	UE_LOG(LogShadowGods, Log, TEXT("Art: %d kit lamps in Galeport."), KitLamps.Num());
	KitLamps.Reset();
}

// --- houses --------------------------------------------------------------------------------------

void FShadowGodsSliceArt::AddHarborHouse(FShadowGodsMeshBuilder& Builder, const FBuilding& House)
{
	// Local frame: X along the street, +Y the front (to the street), Z up from the street.
	FRandomStream Random(House.Seed);
	const FTransform Frame(FRotator(0.f, House.Yaw, 0.f), House.Location);
	Builder.SetTransform(Frame);

	const float HW = House.Width * 0.5f;
	const float HD = House.Depth * 0.5f;
	const int32 Storeys = FMath::Clamp(House.Storeys, 1, 4);
	const float GroundStorey = 380.f;
	const float Upper = 290.f;
	auto Bottom = [&](int32 Storey) { return Storey == 0 ? 0.f : GroundStorey + (Storey - 1) * Upper; };
	auto Top = [&](int32 Storey) { return GroundStorey + Storey * Upper; };
	const float Eaves = Top(Storeys - 1);
	const FName Wash = Washes[Random.RandRange(0, UE_ARRAY_COUNT(Washes) - 1)];
	const FName Stone = Random.FRand() < 0.5f ? Ashlar : Ashlar2;
	const FName Roofing = Roofs[Random.RandRange(0, UE_ARRAY_COUNT(Roofs) - 1)];
	const float LitChance = Random.FRand() < 0.55f ? 0.55f : 0.2f;

	// Foundations into the rock, a rusticated stone ground storey, washed upper storeys.
	Builder.AddRoughBox(Granite, FVector(0.f, 0.f, -70.f), FVector(HW + 10.f, HD + 10.f, 80.f), 2.f);
	Builder.AddBox(Stone, FVector(0.f, 0.f, GroundStorey * 0.5f), FVector(HW, HD, GroundStorey * 0.5f));
	for (float Z = 58.f; Z < GroundStorey - 30.f; Z += 58.f)
	{
		for (int32 Face = -1; Face <= 1; Face += 2)
		{
			Builder.AddBox(Granite, FVector(0.f, Face * (HD + 1.f), Z), FVector(HW + 1.f, 1.5f, 2.5f));
		}
	}
	for (int32 Storey = 1; Storey < Storeys; ++Storey)
	{
		Builder.AddBox(Wash, FVector(0.f, 0.f, (Bottom(Storey) + Top(Storey)) * 0.5f), FVector(HW, HD, Upper * 0.5f));
		Builder.AddBox(Granite, FVector(0.f, 0.f, Bottom(Storey) + 5.f), FVector(HW + 7.f, HD + 7.f, 8.f));
	}
	// Quoins up the corners, long and short in turn.
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			int32 Course = 0;
			for (float Z = GroundStorey + 10.f; Z < Eaves - 30.f; Z += 52.f, ++Course)
			{
				const bool bLong = Course % 2 == 0;
				Builder.AddBox(Stone, FVector(SX * (HW - (bLong ? 26.f : 15.f) + 3.f), SY * (HD - (bLong ? 15.f : 26.f) + 3.f), Z + 23.f), FVector(bLong ? 26.f : 15.f, bLong ? 15.f : 26.f, 23.f));
			}
		}
	}
	Builder.AddBox(Granite, FVector(0.f, 0.f, Eaves - 7.f), FVector(HW + 16.f, HD + 16.f, 11.f));

	// Windows in bays; a round porthole on the top floor of the taller houses; the door in its bay.
	const int32 Bays = FMath::Max(1, FMath::FloorToInt((House.Width - 80.f) / 170.f));
	const float BayWidth = (House.Width - 80.f) / Bays;
	const int32 DoorBay = Random.RandRange(0, Bays - 1);
	auto BayX = [&](int32 Bay) { return -HW + 40.f + (Bay + 0.5f) * BayWidth; };
	const bool bPortholes = Storeys >= 3 && Random.FRand() < 0.6f;
	for (int32 Storey = 0; Storey < Storeys; ++Storey)
	{
		for (int32 Face = -1; Face <= 1; Face += 2)
		{
			const FVector Out(0.f, Face, 0.f);
			for (int32 Bay = 0; Bay < Bays; ++Bay)
			{
				if (Storey == 0 && Face > 0 && Bay == DoorBay)
				{
					continue;
				}
				const float X = BayX(Bay);
				const float Z = Storey == 0 ? 195.f : Bottom(Storey) + 150.f;
				const bool bLit = Random.FRand() < LitChance;
				if (bPortholes && Storey == Storeys - 1)
				{
					AddPorthole(Builder, FVector(X, Face * (HD + 1.f), Z), Out, FMath::Min(34.f, BayWidth * 0.25f), bLit);
				}
				else
				{
					AddWindow(Builder, FVector(X, Face * (HD + 1.f), Z), FVector(1.f, 0.f, 0.f), Out, FMath::Min(32.f, BayWidth * 0.27f), Storey == 0 ? 50.f : 62.f, bLit, Storey == 0 ? Granite : Stone, false);
				}
			}
		}
		// A window in each end wall, mid-depth.
		if (Storey > 0)
		{
			for (int32 End = -1; End <= 1; End += 2)
			{
				AddWindow(Builder, FVector(End * (HW + 1.f), 0.f, Bottom(Storey) + 150.f), FVector(0.f, 1.f, 0.f), FVector(End, 0.f, 0.f), 26.f, 56.f, Random.FRand() < LitChance * 0.6f, Stone, false);
			}
		}
	}

	// The door: a round-headed doorway in a stone surround, steps, and an aether lamp beside it.
	{
		const float X = BayX(DoorBay);
		const float FrontY = HD + 2.f;
		Builder.AddBox(DarkPlanks, FVector(X, FrontY, 115.f), FVector(52.f, 4.f, 115.f));
		const FTransform Saved = Builder.GetTransform();
		Builder.SetTransform(FTransform(FMatrix(FVector(1.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(0.f, -1.f, 0.f), FVector(X, FrontY + 3.f, 230.f)) ) * Saved);
		Builder.AddExtrudedPolygon(Granite, { FVector2D(-66.f, 0.f), FVector2D(-58.f, 34.f), FVector2D(-34.f, 58.f), FVector2D(0.f, 66.f), FVector2D(34.f, 58.f), FVector2D(58.f, 34.f), FVector2D(66.f, 0.f) }, 10.f, 2.f);
		Builder.AddExtrudedPolygon(DimGlow, { FVector2D(-48.f, 0.f), FVector2D(-40.f, 26.f), FVector2D(0.f, 46.f), FVector2D(40.f, 26.f), FVector2D(48.f, 0.f) }, 12.f, 0.f);
		Builder.SetTransform(Saved);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Builder.AddBox(Granite, FVector(X + Side * 62.f, FrontY + 4.f, 115.f), FVector(10.f, 6.f, 117.f));
		}
		Builder.AddRoughBox(Granite, FVector(X, HD + 38.f, 8.f), FVector(78.f, 34.f, 8.f), 1.f);
		const FVector Bracket(X + 92.f, FrontY, 255.f);
		Builder.AddBeam(Iron, Bracket, Bracket + FVector(0.f, 38.f, 0.f), 4.f);
		Builder.AddBlob(AetherDim, Bracket + FVector(0.f, 38.f, -22.f), FVector(9.f, 9.f, 12.f), 1, 0.f, 1.f);
		Builder.AddCone(Iron, Bracket + FVector(0.f, 38.f, -10.f), Bracket + FVector(0.f, 38.f, 6.f), 13.f, 6);
	}

	// A balcony on an upper floor: a stone slab on brackets, an iron railing, a flower box.
	if (Storeys >= 2 && Random.FRand() < 0.55f)
	{
		const int32 Storey = Random.RandRange(1, Storeys - 1);
		const float X = BayX(Random.RandRange(0, Bays - 1));
		const float Z = Bottom(Storey) + 12.f;
		const float Half = FMath::Min(BayWidth * 0.5f, 110.f);
		Builder.AddBox(Granite, FVector(X, HD + 45.f, Z), FVector(Half + 10.f, 45.f, 7.f));
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Builder.AddBeam(Granite, FVector(X + Side * Half * 0.7f, HD + 2.f, Z - 50.f), FVector(X + Side * Half * 0.7f, HD + 70.f, Z - 6.f), 10.f);
		}
		for (float PX = X - Half; PX <= X + Half + 1.f; PX += Half * 0.25f)
		{
			Builder.AddBeam(Iron, FVector(PX, HD + 86.f, Z + 7.f), FVector(PX, HD + 86.f, Z + 100.f), 3.f);
		}
		Builder.AddBeam(Iron, FVector(X - Half - 4.f, HD + 86.f, Z + 100.f), FVector(X + Half + 4.f, HD + 86.f, Z + 100.f), 5.f);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Builder.AddBeam(Iron, FVector(X + Side * Half, HD + 2.f, Z + 100.f), FVector(X + Side * Half, HD + 86.f, Z + 100.f), 5.f);
		}
		Builder.AddBox(DarkPlanks, FVector(X, HD + 92.f, Z + 112.f), FVector(Half * 0.7f, 10.f, 12.f));
		Builder.AddBlob(Random.FRand() < 0.5f ? Leaves : FName(TEXT("Foliage_Autumn:Crimson")), FVector(X, HD + 92.f, Z + 128.f), FVector(Half * 0.7f, 13.f, 13.f), 1, 0.3f, 3.f);
	}

	// The roof: copper (or slate), eaves to the street with porthole dormers, or a gable to it.
	float RoofTop = Eaves;
	if (House.bRidgeAlongStreet)
	{
		const float Rise = House.Depth * 0.62f;
		RoofTop = Eaves + Rise;
		Builder.AddGableRoof(Roofing, Wash, FVector(0.f, 0.f, Eaves), House.Width + 6.f, House.Depth + 6.f, Rise, 32.f, 12.f);
		Builder.AddBeam(Brass, FVector(-HW - 32.f, 0.f, RoofTop + 6.f), FVector(HW + 32.f, 0.f, RoofTop + 6.f), 9.f);
		const int32 Dormers = House.Width > 600.f ? 2 : 1;
		for (int32 Dormer = 0; Dormer < Dormers; ++Dormer)
		{
			const float X = Dormers == 1 ? 0.f : (Dormer == 0 ? -HW * 0.42f : HW * 0.42f);
			const float FaceY = House.Depth * 0.25f;
			const float SurfaceZ = Eaves + Rise * 0.5f;
			Builder.AddBox(Wash, FVector(X, FaceY * 0.5f, SurfaceZ + 50.f), FVector(55.f, FaceY * 0.5f, 90.f));
			AddPorthole(Builder, FVector(X, FaceY + 1.f, SurfaceZ + 62.f), FVector(0.f, 1.f, 0.f), 26.f, Random.FRand() < LitChance);
			const FTransform Saved = Builder.GetTransform();
			Builder.SetTransform(FTransform(FRotator(0.f, 90.f, 0.f), FVector(X, FaceY * 0.5f + 6.f, SurfaceZ + 140.f)) * Frame);
			Builder.AddGableRoof(Roofing, Wash, FVector::ZeroVector, FaceY + 12.f, 124.f, 64.f, 12.f, 8.f);
			Builder.SetTransform(Saved);
		}
	}
	else
	{
		const float Rise = House.Width * 0.72f;
		RoofTop = Eaves + Rise;
		const FTransform Saved = Builder.GetTransform();
		Builder.SetTransform(FTransform(FRotator(0.f, 90.f, 0.f), FVector(0.f, 0.f, Eaves)) * Frame);
		Builder.AddGableRoof(Roofing, Wash, FVector::ZeroVector, House.Depth + 6.f, House.Width + 6.f, Rise, 30.f, 12.f);
		Builder.AddBeam(Brass, FVector(-HD - 30.f, 0.f, Rise + 6.f), FVector(HD + 30.f, 0.f, Rise + 6.f), 9.f);
		Builder.SetTransform(Saved);
		// A round window high in the street gable, a brass finial.
		AddPorthole(Builder, FVector(0.f, HD + 4.f, Eaves + Rise * 0.38f), FVector(0.f, 1.f, 0.f), 30.f, Random.FRand() < LitChance);
		Builder.AddCone(Brass, FVector(0.f, HD - 4.f, RoofTop + 4.f), FVector(0.f, HD - 4.f, RoofTop + 70.f), 8.f, 6);
	}

	// Chimneys of pale stone with brass cowls; a weathervane on some.
	const int32 Chimneys = Random.FRand() < 0.4f ? 2 : 1;
	for (int32 Chimney = 0; Chimney < Chimneys; ++Chimney)
	{
		const float X = (Chimney == 0 ? -1.f : 1.f) * (HW - 50.f);
		const float Y = Random.FRandRange(-HD * 0.4f, HD * 0.1f);
		const float StackTop = RoofTop + 80.f;
		Builder.AddRoughBox(Stone, FVector(X, Y, (Eaves - 30.f + StackTop) * 0.5f), FVector(28.f, 32.f, (StackTop - Eaves + 30.f) * 0.5f), 1.5f);
		Builder.AddBox(Granite, FVector(X, Y, StackTop + 6.f), FVector(35.f, 39.f, 7.f));
		Builder.AddCylinder(Brass, FVector(X, Y, StackTop + 12.f), 10.f, 8.f, 26.f, 8, false, true);
	}
	if (Random.FRand() < 0.25f)
	{
		const FVector Vane(Random.FRandRange(-HW * 0.3f, HW * 0.3f), 0.f, RoofTop + 6.f);
		Builder.AddBeam(Iron, Vane, Vane + FVector(0.f, 0.f, 120.f), 3.f);
		Builder.AddBeam(Brass, Vane + FVector(-35.f, 0.f, 105.f), Vane + FVector(35.f, 0.f, 105.f), 3.f);
		Builder.AddExtrudedPolygon(Brass, { FVector2D(30.f, 0.f), FVector2D(46.f, 0.f), FVector2D(38.f, 12.f) }, 2.f);
	}
	Builder.ResetTransform();
}

// --- landmarks -----------------------------------------------------------------------------------

void FShadowGodsSliceArt::AddGaleportLandmark(FShadowGodsMeshBuilder& Builder, const FBuilding& Building)
{
	using namespace ShadowGodsCastleArt;
	FRandomStream Random(Building.Seed);
	const FTransform Frame(FRotator(0.f, Building.Yaw, 0.f), Building.Location);
	const float HW = Building.Width * 0.5f;
	const float HD = Building.Depth * 0.5f;
	const float Walls = Building.GetWallHeight();

	// Pieces in the building's frame (X along its front, +Y out of the front, Z up).
	auto InFrame = [&Builder, &Frame](const FTransform& Local) { Builder.SetTransform(Local * Frame); };
	auto Reset = [&Builder, &Frame]() { Builder.SetTransform(Frame); };
	// A tall round-arched window on a face (Face: +1 front, -1 back; End: X faces).
	auto ArchedWindow = [&](const FVector& Base, const FVector& Out, float Width, float Height, FName Glass)
	{
		const FVector Along = Across(Out) * -1.f;
		AddArchedPanel(Builder, Granite, Base + Out * 2.f - FVector(0.f, 0.f, 12.f), Along, Width + 30.f, Height + 24.f, 10.f, 0.5f);
		AddArchedPanel(Builder, Glass, Base + Out * 6.f, Along, Width, Height, 6.f, 0.5f);
		Builder.AddBeam(Iron, Base + Out * 9.f, Base + Out * 9.f + FVector(0.f, 0.f, Height - Width * 0.5f), 4.f);
		Builder.AddBox(Granite, Base + Out * 12.f - FVector(0.f, 0.f, 14.f), FVector::OneVector * 4.f + Along.GetAbs() * (Width * 0.5f + 16.f) + Out.GetAbs() * 8.f);
	};
	// A row of pilasters and arched windows along a face of a block HW x HD, from Z0 to Z1.
	auto Facade = [&](float FaceHalf, float Depth, const FVector& Out, const FVector& Along, float Z0, float Z1, float Spacing, FName Glass, bool bSkipMiddle)
	{
		const int32 Bays = FMath::Max(1, FMath::RoundToInt(FaceHalf * 2.f / Spacing));
		const float Step = FaceHalf * 2.f / Bays;
		for (int32 Bay = 0; Bay <= Bays; ++Bay)
		{
			const FVector Foot = Out * (Depth + 8.f) + Along * (-FaceHalf + Bay * Step);
			Builder.AddBox(Ashlar, Foot + FVector(0.f, 0.f, (Z0 + Z1) * 0.5f), Out.GetAbs() * 10.f + Along.GetAbs() * 22.f + FVector(0.f, 0.f, (Z1 - Z0) * 0.5f));
		}
		for (int32 Bay = 0; Bay < Bays; ++Bay)
		{
			if (bSkipMiddle && Bay == Bays / 2)
			{
				continue;
			}
			const FVector Center = Out * (Depth + 1.f) + Along * (-FaceHalf + (Bay + 0.5f) * Step);
			const float Height = (Z1 - Z0) * 0.62f;
			ArchedWindow(Center + FVector(0.f, 0.f, Z0 + (Z1 - Z0) * 0.18f), Out, FMath::Min(Step * 0.45f, 120.f), Height, Random.FRand() < 0.7f ? Glass : Unlit);
		}
	};
	auto Cornice = [&](float Z, float Grow)
	{
		Builder.AddBox(Granite, FVector(0.f, 0.f, Z), FVector(HW + Grow, HD + Grow, 12.f));
		Builder.AddBox(Ashlar, FVector(0.f, 0.f, Z + 18.f), FVector(HW + Grow + 8.f, HD + Grow + 8.f, 7.f));
	};
	// A balustraded parapet round a roof at Z.
	auto Parapet = [&](float Z, float InsetX, float InsetY)
	{
		for (int32 Side = 0; Side < 4; ++Side)
		{
			const bool bAlongX = Side < 2;
			const float Sign = Side % 2 == 0 ? 1.f : -1.f;
			const float Half = bAlongX ? HW - InsetX : HD - InsetY;
			const FVector Line = bAlongX ? FVector(0.f, Sign * (HD - InsetY), 0.f) : FVector(Sign * (HW - InsetX), 0.f, 0.f);
			const FVector Dir = bAlongX ? FVector(1.f, 0.f, 0.f) : FVector(0.f, 1.f, 0.f);
			Builder.AddBox(Ashlar, Line + FVector(0.f, 0.f, Z + 8.f), Dir * Half + FVector(12.f, 12.f, 8.f) - Dir * 12.f);
			Builder.AddBox(Ashlar, Line + FVector(0.f, 0.f, Z + 92.f), Dir * Half + FVector(14.f, 14.f, 6.f) - Dir * 14.f);
			for (float T = -Half + 30.f; T < Half; T += 34.f)
			{
				Builder.AddCylinder(Ashlar, Line + Dir * T + FVector(0.f, 0.f, Z + 16.f), 8.f, 6.f, 70.f, 6, false, false);
			}
		}
	};
	// A domed drum: a round drum with windows and a copper dome, a lantern and a finial.
	auto Dome = [&](const FVector& Base, float Radius, float DrumHeight)
	{
		Builder.AddCylinder(Ashlar, Base, Radius, Radius, DrumHeight, 24, false, false);
		for (int32 Window = 0; Window < 8; ++Window)
		{
			const FVector Out = FRotator(0.f, 22.5f + 45.f * Window, 0.f).Vector();
			ArchedWindow(Base + Out * (Radius + 1.f) + FVector(0.f, 0.f, DrumHeight * 0.2f), Out, Radius * 0.22f, DrumHeight * 0.55f, Random.FRand() < 0.6f ? FaintGlow : Unlit);
			Builder.AddBox(Ashlar, Base + Out * (Radius + 8.f) + FVector(0.f, 0.f, DrumHeight * 0.5f) + Across(Out) * Radius * 0.36f, Across(Out).GetAbs() * 9.f + Out.GetAbs() * 9.f + FVector(0.f, 0.f, DrumHeight * 0.5f));
		}
		Builder.AddCylinder(Granite, Base + FVector(0.f, 0.f, DrumHeight), Radius + 18.f, Radius + 18.f, 20.f, 24, true, true);
		Builder.AddBlob(Copper, Base + FVector(0.f, 0.f, DrumHeight + 20.f), FVector(Radius + 4.f, Radius + 4.f, Radius * 0.95f), 3, 0.f, 1.f, 0.f, true);
		for (int32 Rib = 0; Rib < 12; ++Rib)
		{
			TArray<FVector> Points;
			const FVector Out = FRotator(0.f, 30.f * Rib, 0.f).Vector();
			for (int32 Step = 0; Step <= 8; ++Step)
			{
				const float A = HALF_PI * Step / 8;
				Points.Add(Base + FVector(0.f, 0.f, DrumHeight + 20.f) + Out * (Radius + 6.f) * FMath::Cos(A) + FVector(0.f, 0.f, Radius * 0.95f + 4.f) * FMath::Sin(A));
			}
			Builder.AddTube(Brass, Points, Same(Points.Num(), 4.f), 4, false);
		}
		const FVector Lantern = Base + FVector(0.f, 0.f, DrumHeight + 20.f + Radius * 0.95f);
		Builder.AddCylinder(Ashlar, Lantern - FVector(0.f, 0.f, 8.f), Radius * 0.22f, Radius * 0.2f, Radius * 0.35f, 8, false, false);
		Builder.AddCylinder(AetherDim, Lantern + FVector(0.f, 0.f, 10.f), Radius * 0.15f, Radius * 0.15f, Radius * 0.2f, 8, false, false);
		Builder.AddCone(Copper, Lantern + FVector(0.f, 0.f, Radius * 0.35f - 8.f), Lantern + FVector(0.f, 0.f, Radius * 0.7f), Radius * 0.26f, 8);
		Builder.AddCone(Brass, Lantern + FVector(0.f, 0.f, Radius * 0.7f), Lantern + FVector(0.f, 0.f, Radius * 0.95f), 6.f, 6);
	};
	// A flagpole with a pennant.
	auto Flag = [&](const FVector& Foot, float Height, FName Cloth)
	{
		Builder.AddCylinder(Iron, Foot, 6.f, 4.f, Height, 6, false, true);
		Builder.AddBlob(Brass, Foot + FVector(0.f, 0.f, Height + 5.f), FVector(7.f), 1, 0.f, 1.f);
		const FTransform Saved = Builder.GetTransform();
		Builder.SetTransform(FTransform(FMatrix(FVector(1.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(0.f, -1.f, 0.f), Foot + FVector(4.f, 0.f, Height - 120.f))) * Saved);
		Builder.AddExtrudedPolygon(Cloth, { FVector2D(0.f, 0.f), FVector2D(0.f, 110.f), FVector2D(190.f, 70.f), FVector2D(170.f, 50.f) }, 2.f);
		Builder.SetTransform(Saved);
	};

	Builder.SetTransform(Frame);
	switch (Building.Style)
	{
	case EBuildingStyle::WindHall:
	case EBuildingStyle::Admiralty:
	case EBuildingStyle::CustomsHouse:
	{
		const bool bHall = Building.Style == EBuildingStyle::WindHall;
		const bool bGuild = Building.Style == EBuildingStyle::Admiralty;
		// Podium and steps, the block with pilasters and arched windows, cornice, parapet.
		Builder.AddRoughBox(Granite, FVector(0.f, 0.f, -40.f), FVector(HW + 30.f, HD + 30.f, 80.f), 1.5f);
		for (int32 Step = 0; Step < 3; ++Step)
		{
			Builder.AddBox(Granite, FVector(0.f, HD + 70.f, 14.f + Step * 26.f), FVector(HW * 0.55f - Step * 20.f, 110.f - Step * 35.f, 13.f));
		}
		Builder.AddBox(Ashlar, FVector(0.f, 0.f, Walls * 0.5f), FVector(HW, HD, Walls * 0.5f));
		Builder.AddBox(Granite, FVector(0.f, 0.f, 45.f), FVector(HW + 8.f, HD + 8.f, 45.f));
		const float Upper = bHall || bGuild ? Walls * 0.42f : Walls * 0.5f;
		Facade(HW, HD, FVector(0.f, 1.f, 0.f), FVector(1.f, 0.f, 0.f), 90.f, Upper, 230.f, FaintGlow, bHall || bGuild);
		Facade(HW, HD, FVector(0.f, 1.f, 0.f), FVector(1.f, 0.f, 0.f), Upper + 30.f, Walls - 40.f, 230.f, FaintGlow, false);
		Facade(HW, HD, FVector(0.f, -1.f, 0.f), FVector(1.f, 0.f, 0.f), 90.f, Walls - 40.f, 260.f, FaintGlow, false);
		for (int32 End = -1; End <= 1; End += 2)
		{
			Facade(HD, HW, FVector(End, 0.f, 0.f), FVector(0.f, 1.f, 0.f), 90.f, Walls - 40.f, 260.f, FaintGlow, false);
		}
		Builder.AddBox(Granite, FVector(0.f, 0.f, Upper + 14.f), FVector(HW + 12.f, HD + 12.f, 10.f));
		Cornice(Walls, 18.f);
		Parapet(Walls + 26.f, 30.f, 30.f);
		// The roof behind the parapet.
		Builder.AddGableRoof(bHall ? Copper : DarkSlate, Ashlar, FVector(0.f, 0.f, Walls + 26.f), Building.Width - 80.f, Building.Depth - 80.f, Building.Depth * 0.32f, 0.f, 12.f);

		if (bHall || bGuild)
		{
			// The portico: columns on the steps, an entablature and a pediment over the doors.
			const int32 Columns = bHall ? 6 : 4;
			const float Span = HW * (bHall ? 0.62f : 0.5f);
			const float ColumnHeight = Upper + 20.f;
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const float X = -Span + 2.f * Span * Column / (Columns - 1);
				const FVector Foot(X, HD + 150.f, 66.f);
				Builder.AddBox(Granite, Foot + FVector(0.f, 0.f, 10.f), FVector(32.f, 32.f, 10.f));
				Builder.AddCylinder(Ashlar, Foot + FVector(0.f, 0.f, 20.f), 25.f, 21.f, ColumnHeight - 66.f, 14, false, false, 0.f, 3);
				Builder.AddBox(Granite, Foot + FVector(0.f, 0.f, ColumnHeight - 40.f), FVector(32.f, 32.f, 10.f));
			}
			Builder.AddBox(Ashlar, FVector(0.f, HD + 100.f, ColumnHeight + 30.f), FVector(Span + 50.f, 110.f, 30.f));
			Builder.AddBox(Granite, FVector(0.f, HD + 100.f, ColumnHeight + 66.f), FVector(Span + 60.f, 118.f, 8.f));
			InFrame(FTransform(FMatrix(FVector(1.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(0.f, -1.f, 0.f), FVector(0.f, HD + 205.f, ColumnHeight + 74.f))));
			Builder.AddExtrudedPolygon(Ashlar, { FVector2D(-Span - 60.f, 0.f), FVector2D(0.f, Span * 0.36f), FVector2D(Span + 60.f, 0.f) }, 24.f);
			Builder.AddExtrudedPolygon(bHall ? Brass : Navy, { FVector2D(-60.f, 30.f), FVector2D(0.f, 82.f), FVector2D(60.f, 30.f), FVector2D(0.f, 14.f) }, 30.f);
			Reset();
			Builder.AddBox(DarkPlanks, FVector(0.f, HD + 3.f, 160.f), FVector(90.f, 5.f, 160.f));
			Builder.AddBox(Brass, FVector(0.f, HD + 9.f, 170.f), FVector(4.f, 2.f, 130.f));
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				AddAetherLamp(Builder, FVector(Side * (Span + 110.f), HD + 240.f, 0.f), 360.f, false);
				AddBanner(Builder, FVector(Side * (HW - 120.f), HD + 12.f, Walls - 60.f), 90.f, 520.f, bHall ? Navy : Crimson, true);
			}
		}
		if (bHall)
		{
			// A copper dome on a drum behind the portico, the wind tower at a back corner with its great vane.
			Dome(FVector(0.f, -HD * 0.15f, Walls + 26.f), 330.f, 330.f);
			const FVector Tower(HW - 170.f, -HD + 170.f, 0.f);
			const float TowerTop = Walls + 1500.f;
			Builder.AddBox(Ashlar, Tower + FVector(0.f, 0.f, TowerTop * 0.5f), FVector(170.f, 170.f, TowerTop * 0.5f));
			for (float Z : { Walls + 30.f, Walls + 700.f, TowerTop - 20.f })
			{
				Builder.AddBox(Granite, Tower + FVector(0.f, 0.f, Z), FVector(184.f, 184.f, 12.f));
			}
			for (int32 Face = 0; Face < 4; ++Face)
			{
				const FVector Out = FRotator(0.f, 90.f * Face, 0.f).Vector();
				ArchedWindow(Tower + Out * 171.f + FVector(0.f, 0.f, TowerTop - 520.f), Out, 120.f, 380.f, Unlit);
				// A clock face below the belfry.
				const FVector Clock = Tower + Out * 175.f + FVector(0.f, 0.f, Walls + 430.f);
				Builder.AddBlob(Ashlar2, Clock, Out.GetAbs() * 4.f + (FVector::OneVector - Out.GetAbs()) * 95.f, 2, 0.f, 1.f);
				Builder.AddBeam(Iron, Clock + Out * 6.f, Clock + Out * 6.f + FVector(0.f, 0.f, 70.f), 5.f);
				Builder.AddBeam(Iron, Clock + Out * 6.f, Clock + Out * 6.f + Across(Out) * 48.f, 5.f);
			}
			// The copper cap, a gallery of anemometer cups, and the vane: a brass airship.
			Builder.AddCone(Copper, Tower + FVector(0.f, 0.f, TowerTop), Tower + FVector(0.f, 0.f, TowerTop + 520.f), 205.f, 4);
			const FVector Mast = Tower + FVector(0.f, 0.f, TowerTop + 500.f);
			Builder.AddCylinder(Iron, Mast, 6.f, 4.f, 420.f, 6, false, true);
			for (int32 Arm = 0; Arm < 3; ++Arm)
			{
				const FVector Out = FRotator(0.f, 120.f * Arm, 0.f).Vector();
				Builder.AddBeam(Brass, Mast + FVector(0.f, 0.f, 180.f), Mast + FVector(0.f, 0.f, 180.f) + Out * 70.f, 3.f);
				Builder.AddBlob(Brass, Mast + FVector(0.f, 0.f, 180.f) + Out * 78.f, FVector(12.f), 1, 0.f, 1.f, 0.f);
			}
			const FVector Vane = Mast + FVector(0.f, 0.f, 330.f);
			Builder.AddBlob(Brass, Vane + FVector(20.f, 0.f, 50.f), FVector(80.f, 22.f, 22.f), 2, 0.f, 1.f);
			Builder.AddBeam(Brass, Vane + FVector(-70.f, 0.f, 0.f), Vane + FVector(90.f, 0.f, 0.f), 7.f);
			InFrame(FTransform(FMatrix(FVector(1.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(0.f, -1.f, 0.f), Vane)));
			Builder.AddExtrudedPolygon(Brass, { FVector2D(-110.f, 40.f), FVector2D(-70.f, 50.f), FVector2D(-70.f, 0.f), FVector2D(-110.f, -10.f) }, 3.f);
			Builder.AddExtrudedPolygon(Brass, { FVector2D(90.f, 10.f), FVector2D(130.f, 0.f), FVector2D(90.f, -10.f) }, 3.f);
			Reset();
			Flag(FVector(-HW + 120.f, HD - 120.f, Walls + 26.f), 600.f, Navy);
			SpawnLight(Building.Location + Frame.TransformVector(FVector(0.f, HD + 350.f, 420.f)), FLinearColor(1.f, 0.7f, 0.42f), 2200.f, 1600.f, false);
		}
		else if (bGuild)
		{
			// The lantern tower: an octagon rising from the middle of the hall, its aether lantern a
			// beacon for the Guild's captains; signal masts with yards and pennants.
			const FVector Tower(0.f, -HD * 0.1f, Walls + 26.f);
			Builder.AddCylinder(Ashlar, Tower, 230.f, 210.f, 900.f, 8, false, false, 0.f, 3);
			Builder.AddCylinder(Granite, Tower + FVector(0.f, 0.f, 900.f), 260.f, 260.f, 24.f, 8, true, true);
			for (int32 Face = 0; Face < 8; ++Face)
			{
				const FVector Out = FRotator(0.f, 22.5f + 45.f * Face, 0.f).Vector();
				ArchedWindow(Tower + Out * 218.f + FVector(0.f, 0.f, 380.f), Out, 70.f, 260.f, Face % 2 ? FaintGlow : Unlit);
			}
			Builder.AddCylinder(Aether, Tower + FVector(0.f, 0.f, 924.f), 150.f, 150.f, 220.f, 8, false, false);
			for (int32 Bar = 0; Bar < 8; ++Bar)
			{
				const FVector Out = FRotator(0.f, 45.f * Bar, 0.f).Vector();
				Builder.AddBeam(Brass, Tower + Out * 156.f + FVector(0.f, 0.f, 924.f), Tower + Out * 156.f + FVector(0.f, 0.f, 1144.f), 7.f);
			}
			Builder.AddCone(Copper, Tower + FVector(0.f, 0.f, 1144.f), Tower + FVector(0.f, 0.f, 1450.f), 200.f, 8);
			Builder.AddCone(Brass, Tower + FVector(0.f, 0.f, 1450.f), Tower + FVector(0.f, 0.f, 1560.f), 10.f, 6);
			SpawnLight(Building.Location + Frame.TransformVector(Tower + FVector(0.f, 0.f, 1030.f)), FLinearColor(0.35f, 1.f, 0.9f), 6000.f, 3000.f, false);
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				const FVector Foot(Side * (HW - 140.f), HD - 140.f, Walls + 26.f);
				Builder.AddCylinder(DarkPlanks, Foot, 11.f, 7.f, 900.f, 8, false, true);
				Builder.AddBeam(DarkPlanks, Foot + FVector(-170.f, 0.f, 700.f), Foot + FVector(170.f, 0.f, 700.f), 8.f);
				for (int32 Pennant = -1; Pennant <= 1; Pennant += 2)
				{
					Builder.AddBeam(Rope, Foot + FVector(Pennant * 165.f, 0.f, 700.f), Foot + FVector(Pennant * 165.f, 0.f, 560.f), 2.f);
					InFrame(FTransform(FMatrix(FVector(0.f, 1.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(1.f, 0.f, 0.f), Foot + FVector(Pennant * 165.f, 0.f, 560.f))));
					Builder.AddExtrudedPolygon(Pennant < 0 ? Crimson : Navy, { FVector2D(0.f, 0.f), FVector2D(0.f, 120.f), FVector2D(90.f, 60.f) }, 2.f);
					Reset();
				}
			}
			// The Guild's anchor before the steps.
			const FVector Anchor(HW * 0.7f, HD + 330.f, 0.f);
			Builder.AddRoughBox(Granite, Anchor + FVector(0.f, 0.f, 40.f), FVector(110.f, 70.f, 40.f), 1.f);
			Builder.AddTube(Iron, { Anchor + FVector(0.f, 0.f, 80.f), Anchor + FVector(0.f, 0.f, 360.f) }, { 12.f, 11.f }, 8, true);
			Builder.AddTube(Iron, Ring(Anchor + FVector(0.f, 0.f, 390.f), 30.f, 0.f, 12), Same(13, 6.f), 6, false);
			Builder.AddTube(Iron, { Anchor + FVector(-130.f, 0.f, 150.f), Anchor + FVector(-90.f, 0.f, 100.f), Anchor + FVector(0.f, 0.f, 85.f), Anchor + FVector(90.f, 0.f, 100.f), Anchor + FVector(130.f, 0.f, 150.f) }, Same(5, 11.f), 8, true);
			Builder.AddBeam(DarkPlanks, Anchor + FVector(-110.f, 0.f, 320.f), Anchor + FVector(110.f, 0.f, 320.f), 16.f);
		}
		else
		{
			// The Customs House: a clock gable over the middle, the city's flag above it.
			InFrame(FTransform(FMatrix(FVector(1.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(0.f, -1.f, 0.f), FVector(0.f, HD + 10.f, Walls + 26.f))));
			Builder.AddExtrudedPolygon(Ashlar, { FVector2D(-260.f, 0.f), FVector2D(-260.f, 180.f), FVector2D(0.f, 330.f), FVector2D(260.f, 180.f), FVector2D(260.f, 0.f) }, 40.f);
			Reset();
			const FVector Clock(0.f, HD + 32.f, Walls + 180.f);
			Builder.AddBlob(Ashlar2, Clock, FVector(80.f, 4.f, 80.f), 2, 0.f, 1.f);
			Builder.AddTube(Brass, Ring(Clock + FVector(0.f, 2.f, 0.f), 84.f, 0.f, 16), Same(17, 5.f), 5, false);
			Builder.AddBeam(Iron, Clock + FVector(0.f, 6.f, 0.f), Clock + FVector(0.f, 6.f, 60.f), 5.f);
			Builder.AddBeam(Iron, Clock + FVector(0.f, 6.f, 0.f), Clock + FVector(40.f, 6.f, -12.f), 5.f);
			Flag(FVector(0.f, HD - 20.f, Walls + 356.f), 420.f, Navy);
			// An arcade along the ground floor's front.
			for (float X = -HW + 150.f; X <= HW - 149.f; X += 200.f)
			{
				AddArchedPanel(Builder, Unlit, FVector(X, HD + 3.f, 90.f), FVector(1.f, 0.f, 0.f), 130.f, 260.f, 6.f, 0.5f);
			}
			Builder.AddBox(DarkPlanks, FVector(0.f, HD + 260.f, 50.f), FVector(160.f, 40.f, 50.f));
			for (int32 Cask = 0; Cask < 4; ++Cask)
			{
				AddBarrel(Builder, FVector(-HW + 120.f + Cask * 70.f, HD + 120.f, 0.f));
			}
		}
		break;
	}

	case EBuildingStyle::GullTavern:
	case EBuildingStyle::Chandlery:
	case EBuildingStyle::Observatory:
	case EBuildingStyle::Office:
	{
		// A harbour house underneath, then what makes each one itself.
		FBuilding Base = Building;
		Base.Style = EBuildingStyle::Harbor;
		Base.bRidgeAlongStreet = Building.Style != EBuildingStyle::Observatory;
		AddHarborHouse(Builder, Base);
		Builder.SetTransform(Frame);
		const float Eaves = 380.f + (FMath::Clamp(Building.Storeys, 1, 4) - 1) * 290.f;
		if (Building.Style == EBuildingStyle::GullTavern)
		{
			// Galleries along the front on each upper floor, a great gilded gull on a bracket, tables outside.
			for (int32 Storey = 1; Storey < Building.Storeys; ++Storey)
			{
				const float Z = 380.f + (Storey - 1) * 290.f + 10.f;
				Builder.AddBox(DarkPlanks, FVector(0.f, HD + 70.f, Z), FVector(HW - 20.f, 70.f, 7.f));
				for (float X = -HW + 30.f; X <= HW - 29.f; X += 80.f)
				{
					Builder.AddBeam(DarkPlanks, FVector(X, HD + 136.f, Z), FVector(X, HD + 136.f, Z + 100.f), 6.f);
				}
				Builder.AddBeam(DarkPlanks, FVector(-HW + 20.f, HD + 136.f, Z + 100.f), FVector(HW - 20.f, HD + 136.f, Z + 100.f), 10.f);
				for (float X : { -HW + 40.f, 0.f, HW - 40.f })
				{
					Builder.AddBeam(DarkPlanks, FVector(X, HD + 2.f, Z - 120.f), FVector(X, HD + 130.f, Z - 4.f), 10.f);
				}
			}
			const FVector Sign(HW - 60.f, HD + 40.f, 460.f);
			Builder.AddBeam(Iron, Sign, Sign + FVector(0.f, 170.f, 0.f), 7.f);
			Builder.AddBlob(Brass, Sign + FVector(0.f, 130.f, -70.f), FVector(22.f, 44.f, 26.f), 2, 0.f, 1.f);
			InFrame(FTransform(FMatrix(FVector(0.f, 1.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(1.f, 0.f, 0.f), Sign + FVector(0.f, 130.f, -60.f))));
			Builder.AddExtrudedPolygon(Brass, { FVector2D(-10.f, 0.f), FVector2D(-90.f, 70.f), FVector2D(-40.f, 20.f) }, 3.f);
			Builder.AddExtrudedPolygon(Brass, { FVector2D(10.f, 0.f), FVector2D(90.f, 70.f), FVector2D(40.f, 20.f) }, 3.f);
			Reset();
			Builder.AddBlob(Brass, Sign + FVector(0.f, 180.f, -60.f), FVector(10.f, 16.f, 10.f), 1, 0.f, 1.f);
			for (int32 Table = -1; Table <= 1; Table += 2)
			{
				const FVector Spot(Table * HW * 0.45f, HD + 260.f, 0.f);
				Builder.AddCylinder(DarkPlanks, Spot, 8.f, 8.f, 75.f, 6, false, false);
				Builder.AddCylinder(Planks, Spot + FVector(0.f, 0.f, 75.f), 55.f, 55.f, 6.f, 12, true, true);
				for (int32 Stool = 0; Stool < 3; ++Stool)
				{
					Builder.AddCylinder(DarkPlanks, Spot + FRotator(0.f, 120.f * Stool, 0.f).Vector() * 85.f, 16.f, 16.f, 45.f, 8, false, true);
				}
			}
			SpawnLight(Building.Location + Frame.TransformVector(FVector(0.f, HD + 220.f, 300.f)), FLinearColor(1.f, 0.62f, 0.32f), 2400.f, 1400.f, true, 0.f);
		}
		else if (Building.Style == EBuildingStyle::Chandlery)
		{
			// Striped awnings over a shopfront of goods: rope coils, kegs of powder, oars, an anchor sign.
			for (int32 Bay = -1; Bay <= 1; Bay += 2)
			{
				const FVector Back(Bay * HW * 0.45f, HD + 2.f, 330.f);
				const FVector Fore(Bay * HW * 0.45f, HD + 150.f, 270.f);
				const FTransform Saved = Builder.GetTransform();
				Builder.SetTransform(FTransform(FRotationMatrix::MakeFromYZ((Fore - Back).GetSafeNormal(), FVector::UpVector).Rotator(), (Back + Fore) * 0.5f) * Frame);
				for (int32 Stripe = 0; Stripe < 6; ++Stripe)
				{
					Builder.AddBox(Stripe % 2 ? Canvas : Navy, FVector(-HW * 0.4f + Stripe * HW * 0.16f + HW * 0.08f, 0.f, 0.f), FVector(HW * 0.08f, FVector::Dist(Back, Fore) * 0.5f, 1.5f));
				}
				Builder.SetTransform(Saved);
				Builder.AddRoughBox(Planks, FVector(Bay * HW * 0.45f, HD + 40.f, 45.f), FVector(HW * 0.32f, 30.f, 45.f), 1.5f);
				for (int32 Coil = 0; Coil < 3; ++Coil)
				{
					Builder.AddTube(Rope, Ring(FVector(Bay * HW * 0.45f + (Coil - 1) * 60.f, HD + 40.f, 100.f), 20.f, 20.f, 10), Same(11, 7.f), 5, false);
				}
			}
			for (int32 Keg = 0; Keg < 5; ++Keg)
			{
				AddBarrel(Builder, FVector(-HW + 60.f + Keg * 62.f, HD + 110.f, 0.f));
			}
			const FVector Sign(-HW + 40.f, HD + 40.f, 470.f);
			Builder.AddBeam(Iron, Sign, Sign + FVector(0.f, 150.f, 0.f), 6.f);
			Builder.AddTube(Iron, { Sign + FVector(0.f, 110.f, -20.f), Sign + FVector(0.f, 110.f, -120.f) }, { 6.f, 6.f }, 6, true);
			Builder.AddTube(Iron, { Sign + FVector(0.f, 70.f, -90.f), Sign + FVector(0.f, 90.f, -125.f), Sign + FVector(0.f, 110.f, -130.f), Sign + FVector(0.f, 130.f, -125.f), Sign + FVector(0.f, 150.f, -90.f) }, Same(5, 5.f), 6, true);
		}
		else if (Building.Style == EBuildingStyle::Observatory)
		{
			// A copper observatory dome on the roof with its slit open and a brass telescope out of it.
			const FVector Drum(0.f, -HD * 0.1f, Eaves + Building.Width * 0.72f * 0.5f);
			Builder.AddCylinder(Ashlar, Drum - FVector(0.f, 0.f, 120.f), 230.f, 230.f, 160.f, 20, false, false);
			Builder.AddBlob(Copper, Drum + FVector(0.f, 0.f, 40.f), FVector(240.f, 240.f, 220.f), 3, 0.f, 1.f, 0.f, true);
			Builder.AddBox(Unlit, Drum + FVector(0.f, 150.f, 170.f), FVector(40.f, 80.f, 90.f));
			Builder.AddTube(Brass, { Drum + FVector(0.f, 60.f, 140.f), Drum + FVector(0.f, 330.f, 320.f) }, { 22.f, 16.f }, 10, true);
			Builder.AddCylinder(Iron, Drum + FVector(0.f, 330.f, 300.f), 19.f, 19.f, 30.f, 10, true, true);
		}
		break;
	}

	case EBuildingStyle::AetherWorks:
	{
		// The refinery: a granite hall under three copper roofs, tall glowing windows; brick stacks
		// trailing aether light; copper stills linked by pipes, a caged glass tank alight.
		Builder.AddRoughBox(Granite, FVector(0.f, 0.f, -60.f), FVector(HW + 20.f, HD + 20.f, 80.f), 1.5f);
		Builder.AddBox(Granite, FVector(0.f, 0.f, Walls * 0.5f), FVector(HW, HD, Walls * 0.5f));
		Facade(HW, HD, FVector(0.f, 1.f, 0.f), FVector(1.f, 0.f, 0.f), 60.f, Walls - 50.f, 260.f, AetherFaint, true);
		for (int32 End = -1; End <= 1; End += 2)
		{
			Facade(HD, HW, FVector(End, 0.f, 0.f), FVector(0.f, 1.f, 0.f), 60.f, Walls - 50.f, 260.f, AetherFaint, false);
		}
		Cornice(Walls, 12.f);
		for (int32 Bay = 0; Bay < 3; ++Bay)
		{
			const float X = -HW + Building.Width * (Bay + 0.5f) / 3.f;
			const FTransform Saved = Builder.GetTransform();
			Builder.SetTransform(FTransform(FRotator(0.f, 90.f, 0.f), FVector(X, 0.f, Walls + 20.f)) * Frame);
			Builder.AddGableRoof(Copper, Granite, FVector::ZeroVector, Building.Depth + 20.f, Building.Width / 3.f + 10.f, 280.f, 20.f, 12.f);
			Builder.SetTransform(Saved);
		}
		Builder.AddBox(DarkPlanks, FVector(0.f, HD + 3.f, 200.f), FVector(160.f, 6.f, 200.f));
		Builder.AddBox(Iron, FVector(0.f, HD + 8.f, 410.f), FVector(180.f, 8.f, 12.f));
		for (int32 Stack = -1; Stack <= 1; Stack += 2)
		{
			const FVector Foot(Stack * HW * 0.6f, -HD * 0.4f, Walls);
			Builder.AddCylinder(Brick, Foot, 85.f, 62.f, 1900.f, 12, false, false, 0.f, 6);
			for (float Z : { 500.f, 1100.f, 1700.f })
			{
				Builder.AddCylinder(Brass, Foot + FVector(0.f, 0.f, Z), 92.f - Z * 0.012f, 92.f - Z * 0.012f, 16.f, 12, true, true);
			}
			Builder.AddCylinder(Iron, Foot + FVector(0.f, 0.f, 1900.f), 72.f, 76.f, 40.f, 12, false, true);
			Builder.AddBlob(AetherDim, Foot + FVector(0.f, 0.f, 1960.f), FVector(55.f, 55.f, 70.f), 2, 0.25f, 2.f);
		}
		// The stills and the tank, before the hall's left end.
		const FVector Yard(-HW - 40.f, HD + 260.f, 0.f);
		for (int32 Still = 0; Still < 3; ++Still)
		{
			const FVector Foot = Yard + FVector(Still * 190.f, 0.f, 0.f);
			const float Height = 420.f + Still * 90.f;
			Builder.AddCylinder(Granite, Foot, 92.f, 92.f, 40.f, 12, false, true);
			Builder.AddCylinder(CopperMetal, Foot + FVector(0.f, 0.f, 40.f), 78.f, 70.f, Height, 16, false, false, 0.f, 3);
			Builder.AddBlob(CopperMetal, Foot + FVector(0.f, 0.f, 40.f + Height), FVector(72.f, 72.f, 60.f), 2, 0.f, 1.f, 0.f, true);
			for (float Z : { 140.f, Height - 40.f })
			{
				Builder.AddCylinder(Brass, Foot + FVector(0.f, 0.f, Z), 81.f, 81.f, 10.f, 16, true, true);
			}
			Builder.AddTube(Brass, { Foot + FVector(0.f, 0.f, 100.f + Height), Foot + FVector(0.f, 0.f, 180.f + Height), Foot + FVector(160.f, -60.f, 200.f + Height), Foot + FVector(HW + 40.f - Still * 190.f, -HD - 200.f, Walls - 200.f) }, Same(4, 9.f), 6, true);
			Builder.AddTube(Aether, { Foot + FVector(60.f, 60.f, 120.f), Foot + FVector(120.f, 90.f, 60.f), Foot + FVector(300.f - Still * 190.f, 120.f, 30.f) }, Same(3, 5.f), 6, true);
		}
		const FVector Tank = Yard + FVector(620.f, 30.f, 0.f);
		Builder.AddCylinder(Granite, Tank, 120.f, 120.f, 50.f, 14, false, true);
		Builder.AddCylinder(Aether, Tank + FVector(0.f, 0.f, 50.f), 95.f, 95.f, 300.f, 14, false, true);
		for (int32 Bar = 0; Bar < 8; ++Bar)
		{
			const FVector Out = FRotator(0.f, 45.f * Bar, 0.f).Vector();
			Builder.AddBeam(Brass, Tank + Out * 100.f + FVector(0.f, 0.f, 50.f), Tank + Out * 100.f + FVector(0.f, 0.f, 350.f), 7.f);
		}
		for (float Z : { 60.f, 200.f, 345.f })
		{
			Builder.AddTube(Brass, Ring(Tank + FVector(0.f, 0.f, Z), 101.f, 101.f, 16), Same(17, 5.f), 5, false);
		}
		SpawnLight(Building.Location + Frame.TransformVector(Tank + FVector(0.f, 0.f, 220.f)), FLinearColor(0.35f, 1.f, 0.9f), 5000.f, 2200.f, false);
		break;
	}

	case EBuildingStyle::Warehouse:
	{
		// A long plank shed on a stone footing: double doors to the yard, a hoist over them, cargo.
		Builder.AddRoughBox(Granite, FVector(0.f, 0.f, -50.f), FVector(HW + 12.f, HD + 12.f, 90.f), 2.f);
		Builder.AddBox(Planks, FVector(0.f, 0.f, Walls * 0.5f), FVector(HW, HD, Walls * 0.5f));
		for (float X = -HW; X <= HW + 1.f; X += 140.f)
		{
			for (int32 Face = -1; Face <= 1; Face += 2)
			{
				Builder.AddBeam(DarkPlanks, FVector(X, Face * (HD + 4.f), 0.f), FVector(X, Face * (HD + 4.f), Walls), 14.f);
			}
		}
		Builder.AddGableRoof(DarkSlate, Planks, FVector(0.f, 0.f, Walls), Building.Width + 10.f, Building.Depth + 10.f, Building.Depth * 0.42f, 40.f, 12.f);
		Builder.AddBox(DarkPlanks, FVector(0.f, HD + 4.f, 210.f), FVector(170.f, 6.f, 210.f));
		Builder.AddBeam(Iron, FVector(-170.f, HD + 10.f, 210.f), FVector(170.f, HD + 10.f, 210.f), 6.f);
		const FVector Hoist(0.f, HD + 4.f, Walls - 60.f);
		Builder.AddBeam(DarkPlanks, Hoist, Hoist + FVector(0.f, 200.f, 0.f), 22.f);
		Builder.AddBeam(Rope, Hoist + FVector(0.f, 190.f, 0.f), Hoist + FVector(0.f, 190.f, -330.f), 2.5f);
		Builder.AddRoughBox(Planks, Hoist + FVector(0.f, 190.f, -380.f), FVector(55.f, 55.f, 50.f), 2.f);
		for (int32 Pile = 0; Pile < 3; ++Pile)
		{
			AddClutterPile(Builder, FVector(-HW + 120.f + Pile * (HW - 120.f), HD + 140.f, 0.f), 0.f, Pile);
		}
		break;
	}

	default:
		AddHarborHouse(Builder, Building);
		break;
	}
	Builder.ResetTransform();
}

// --- airships ------------------------------------------------------------------------------------

void FShadowGodsSliceArt::AddAirship(FShadowGodsMeshBuilder& Builder, const FAirship& Ship)
{
	// Ship space: bow along +X, starboard +Y, the deck's edge at Z = 0 amidships.
	FRandomStream Random(Ship.Seed);
	const float HalfL = Ship.Length * 0.5f;
	constexpr int32 Sections = 16;
	constexpr int32 Around = 9;
	auto HalfBeam = [&Ship](float T)
	{
		const float Profile = T < 0.4f ? FMath::Lerp(0.62f, 1.f, FMath::Sin(T / 0.4f * HALF_PI))
			: FMath::Pow(FMath::Max(FMath::Cos((T - 0.4f) / 0.6f * HALF_PI), 0.f), 0.75f);
		return FMath::Max(Ship.Beam * 0.5f * Profile, 4.f);
	};
	auto KeelDepth = [&Ship](float T)
	{
		return Ship.Depth * (T < 0.4f ? FMath::Lerp(0.78f, 1.f, FMath::Sin(T / 0.4f * HALF_PI)) : FMath::Lerp(1.f, 0.3f, FMath::Pow((T - 0.4f) / 0.6f, 1.4f)));
	};
	auto Sheer = [](float T) { return 70.f * FMath::Square(2.f * T - 1.f); };
	auto Angle = [](int32 K) { return PI * (static_cast<float>(K) / (Around - 1) - 0.5f); };
	auto HullPoint = [&](float T, int32 K)
	{
		const float Phi = Angle(K);
		return FVector(-HalfL + T * Ship.Length, HalfBeam(T) * FMath::Sin(Phi), Sheer(T) - KeelDepth(T) * FMath::Pow(FMath::Max(FMath::Cos(Phi), 0.f), 1.4f));
	};
	auto Outward = [&](int32 K)
	{
		const float Phi = Angle(K);
		return FVector(0.f, FMath::Sin(Phi), -FMath::Cos(Phi));
	};
	auto T = [](int32 Section) { return static_cast<float>(Section) / Sections; };

	// The hull's skin (only the lower strakes on the slipway's unfinished hull), the transom, the deck.
	for (int32 Section = 0; Section < Sections; ++Section)
	{
		for (int32 K = 0; K < Around - 1; ++K)
		{
			if (Ship.bFrameOnly && (K < 3 || K > Around - 4) )
			{
				continue;
			}
			Builder.AddQuad(Ship.Hull, HullPoint(T(Section), K), HullPoint(T(Section + 1), K), HullPoint(T(Section + 1), K + 1), HullPoint(T(Section), K + 1), (Outward(K) + Outward(K + 1)).GetSafeNormal());
		}
	}
	if (!Ship.bFrameOnly)
	{
		const FVector Stern(-HalfL, 0.f, Sheer(0.f) - KeelDepth(0.f) * 0.45f);
		for (int32 K = 0; K < Around - 1; ++K)
		{
			Builder.AddQuad(Ship.Hull, Stern, HullPoint(0.f, K), HullPoint(0.f, K + 1), Stern, FVector(-1.f, 0.f, 0.f));
		}
		for (int32 Section = 0; Section < Sections; ++Section)
		{
			Builder.AddQuad(Planks, HullPoint(T(Section), 0) - FVector(0.f, 0.f, 4.f), HullPoint(T(Section + 1), 0) - FVector(0.f, 0.f, 4.f),
				HullPoint(T(Section + 1), Around - 1) - FVector(0.f, 0.f, 4.f), HullPoint(T(Section), Around - 1) - FVector(0.f, 0.f, 4.f), FVector::UpVector);
		}
	}

	// Keel, stem and sternpost; the ribs (all of them showing on the unfinished hull); wales.
	{
		TArray<FVector> Keel;
		for (int32 Section = 0; Section <= Sections; ++Section)
		{
			Keel.Add(HullPoint(T(Section), Around / 2) - FVector(0.f, 0.f, 8.f));
		}
		Keel.Add(HullPoint(1.f, Around / 2) + FVector(30.f, 0.f, 150.f));
		Builder.AddTube(Ship.Hull, Keel, Same(Keel.Num(), 11.f), 6, true);
		Builder.AddBeam(Ship.Hull, HullPoint(0.f, Around / 2), HullPoint(0.f, Around / 2) + FVector(-10.f, 0.f, KeelDepth(0.f) + 60.f), 18.f);
	}
	for (int32 Section = 1; Section < Sections; Section += Ship.bFrameOnly ? 1 : 3)
	{
		TArray<FVector> Rib;
		for (int32 K = 0; K < Around; ++K)
		{
			Rib.Add(HullPoint(T(Section), K) + Outward(K) * (Ship.bFrameOnly ? 0.f : 4.f));
		}
		Builder.AddTube(Ship.bFrameOnly ? Planks : Ship.Trim, Rib, Same(Rib.Num(), Ship.bFrameOnly ? 9.f : 3.5f), 5, false);
		if (Ship.bFrameOnly)
		{
			Builder.AddBeam(Planks, HullPoint(T(Section), 0), HullPoint(T(Section), Around - 1), 9.f);
		}
	}
	if (Ship.bFrameOnly)
	{
		return;
	}
	for (int32 K : { 1, Around - 2 })
	{
		TArray<FVector> Wale;
		for (int32 Section = 0; Section <= Sections; ++Section)
		{
			Wale.Add(HullPoint(T(Section), K) + Outward(K) * 5.f);
		}
		Builder.AddTube(Ship.Trim, Wale, Same(Wale.Num(), 4.5f), 5, false);
	}
	// The gunwale rail, on posts.
	for (int32 K : { 0, Around - 1 })
	{
		TArray<FVector> Rail;
		for (int32 Section = 0; Section <= Sections; ++Section)
		{
			const FVector Edge = HullPoint(T(Section), K);
			Rail.Add(Edge + FVector(0.f, 0.f, 48.f));
			if (Section % 2 == 0)
			{
				Builder.AddBeam(Ship.Hull, Edge, Edge + FVector(0.f, 0.f, 48.f), 5.f);
			}
		}
		Builder.AddTube(Ship.Hull, Rail, Same(Rail.Num(), 4.f), 5, false);
	}
	// Glowing portholes along both sides.
	for (int32 Section = 3; Section < Sections - 2; Section += 2)
	{
		for (int32 K : { 2, Around - 3 })
		{
			Builder.AddBlob(Ship.Cells, HullPoint(T(Section) + 0.03f, K) + Outward(K) * 2.f, FVector(10.f, 10.f, 10.f), 1, 0.f, 1.f);
		}
	}

	// Bowsprit and figurehead; the stern cabin with its lit windows and the wheel; the guns.
	const FVector Bow = HullPoint(1.f, 0) + FVector(0.f, 0.f, 0.f);
	Builder.AddBeam(Ship.Hull, Bow + FVector(-80.f, 0.f, 10.f), Bow + FVector(320.f, 0.f, 140.f), 14.f);
	if (Ship.bFigurehead)
	{
		Builder.AddBlob(Ship.Trim, Bow + FVector(20.f, 0.f, -40.f), FVector(55.f, 22.f, 30.f), 2, 0.05f, 2.f);
		Builder.AddExtrudedPolygon(Ship.Trim, { FVector2D(0.f, 0.f), FVector2D(-70.f, 60.f), FVector2D(-20.f, 10.f) }, 4.f);
	}
	{
		const float CabinT0 = 0.05f, CabinT1 = 0.24f;
		const float Half = HalfBeam(0.15f) * 0.72f;
		const float X0 = -HalfL + CabinT0 * Ship.Length, X1 = -HalfL + CabinT1 * Ship.Length;
		const float Floor = Sheer(0.15f) - 4.f;
		Builder.AddBox(Planks, FVector((X0 + X1) * 0.5f, 0.f, Floor + 105.f), FVector((X1 - X0) * 0.5f, Half, 105.f));
		Builder.AddGableRoof(Copper, Planks, FVector((X0 + X1) * 0.5f, 0.f, Floor + 210.f), X1 - X0 + 20.f, Half * 2.f + 20.f, 70.f, 14.f, 8.f);
		for (int32 Window = -1; Window <= 1; ++Window)
		{
			Builder.AddBox(DimGlow, FVector(X0 - 2.f, Window * Half * 0.6f, Floor + 120.f), FVector(3.f, 22.f, 30.f));
			Builder.AddBox(Ship.Trim, FVector(X0 - 4.f, Window * Half * 0.6f, Floor + 154.f), FVector(4.f, 26.f, 4.f));
		}
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Builder.AddBox(DimGlow, FVector((X0 + X1) * 0.5f, Side * (Half + 2.f), Floor + 120.f), FVector(30.f, 3.f, 26.f));
		}
		const FVector Wheel(X1 + 70.f, 0.f, Floor + 110.f);
		Builder.AddBeam(Ship.Hull, Wheel - FVector(0.f, 0.f, 110.f), Wheel, 12.f);
		TArray<FVector> Rim;
		for (int32 Step = 0; Step <= 12; ++Step)
		{
			const float A = 2.f * PI * Step / 12;
			Rim.Add(Wheel + FVector(6.f, FMath::Cos(A) * 45.f, FMath::Sin(A) * 45.f));
		}
		Builder.AddTube(Ship.Trim, Rim, Same(Rim.Num(), 4.f), 5, false);
		for (int32 Spoke = 0; Spoke < 4; ++Spoke)
		{
			const float A = PI * Spoke / 4;
			Builder.AddBeam(Ship.Trim, Wheel + FVector(6.f, FMath::Cos(A) * 58.f, FMath::Sin(A) * 58.f), Wheel + FVector(6.f, -FMath::Cos(A) * 58.f, -FMath::Sin(A) * 58.f), 3.f);
		}
	}
	if (Ship.bGuns)
	{
		for (float GunT : { 0.36f, 0.52f, 0.68f })
		{
			for (int32 K : { 0, Around - 1 })
			{
				const FVector Port = HullPoint(GunT, K);
				const FVector Out = Outward(K) * FVector(0.f, 1.f, 0.f);
				Builder.AddTube(Iron, { Port - Out * 40.f + FVector(0.f, 0.f, 20.f), Port + Out * 70.f + FVector(0.f, 0.f, 26.f) }, { 13.f, 9.f }, 8, true);
			}
		}
	}

	// Engines on outriggers at the stern quarters: a brass nacelle, a three-bladed screw.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float EngineT = 0.2f;
		const float X = -HalfL + EngineT * Ship.Length;
		const FVector Root(X, Side * HalfBeam(EngineT) * 0.92f, Sheer(EngineT) - 50.f);
		const FVector Pod(X, Side * (HalfBeam(EngineT) + 250.f), 40.f);
		Builder.AddBeam(Iron, Root, Pod, 18.f);
		Builder.AddBeam(Iron, Root + FVector(0.f, 0.f, -80.f), Pod - FVector(0.f, 0.f, 20.f), 10.f);
		Builder.AddTube(Ship.Trim, { Pod + FVector(110.f, 0.f, 0.f), Pod + FVector(60.f, 0.f, 0.f), Pod + FVector(-60.f, 0.f, 0.f), Pod + FVector(-100.f, 0.f, 0.f) }, { 14.f, 38.f, 36.f, 18.f }, 10, true);
		Builder.AddBlob(Ship.Cells, Pod + FVector(110.f, 0.f, 0.f), FVector(10.f, 16.f, 16.f), 1, 0.f, 1.f);
		const FVector Hub = Pod + FVector(-118.f, 0.f, 0.f);
		Builder.AddBlob(Iron, Hub, FVector(16.f, 14.f, 14.f), 1, 0.f, 1.f);
		const float Spin = Random.FRandRange(0.f, 120.f);
		for (int32 Blade = 0; Blade < 3; ++Blade)
		{
			const float A = FMath::DegreesToRadians(Spin + 120.f * Blade);
			const FVector Along(0.f, -FMath::Sin(A), FMath::Cos(A));
			Builder.AddOrientedBox(Ship.Hull, Hub + Along * 62.f, FRotator(0.f, 0.f, Spin + 120.f * Blade), FVector(4.f, 13.f, 56.f));
		}
	}
	// A deep rudder under the stern.
	{
		const FTransform Saved = Builder.GetTransform();
		Builder.SetTransform(FTransform(FMatrix(FVector(1.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(0.f, -1.f, 0.f), FVector(-HalfL - 10.f, 0.f, -KeelDepth(0.f) * 0.6f))) * Saved);
		Builder.AddExtrudedPolygon(Ship.Hull, { FVector2D(0.f, 40.f), FVector2D(40.f, -KeelDepth(0.f) * 0.7f), FVector2D(-90.f, -KeelDepth(0.f) * 0.9f), FVector2D(-110.f, 20.f) }, 10.f);
		Builder.SetTransform(Saved);
	}

	// The gas envelopes: canvas over frames, battens, a brass nose cap, fins; lift cells of glowing
	// aether rising from the deck to each envelope; the rigging.
	const float R = Ship.EnvelopeRadius;
	const float EL = Ship.EnvelopeLength;
	for (int32 Envelope = 0; Envelope < Ship.Envelopes; ++Envelope)
	{
		const float OffsetY = Ship.Envelopes == 2 ? (Envelope == 0 ? -1.f : 1.f) * R * 1.02f : 0.f;
		const FVector Center(Ship.Length * 0.04f, OffsetY, Ship.EnvelopeHeight);
		Builder.AddBlob(Ship.Envelope, Center, FVector(EL * 0.5f, R, R * 0.94f), 3, 0.004f, 1.2f);
		auto Profile = [EL](float X) { return FMath::Sqrt(FMath::Max(0.f, 1.f - FMath::Square(2.f * X / EL))); };
		for (int32 Frame = 1; Frame < 8; ++Frame)
		{
			const float X = -EL * 0.5f + EL * Frame / 8.f;
			const float F = Profile(X) * 1.012f;
			TArray<FVector> Hoop;
			for (int32 Step = 0; Step <= 20; ++Step)
			{
				const float A = 2.f * PI * Step / 20;
				Hoop.Add(Center + FVector(X, FMath::Cos(A) * R * F, FMath::Sin(A) * R * 0.94f * F));
			}
			Builder.AddTube(Ship.Bands, Hoop, Same(Hoop.Num(), 5.f), 4, false);
		}
		for (float A : { 0.f, HALF_PI, PI, 0.75f * PI, 0.25f * PI })
		{
			TArray<FVector> Batten;
			for (int32 Step = 1; Step < 14; ++Step)
			{
				const float X = -EL * 0.5f + EL * Step / 14.f;
				const float F = Profile(X) * 1.008f;
				Batten.Add(Center + FVector(X, FMath::Cos(A) * R * F, FMath::Sin(A) * R * 0.94f * F));
			}
			Builder.AddTube(Ship.Bands, Batten, Same(Batten.Num(), 4.f), 4, false);
		}
		Builder.AddBlob(Ship.Trim, Center + FVector(EL * 0.5f - 30.f, 0.f, 0.f), FVector(45.f, R * 0.18f, R * 0.18f), 2, 0.f, 1.f);
		// Tail fins: above and below, and to either side.
		for (int32 Fin = 0; Fin < 4; ++Fin)
		{
			const float A = HALF_PI * Fin;
			const FVector Out(0.f, FMath::Cos(A), FMath::Sin(A));
			const FVector Root = Center + FVector(-EL * 0.36f, 0.f, 0.f) + Out * R * 0.55f;
			const FTransform Saved = Builder.GetTransform();
			Builder.SetTransform(FTransform(FMatrix(FVector(-1.f, 0.f, 0.f), Out, FVector::CrossProduct(FVector(-1.f, 0.f, 0.f), Out), Root)) * Saved);
			Builder.AddExtrudedPolygon(Fin % 2 == 0 ? Ship.Bands : Ship.Envelope, { FVector2D(0.f, 0.f), FVector2D(EL * 0.16f, 0.f), FVector2D(EL * 0.2f, R * 0.85f), FVector2D(EL * 0.07f, R * 0.7f) }, 6.f);
			Builder.SetTransform(Saved);
		}
		// Lift cells.
		for (float CellT : { 0.32f, 0.68f })
		{
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				const float X = -HalfL + CellT * Ship.Length;
				const FVector Foot(X, OffsetY * 0.5f + Side * HalfBeam(CellT) * 0.45f, Sheer(CellT));
				const float Top = Ship.EnvelopeHeight - R * 0.9f;
				Builder.AddCylinder(Ship.Trim, Foot, 36.f, 36.f, 24.f, 10, false, true);
				Builder.AddCylinder(Ship.Cells, Foot + FVector(0.f, 0.f, 24.f), 26.f, 26.f, Top - Foot.Z - 48.f, 10, false, false);
				Builder.AddCylinder(Ship.Trim, FVector(Foot.X, Foot.Y, Top - 24.f), 36.f, 30.f, 24.f, 10, false, true);
				for (float Band = 0.25f; Band < 1.f; Band += 0.25f)
				{
					Builder.AddCylinder(Ship.Trim, Foot + FVector(0.f, 0.f, 24.f + (Top - Foot.Z - 48.f) * Band), 29.f, 29.f, 6.f, 10, false, false);
				}
			}
		}
		// Rigging from the envelope's flanks to the gunwales.
		for (float RigT : { 0.15f, 0.38f, 0.62f, 0.85f })
		{
			const float X = -HalfL + RigT * Ship.Length;
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				const FVector Top = Center + FVector(X - Center.X, Side * R * 0.6f * Profile(X - Center.X), -R * 0.78f * Profile(X - Center.X));
				Builder.AddBeam(Rope, Top, FVector(X, Side * HalfBeam(RigT), Sheer(RigT) + 48.f), 2.5f);
			}
		}
		// A pennant streaming from the tail.
		const FVector Tail = Center + FVector(-EL * 0.5f + 10.f, 0.f, 0.f);
		const FTransform Saved = Builder.GetTransform();
		Builder.SetTransform(FTransform(FMatrix(FVector(-1.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(0.f, 1.f, 0.f), Tail)) * Saved);
		Builder.AddExtrudedPolygon(Ship.Bands, { FVector2D(0.f, -30.f), FVector2D(260.f, -10.f), FVector2D(0.f, 30.f) }, 2.f);
		Builder.SetTransform(Saved);
	}
}

// --- the city ------------------------------------------------------------------------------------

void FShadowGodsSliceArt::BuildGaleport()
{
	BuildGreyspire();
	BuildGaleportStreets();
	BuildGaleportDecks();
	BuildGaleportRounds();
	BuildAirships();
	BuildMooringMast(GetFerryMast(), 4200, true);
	BuildMooringMast(GetDuskwatchMast(), 4210, false);
	BuildMooringMast(GetAshgraveMast(), 4220, false);

	// Landmarks one by one, houses batched by block (each culls on its own).
	const FPlan& Plan = GetPlan();
	for (int32 Index = 0; Index < Plan.LandmarkCount; ++Index)
	{
		FShadowGodsMeshBuilder Builder(2000 + Index);
		AddGaleportLandmark(Builder, Plan.Buildings[Index]);
		Spawn(Builder, TEXT("GaleportLandmark"));
	}
	TMap<FIntPoint, TArray<int32>> Blocks;
	for (int32 Index = Plan.LandmarkCount; Index < Plan.Buildings.Num(); ++Index)
	{
		const FVector2D Local = ToLocal(Plan.Buildings[Index].Location);
		Blocks.FindOrAdd(FIntPoint(FMath::FloorToInt(Local.X / 3000.f), FMath::FloorToInt(Local.Y / 3000.f))).Add(Index);
	}
	for (const TPair<FIntPoint, TArray<int32>>& Block : Blocks)
	{
		FShadowGodsMeshBuilder Builder(2100 + Block.Value[0]);
		for (int32 Index : Block.Value)
		{
			AddHarborHouse(Builder, Plan.Buildings[Index]);
		}
		Spawn(Builder, TEXT("GaleportHouses"));
	}
	SpawnKitLamps();
}

void FShadowGodsSliceArt::BuildGreyspire()
{
	// Greyspire's cliffs as a sculpted skin over the terrain, from the summit's rim down to the
	// foot: limestone fluted by rain into vertical ribs, bulging into buttresses, banded by strata
	// in paler and greyer courses - strongest where the face is sheer, fading into the slope below.
	// A lip of broken rock beyond the balustrade; scree on the lower slopes; the crag's spires.
	const FName Limestone(TEXT("Stone_Rock:Ash"));
	const FName PaleRock(TEXT("Stone_Rock:Pale"));
	const FName BoneRock(TEXT("Stone_Rock:Bone"));
	constexpr int32 Sectors = 12;
	constexpr float ColumnStep = 0.45f;
	constexpr int32 Rows = 40;
	auto SkinPoint = [](float Angle, float T, float& OutSteep)
	{
		const float Edge = GaleportEdgeRadius(Angle);
		const float Foot = GreyspireFootAt(Angle);
		const float Radius = Edge + T * (Foot - Edge);
		const FVector2D OutLocal = Polar(Angle, 1.f);
		const FVector2D Spot2D = ToWorld2D(Polar(Angle, Radius));
		const float Ground = T <= 0.f ? GaleportHeight - 6.f : GetGroundHeight(Spot2D);
		const float Step = 60.f;
		const float Rise = GetGroundHeight(ToWorld2D(Polar(Angle, Radius - Step))) - GetGroundHeight(ToWorld2D(Polar(Angle, Radius + Step)));
		OutSteep = FMath::Clamp((Rise / (2.f * Step) - 0.45f) / 1.1f, 0.f, 1.f);
		const float Flute = FMath::Pow(1.f - FMath::Abs(FMath::PerlinNoise2D(FVector2D(Angle * 0.38f, T * 2.6f) + FVector2D(1.3f, 7.9f))), 3.f);
		const float Buttress = FMath::PerlinNoise2D(FVector2D(Angle * 0.055f, T * 1.3f) + FVector2D(5.5f, 2.1f));
		const float Strata = FMath::Sin(Ground / 135.f + 2.2f * FMath::PerlinNoise2D(FVector2D(Angle * 0.09f, T * 3.5f)));
		const float Push = T <= 0.f ? 0.f : 25.f + OutSteep * (170.f * Flute + 260.f * FMath::Max(Buttress, -0.3f) + 40.f * Strata) + (1.f - OutSteep) * 20.f * Flute;
		const FVector2D Out = OutLocal.GetRotated(GaleportFrontYaw);
		return FVector(Spot2D + Out * FMath::Max(Push, 8.f), Ground);
	};
	auto RowT = [](int32 Row) { return FMath::Pow(static_cast<float>(Row) / Rows, 1.45f) * 0.97f; };
	for (int32 Sector = 0; Sector < Sectors; ++Sector)
	{
		FShadowGodsMeshBuilder Builder(3000 + Sector);
		FRandomStream& Random = Builder.GetRandom();
		const float A0 = -180.f + 30.f * Sector;
		const int32 Columns = FMath::RoundToInt(30.f / ColumnStep);
		TArray<FVector> Previous, Current;
		TArray<float> Steep, Unused;
		for (int32 Column = 0; Column <= Columns; ++Column)
		{
			const float Angle = A0 + Column * ColumnStep;
			Current.Reset();
			Steep.Reset();
			for (int32 Row = 0; Row <= Rows; ++Row)
			{
				float Steepness = 0.f;
				Current.Add(SkinPoint(Angle, RowT(Row), Steepness));
				Steep.Add(Steepness);
			}
			if (Column > 0)
			{
				const FVector Out(Polar(Angle, 1.f).GetRotated(GaleportFrontYaw), 0.f);
				for (int32 Row = 0; Row < Rows; ++Row)
				{
					const float Z = (Current[Row].Z + Current[Row + 1].Z) * 0.5f;
					// Strata: a paler course now and then, its edges wandering.
					const int32 Band = FMath::FloorToInt((Z + 260.f * FMath::PerlinNoise2D(FVector2D(Angle * 0.05f, Z * 0.0015f))) / 760.f);
					const FName Surface = (Band % 4 == 1) ? BoneRock : Limestone;
					Builder.AddQuad(Surface, Previous[Row], Current[Row], Current[Row + 1], Previous[Row + 1], Out + FVector(0.f, 0.f, 0.3f));
				}
			}
			Swap(Previous, Current);
		}
		// The rim's lip, and scree down the lower slopes.
		for (float Angle = A0; Angle < A0 + 30.f; Angle += Random.FRandRange(1.f, 2.2f))
		{
			const float Edge = GaleportEdgeRadius(Angle);
			if (!IsRimOpening(Polar(Angle, Edge - GaleportRimInset)) && Random.FRand() < 0.8f)
			{
				const FVector2D Spot2D = ToWorld2D(Polar(Angle + Random.FRandRange(-0.5f, 0.5f), Edge - Random.FRandRange(60.f, 200.f)));
				Builder.AddOrientedBox(Limestone, FVector(Spot2D, GaleportHeight - 50.f), FRotator(Random.FRandRange(-10.f, 10.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-10.f, 10.f)),
					FVector(Random.FRandRange(90.f, 200.f), Random.FRandRange(120.f, 260.f), Random.FRandRange(45.f, 90.f)), 25.f);
			}
			if (Random.FRand() < 0.55f)
			{
				const float T = Random.FRandRange(0.55f, 0.95f);
				const FVector2D Spot2D = ToWorld2D(Polar(Angle, Edge + T * (GreyspireFootAt(Angle) - Edge)));
				const FVector Half(Random.FRandRange(80.f, 220.f), Random.FRandRange(100.f, 260.f), Random.FRandRange(60.f, 160.f));
				Builder.AddOrientedBox(Random.FRand() < 0.6f ? Limestone : Rock, FVector(Spot2D, GetGroundHeight(Spot2D) - Half.Z * 0.3f),
					FRotator(Random.FRandRange(-20.f, 20.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-20.f, 20.f)), Half, FMath::Min(Half.X, Half.Y) * 0.3f);
			}
		}
		Spawn(Builder, TEXT("GreyspireCliffs"));
	}

	// The crag: broad broken blocks round its foot, stone spires rising with its slope, the
	// tallest at its heart - the spire that names the mountain.
	{
		FShadowGodsMeshBuilder Builder(3100);
		FRandomStream& Random = Builder.GetRandom();
		for (int32 Piece = 0; Piece < 90; ++Piece)
		{
			const float Distance = GreyspireCragRadius * FMath::Sqrt(Random.FRand()) * 0.92f;
			const float Around = Random.FRandRange(-180.f, 180.f);
			const FVector2D Local = GreyspireCragLocal + Polar(Around, Distance);
			const FVector2D Spot2D = ToWorld2D(Local);
			const float Ground = GetGroundHeight(Spot2D);
			if (Ground < GaleportHeight + 150.f || Local.Size() < GaleportEdgeRadius(AngleOf(Local)) - GaleportRimInset + 100.f)
			{
				continue;
			}
			const float Closeness = 1.f - Distance / GreyspireCragRadius;
			if (Piece % 5 == 0)
			{
				const FVector Half(Random.FRandRange(260.f, 520.f), Random.FRandRange(260.f, 520.f), Random.FRandRange(300.f, 700.f));
				Builder.AddOrientedBox(Random.FRand() < 0.7f ? Limestone : Rock, FVector(Spot2D, Ground - Half.Z * 0.3f), FRotator(Random.FRandRange(-15.f, 15.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-12.f, 12.f)), Half, Half.X * 0.3f);
			}
			else
			{
				const float Height = (700.f + 2200.f * Closeness * Closeness) * Random.FRandRange(0.75f, 1.2f);
				const float Radius = FMath::Lerp(260.f, 520.f, Random.FRand()) * FMath::Lerp(1.f, 1.3f, Closeness);
				const FVector2D Lean = Polar(Around, 1.f).GetRotated(GaleportFrontYaw) * Height * Random.FRandRange(0.02f, 0.12f) * (1.f - Closeness);
				Builder.AddCone(Random.FRand() < 0.75f ? Limestone : PaleRock, FVector(Spot2D, Ground - 250.f), FVector(Spot2D + Lean, Ground + Height), Radius, 5);
			}
		}
		const FVector2D Peak = ToWorld2D(GreyspireCragLocal);
		const float PeakGround = GetGroundHeight(Peak);
		Builder.AddCone(Limestone, FVector(Peak, PeakGround - 300.f), FVector(Peak + FVector2D(80.f, -60.f), PeakGround + 3900.f), 720.f, 5);
		Builder.AddCone(PaleRock, FVector(Peak + FVector2D(420.f, -260.f), PeakGround - 200.f), FVector(Peak + FVector2D(560.f, -380.f), PeakGround + 2700.f), 480.f, 5);
		Builder.AddCone(Limestone, FVector(Peak + FVector2D(-380.f, 300.f), PeakGround - 200.f), FVector(Peak + FVector2D(-470.f, 360.f), PeakGround + 2300.f), 430.f, 6);
		Spawn(Builder, TEXT("GreyspireCrag"));
	}

	// Pines on the lower skirts, round the back and sides (the Vale's farms and the mill lie in front).
	{
		FShadowGodsMeshBuilder Builder(3200);
		FRandomStream& Random = Builder.GetRandom();
		for (int32 Tree = 0; Tree < 420; ++Tree)
		{
			const float Angle = Random.FRandRange(-180.f, 180.f);
			if (FMath::Abs(Angle) < 60.f)
			{
				continue;
			}
			const float Edge = GaleportEdgeRadius(Angle);
			const float Radius = FMath::Lerp(Edge + (GreyspireFootRadius - Edge) * 0.55f, GreyspireFootRadius * 1.08f, Random.FRand());
			const FVector2D Spot2D = ToWorld2D(Polar(Angle, Radius));
			if (GetLevelGround(Spot2D) > 0.05f || RimDistance(Spot2D) > GroundHalfExtent - 300.f)
			{
				continue;
			}
			const float Ground = GetGroundHeight(Spot2D);
			const float Slope = FMath::Abs(GetGroundHeight(Spot2D + FVector2D(150.f, 0.f)) - GetGroundHeight(Spot2D - FVector2D(150.f, 0.f)))
				+ FMath::Abs(GetGroundHeight(Spot2D + FVector2D(0.f, 150.f)) - GetGroundHeight(Spot2D - FVector2D(0.f, 150.f)));
			if (Slope > 260.f)
			{
				continue; // too steep for a tree to hold
			}
			AddPine(Builder, FVector(Spot2D, Ground - 20.f), Random.FRandRange(550.f, 1000.f), Random.FRandRange(160.f, 260.f));
		}
		Spawn(Builder, TEXT("GreyspirePines"), false, true, FVector::ZeroVector, 60000.f);
	}
}

void FShadowGodsSliceArt::BuildGaleportStreets()
{
	const FPlan& Plan = GetPlan();
	const float Floor = GaleportHeight;

	// The square: flagstones round the monument, a brass compass rose, rings of darker stone.
	{
		FShadowGodsMeshBuilder Builder(3300);
		Builder.SetTransform(FTransform(FRotator(0.f, GaleportFrontYaw, 0.f), ToWorld(FVector2D::ZeroVector)));
		Builder.AddCylinder(Ashlar, FVector(0.f, 0.f, -20.f), SquareRadius, SquareRadius, 24.f, 64, false, true);
		for (float Radius : { 560.f, 1000.f, SquareRadius - 30.f })
		{
			Builder.AddTube(Granite, Ring(FVector(0.f, 0.f, 4.f), Radius, Radius, 48), Same(49, 16.f), 4, false);
		}
		for (int32 Point = 0; Point < 16; ++Point)
		{
			const float A = 22.5f * Point;
			const float Length = Point % 4 == 0 ? 900.f : (Point % 2 == 0 ? 650.f : 450.f);
			const FVector2D Tip = Polar(A, Length);
			const FVector2D Left = Polar(A - 90.f, Point % 4 == 0 ? 70.f : 45.f) + Polar(A, 420.f);
			const FVector2D Right = Polar(A + 90.f, Point % 4 == 0 ? 70.f : 45.f) + Polar(A, 420.f);
			const FTransform Saved = Builder.GetTransform();
			Builder.SetTransform(FTransform(FVector(0.f, 0.f, 6.f)) * Saved);
			Builder.AddExtrudedPolygon(Point % 4 == 0 ? Brass : Granite, { Left, Tip, Right }, 3.f);
			Builder.SetTransform(Saved);
		}
		// Avenue paving from the square out to the ring, with kerbs.
		for (float Angle : { 0.f, 60.f, -60.f, 120.f, -120.f, 180.f })
		{
			const FVector2D A = Polar(Angle, SquareRadius - 20.f);
			const FVector2D B = Polar(Angle, RingRadius - StreetHalfWidth);
			const FVector2D Middle = (A + B) * 0.5f;
			const float Length = static_cast<float>(FVector2D::Distance(A, B));
			Builder.AddOrientedBox(Ashlar, FVector(Middle, -8.f), FRotator(0.f, Angle, 0.f), FVector(Length * 0.5f, StreetHalfWidth - 50.f, 12.f));
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Builder.AddOrientedBox(Granite, FVector(Middle + Polar(Angle + 90.f, Side * (StreetHalfWidth - 40.f)), -4.f), FRotator(0.f, Angle, 0.f), FVector(Length * 0.5f, 12.f, 12.f));
			}
			for (float Along = 200.f; Along < Length; Along += 260.f)
			{
				Builder.AddOrientedBox(Granite, FVector(A + Polar(Angle, Along), 4.f), FRotator(0.f, Angle, 0.f), FVector(3.f, StreetHalfWidth - 52.f, 1.f));
			}
		}
		Spawn(Builder, TEXT("GaleportSquare"), false, false);
	}

	// The rim's balustrade, its lamps, and benches looking out.
	{
		FShadowGodsMeshBuilder Builder(3400);
		constexpr int32 Segments = 220;
		int32 LampCount = 0;
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			const float A0 = -180.f + 360.f * Segment / Segments;
			const float A1 = -180.f + 360.f * (Segment + 1) / Segments;
			const FVector2D P0 = Polar(A0, GaleportEdgeRadius(A0) - GaleportRimInset);
			const FVector2D P1 = Polar(A1, GaleportEdgeRadius(A1) - GaleportRimInset);
			if (IsRimOpening((P0 + P1) * 0.5f, 10.f) || GetGroundHeight(ToWorld2D((P0 + P1) * 0.5f)) > Floor + 40.f)
			{
				continue;
			}
			const FVector W0 = ToWorld(P0), W1 = ToWorld(P1);
			Builder.AddBeam(Granite, W0 + FVector(0.f, 0.f, 8.f), W1 + FVector(0.f, 0.f, 8.f), 34.f, 16.f);
			Builder.AddBeam(Ashlar, W0 + FVector(0.f, 0.f, 104.f), W1 + FVector(0.f, 0.f, 104.f), 30.f, 12.f);
			Builder.AddBox(Ashlar, W0 + FVector(0.f, 0.f, 58.f), FVector(16.f, 16.f, 50.f));
			for (float T : { 0.25f, 0.5f, 0.75f })
			{
				const FVector Baluster = FMath::Lerp(W0, W1, T);
				Builder.AddCylinder(Ashlar, Baluster + FVector(0.f, 0.f, 16.f), 7.f, 9.f, 40.f, 6, false, false);
				Builder.AddCylinder(Ashlar, Baluster + FVector(0.f, 0.f, 56.f), 9.f, 6.f, 42.f, 6, false, false);
			}
			if (Segment % 9 == 0)
			{
				const FVector2D Inward = -Polar(A0, 1.f).GetRotated(GaleportFrontYaw) * 30.f;
				AddAetherLamp(Builder, W0 + FVector(Inward, 0.f), 330.f, (LampCount++ % 3) == 0);
			}
		}
		Spawn(Builder, TEXT("GaleportRim"));
	}

	// Street lamps along the avenues and the ring, trees in planters round the square, bunting.
	{
		FShadowGodsMeshBuilder Builder(3500);
		int32 LampCount = 0;
		for (float Angle : { 0.f, 60.f, -60.f, 120.f, -120.f, 180.f })
		{
			for (float Radius : { 2350.f, 3200.f })
			{
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					const FVector2D Spot = Polar(Angle, Radius) + Polar(Angle + 90.f, Side * (StreetHalfWidth + 30.f));
					AddAetherLamp(Builder, ToWorld(Spot), 340.f, (LampCount++ % 4) == 0);
				}
			}
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				const FVector2D Spot = Polar(Angle + Side * 14.f, 2000.f);
				const FVector Base = ToWorld(Spot);
				Builder.AddCylinder(Granite, Base, 120.f, 115.f, 60.f, 14, false, true);
				Builder.AddCylinder(Mud, Base + FVector(0.f, 0.f, 58.f), 105.f, 105.f, 4.f, 14, false, true);
				AddTree(Builder, Base + FVector(0.f, 0.f, 60.f), 340.f, 230.f, 3500 + static_cast<int32>(Angle) + Side, false);
			}
			// Bunting across the avenue between two poles.
			const FVector2D Middle = Polar(Angle, 2780.f);
			const FVector Left = ToWorld(Middle + Polar(Angle - 90.f, StreetHalfWidth + 20.f));
			const FVector Right = ToWorld(Middle + Polar(Angle + 90.f, StreetHalfWidth + 20.f));
			for (const FVector& Pole : { Left, Right })
			{
				Builder.AddCylinder(Iron, Pole, 6.f, 5.f, 620.f, 6, false, true);
			}
			TArray<FVector> Line;
			for (int32 Step = 0; Step <= 10; ++Step)
			{
				const float T = Step / 10.f;
				Line.Add(FMath::Lerp(Left, Right, T) + FVector(0.f, 0.f, 600.f - 90.f * 4.f * T * (1.f - T)));
			}
			Builder.AddTube(Rope, Line, Same(Line.Num(), 1.5f), 4, false);
			const FName Colours[] = { Navy, Crimson, Canvas, Ochre };
			for (int32 Flag = 1; Flag < 10; ++Flag)
			{
				const FVector Hang = Line[Flag];
				const FVector Along = (Line[Flag + 1] - Line[Flag - 1]).GetSafeNormal();
				const FTransform Saved = Builder.GetTransform();
				Builder.SetTransform(FTransform(FMatrix(Along, FVector(0.f, 0.f, -1.f), FVector::CrossProduct(Along, FVector(0.f, 0.f, -1.f)), Hang)));
				Builder.AddExtrudedPolygon(Colours[Flag % 4], { FVector2D(-22.f, 0.f), FVector2D(0.f, 45.f), FVector2D(22.f, 0.f) }, 1.f);
				Builder.SetTransform(Saved);
			}
		}
		for (float Angle = -175.f; Angle < 180.f; Angle += 15.f)
		{
			const float Side = FMath::RoundToInt(Angle / 15.f) % 2 == 0 ? 1.f : -1.f;
			const FVector2D Spot = Polar(Angle, RingRadius + Side * (StreetHalfWidth + 25.f));
			AddAetherLamp(Builder, ToWorld(Spot), 340.f, (LampCount++ % 4) == 0);
		}
		// Market stalls round the square's edge, a few benches and cargo on the landing.
		const float StallAngles[] = { 18.f, 78.f, -42.f, -102.f, 138.f };
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(StallAngles); ++Index)
		{
			const float Angle = StallAngles[Index];
			FShadowGodsSliceArtLayout::FPlacement Stall;
			Stall.Location = ToWorld(Polar(Angle, 1390.f));
			Stall.Rotation = FRotator(0.f, ToWorldYaw(Angle) - 90.f, 0.f);
			Stall.Size = static_cast<float>(Index % 4);
			AddStall(Builder, Stall, false);
		}
		if (const FYard* Landing = Plan.FindYard(TEXT("Landing")))
		{
			for (int32 Pile = 0; Pile < 6; ++Pile)
			{
				const FVector2D Spot = Landing->Center + Polar(AngleOf(Landing->Center) + 90.f + (Pile % 2 ? 180.f : 0.f), 650.f + (Pile / 2) * 140.f) + Polar(0.f, (Pile / 2 - 1) * 320.f);
				AddClutterPile(Builder, ToWorld(Spot), Builder.GetRandom().FRandRange(0.f, 360.f), Pile % 3);
			}
			// A windsock on the landing.
			const FVector Sock = ToWorld(Landing->Center + Polar(-60.f, 900.f));
			Builder.AddCylinder(Iron, Sock, 8.f, 6.f, 700.f, 6, false, true);
			Builder.AddCone(Crimson, Sock + FVector(0.f, 30.f, 680.f), Sock + FVector(0.f, 260.f, 640.f), 38.f, 10);
		}
		Spawn(Builder, TEXT("GaleportStreets"), false, true, FVector::ZeroVector, 30000.f);
	}
}

void FShadowGodsSliceArt::BuildGaleportDecks()
{
	const FPlan& Plan = GetPlan();
	for (const FDeck& Deck : Plan.Decks)
	{
		FShadowGodsMeshBuilder Builder(3600 + static_cast<int32>(Deck.Angle + 200.f));
		const FTransform Frame(FRotator(0.f, ToWorldYaw(Deck.Angle), 0.f), ToWorld(Polar(Deck.Angle, Deck.RootRadius)));
		Builder.SetTransform(Frame);
		const float L = Deck.Length();
		const float HW = Deck.HalfWidth;
		const bool bBalcony = Deck.Kind == EDeck::Balcony;
		const bool bSlip = Deck.Kind == EDeck::Slipway;
		// Where the cliff face is, below a point along the deck (local Z).
		auto CliffZ = [&](float Along, float Lateral)
		{
			return GetGroundHeight(ToWorld2D(Deck.At(Along, Lateral))) - GaleportHeight;
		};
		const float RimAlong = GaleportRimInset + 120.f;

		if (bBalcony)
		{
			// A stone balcony on stepped corbels, a balustrade, a brass telescope on a stand, a bench.
			Builder.AddBox(Ashlar, FVector(L * 0.5f, 0.f, -25.f), FVector(L * 0.5f, HW, 25.f));
			Builder.AddBox(Granite, FVector(L * 0.5f, 0.f, -56.f), FVector(L * 0.5f + 8.f, HW + 8.f, 8.f));
			for (float Along = RimAlong; Along < L; Along += 150.f)
			{
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					for (int32 Course = 0; Course < 4; ++Course)
					{
						Builder.AddBox(Granite, FVector(Along - Course * 18.f, Side * (HW - 40.f), -80.f - Course * 40.f), FVector(28.f - Course * 4.f, 22.f, 20.f));
					}
				}
			}
			for (float Along = RimAlong; Along <= L; Along += 50.f)
			{
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					Builder.AddCylinder(Ashlar, FVector(Along, Side * (HW - 10.f), 0.f), 7.f, 9.f, 96.f, 6, false, false);
				}
			}
			for (float Lateral = -HW; Lateral <= HW; Lateral += 50.f)
			{
				Builder.AddCylinder(Ashlar, FVector(L - 10.f, Lateral, 0.f), 7.f, 9.f, 96.f, 6, false, false);
			}
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Builder.AddBox(Ashlar, FVector((RimAlong + L) * 0.5f, Side * (HW - 10.f), 102.f), FVector((L - RimAlong) * 0.5f, 14.f, 7.f));
			}
			Builder.AddBox(Ashlar, FVector(L - 10.f, 0.f, 102.f), FVector(14.f, HW, 7.f));
			const FVector Stand(L - 120.f, HW * 0.4f, 0.f);
			for (int32 Leg = 0; Leg < 3; ++Leg)
			{
				Builder.AddBeam(Brass, Stand + FRotator(0.f, 120.f * Leg, 0.f).Vector() * 40.f, Stand + FVector(0.f, 0.f, 120.f), 3.f);
			}
			Builder.AddTube(Brass, { Stand + FVector(-40.f, 0.f, 118.f), Stand + FVector(70.f, 0.f, 150.f) }, { 9.f, 13.f }, 10, true);
			Builder.AddBox(DarkPlanks, FVector(L * 0.45f, -HW * 0.5f, 42.f), FVector(90.f, 22.f, 4.f));
			for (int32 Leg = -1; Leg <= 1; Leg += 2)
			{
				Builder.AddBox(Iron, FVector(L * 0.45f + Leg * 70.f, -HW * 0.5f, 20.f), FVector(4.f, 18.f, 20.f));
			}
			Spawn(Builder, TEXT("GaleportBalcony"));
			continue;
		}

		// The deck: planking on edge beams over iron girders and crossbeams.
		Builder.AddBox(bSlip ? DarkPlanks : Planks, FVector(L * 0.5f, 0.f, -12.f), FVector(L * 0.5f, HW, 12.f));
		for (float Along = 40.f; Along < L; Along += 75.f)
		{
			Builder.AddBox(DarkPlanks, FVector(Along, 0.f, 0.5f), FVector(1.5f, HW - 4.f, 0.6f));
		}
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Builder.AddBox(DarkPlanks, FVector(L * 0.5f, Side * HW, -26.f), FVector(L * 0.5f, 12.f, 30.f));
			Builder.AddBox(Iron, FVector(L * 0.5f, Side * HW * 0.6f, -80.f), FVector(L * 0.5f, 12.f, 45.f));
		}
		for (float Along = 150.f; Along < L; Along += 300.f)
		{
			Builder.AddBox(Iron, FVector(Along, 0.f, -70.f), FVector(10.f, HW, 28.f));
		}
		// Struts from beneath the deck down into the cliff face.
		for (float Along = RimAlong + 400.f; Along < L - 50.f; Along += 520.f)
		{
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				const float AnchorAlong = RimAlong + 260.f;
				const float AnchorZ = CliffZ(AnchorAlong, Side * HW * 0.6f) - 80.f - (Along - AnchorAlong) * 0.6f;
				const float Clamped = FMath::Max(AnchorZ, CliffZ(AnchorAlong, Side * HW * 0.6f) - 1800.f);
				Builder.AddBeam(Iron, FVector(Along, Side * HW * 0.6f, -110.f), FVector(AnchorAlong, Side * HW * 0.7f, Clamped), 22.f);
			}
		}
		// Rails on posts, a rope between.
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			for (float Along = RimAlong; Along <= L; Along += 200.f)
			{
				Builder.AddBeam(DarkPlanks, FVector(Along, Side * (HW + 6.f), 0.f), FVector(Along, Side * (HW + 6.f), 112.f), 10.f);
			}
			Builder.AddBeam(Planks, FVector(RimAlong, Side * (HW + 6.f), 112.f), FVector(L, Side * (HW + 6.f), 112.f), 11.f);
			Builder.AddBeam(Rope, FVector(RimAlong, Side * (HW + 6.f), 60.f), FVector(L, Side * (HW + 6.f), 60.f), 3.f);
		}
		Builder.AddBeam(Planks, FVector(L, -HW - 6.f, 112.f), FVector(L, HW + 6.f, 112.f), 11.f);
		for (float Lateral = -HW; Lateral <= HW; Lateral += 150.f)
		{
			Builder.AddBeam(DarkPlanks, FVector(L, Lateral, 0.f), FVector(L, Lateral, 112.f), 10.f);
		}
		// Bollards with coils of rope; lamps at the root and the end.
		for (float Along = RimAlong + 300.f; Along < L - 100.f; Along += 500.f)
		{
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				const FVector Bollard(Along, Side * (HW - 34.f), 0.f);
				Builder.AddCylinder(Iron, Bollard, 17.f, 14.f, 52.f, 10, false, false);
				Builder.AddBlob(Iron, Bollard + FVector(0.f, 0.f, 54.f), FVector(20.f, 20.f, 10.f), 1, 0.f, 1.f);
				if (FMath::RoundToInt(Along / 500.f) % 2 == 0)
				{
					Builder.AddTube(Rope, Ring(Bollard + FVector(0.f, Side * -60.f, 6.f), 26.f, 26.f, 10), Same(11, 7.f), 5, false);
				}
			}
		}
		for (const float Along : { RimAlong + 120.f, L - 160.f })
		{
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				AddAetherLamp(Builder, FVector(Along, Side * (HW - 30.f), 0.f), 340.f, false);
			}
		}
		SpawnLight(Frame.TransformPosition(FVector(L - 160.f, 0.f, 330.f)), FLinearColor(0.35f, 1.f, 0.9f), 1500.f, 1500.f, false);

		if (bSlip)
		{
			// The hull on the slip: the kit's Tern in frame (her keel blocks, shores, staging and
			// timber on the deck), or a procedural hull on the cradle's trestles.
			UStaticMesh* KitFrame = Art.GetStaticMesh(UShadowGodsAirshipComponent::GetKitPath(TEXT("Tern_Frame")));
			const FVector HullAt((RimAlong + L) * 0.5f + 150.f, 0.f, 0.f);
			for (float Along = RimAlong + 400.f; !KitFrame && Along < L - 300.f; Along += 330.f)
			{
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					Builder.AddBeam(DarkPlanks, FVector(Along, Side * 200.f, 0.f), FVector(Along, Side * 160.f, 250.f), 22.f);
				}
				Builder.AddBeam(DarkPlanks, FVector(Along, -230.f, 250.f), FVector(Along, 230.f, 250.f), 24.f);
			}
			for (float Along = RimAlong + 350.f; Along < L - 250.f; Along += 260.f)
			{
				Builder.AddBeam(Planks, FVector(Along, HW - 120.f, 0.f), FVector(Along, HW - 120.f, 620.f), 9.f);
			}
			for (float Z : { 200.f, 420.f })
			{
				Builder.AddBox(Planks, FVector((RimAlong + L) * 0.5f, HW - 160.f, Z), FVector((L - RimAlong - 600.f) * 0.5f, 40.f, 4.f));
			}
			for (const float Along : { L * 0.35f, L * 0.8f })
			{
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					Builder.AddBeam(Iron, FVector(Along - 80.f, Side * (HW - 40.f), 0.f), FVector(Along, Side * (HW - 60.f), 950.f), 20.f);
					Builder.AddBeam(Iron, FVector(Along + 80.f, Side * (HW - 40.f), 0.f), FVector(Along, Side * (HW - 60.f), 950.f), 20.f);
				}
				Builder.AddBeam(Iron, FVector(Along, -HW + 50.f, 960.f), FVector(Along, HW - 50.f, 960.f), 26.f);
			}
			Builder.AddBeam(Iron, FVector(L * 0.35f, 0.f, 975.f), FVector(L * 0.8f, 0.f, 975.f), 18.f);
			Builder.AddBeam(Rope, FVector(L * 0.6f, 0.f, 970.f), FVector(L * 0.6f, 0.f, 760.f), 3.f);
			Builder.AddBox(Planks, FVector(L * 0.6f, 0.f, 740.f), FVector(160.f, 12.f, 10.f));
			for (int32 Stack = 0; Stack < 3; ++Stack)
			{
				for (int32 Layer = 0; Layer < 3 - Stack % 2; ++Layer)
				{
					Builder.AddBox(Planks, FVector(RimAlong + 260.f + Stack * 60.f, -HW + 90.f, 14.f + Layer * 26.f), FVector(40.f, 12.f + Layer * 0.f, 12.f) + FVector(0.f, 0.f, 0.f));
				}
			}
			if (KitFrame)
			{
				// Her frame's own ground (the keel blocks' feet) on the deck.
				const UStaticMeshSocket* Ground = KitFrame->FindSocket(TEXT("ground"));
				const float Lift = Ground ? -static_cast<float>(Ground->RelativeLocation.Z) : 200.f;
				if (AActor* Slip = SpawnShipActor(TEXT("SlipwayHull"), false))
				{
					UShadowGodsAirshipComponent::Create(*Slip, *KitFrame, FTransform(HullAt + FVector(0.f, 0.f, Lift)) * Frame, 0.f, false, TEXT("Ship_Slipway"));
				}
				Spawn(Builder, TEXT("GaleportDeck"));
				continue;
			}
			// The hull itself, on the cradle.
			FAirship Hull;
			Hull.Length = L - RimAlong - 700.f;
			Hull.Beam = 470.f;
			Hull.Depth = 230.f;
			Hull.bFrameOnly = true;
			Hull.Hull = Planks;
			const FTransform Saved = Builder.GetTransform();
			Builder.SetTransform(FTransform(FVector((RimAlong + L) * 0.5f + 150.f, 0.f, 250.f + Hull.Depth)) * Frame);
			AddAirship(Builder, Hull);
			Builder.SetTransform(Saved);
		}
		else
		{
			// A crane at mid-pier on the side the ships moor, cargo at the root, a mooring mast at the end.
			const float ShipSide = (Deck.Name == TEXT("GrandPier") || Deck.Name == TEXT("WestPier")) ? -1.f : 1.f;
			if (UStaticMesh* KitCrane = GetHarbourProp(TEXT("CargoCrane")))
			{
				// The kit's slewing crane, its jib swung in along the pier towards the root (clear of
				// the ship's envelope), lowering a cargo net onto the deck by the rail.
				const FTransform CraneFrame = FTransform(FRotator(0.f, 180.f, 0.f), FVector(L * 0.55f, ShipSide * (HW - 110.f), 0.f)) * Frame;
				SpawnKitProp(*KitCrane, CraneFrame, TEXT("GaleportCrane"));
				const UStaticMeshSocket* Hook = KitCrane->FindSocket(TEXT("hook"));
				const FVector HookAt = CraneFrame.TransformPosition(Hook ? Hook->RelativeLocation : FVector(767.f, 0.f, 382.f));
				const FVector NetAt = Frame.InverseTransformPosition(HookAt) * FVector(1.f, 0.f, 0.f) + FVector(0.f, ShipSide * (HW - 140.f), 0.f);
				if (UStaticMesh* Net = GetHarbourProp(TEXT("CargoNet")))
				{
					SpawnKitProp(*Net, FTransform(FRotator(0.f, 25.f, 0.f), NetAt) * Frame, TEXT("GaleportCargo"));
					const UStaticMeshSocket* Ring = Net->FindSocket(TEXT("hook_ring"));
					Builder.AddBeam(Rope, Frame.InverseTransformPosition(HookAt), NetAt + FVector(0.f, 0.f, Ring ? static_cast<float>(Ring->RelativeLocation.Z) : 261.f), 2.5f);
				}
			}
			else
			{
				const FVector Crane(L * 0.55f, ShipSide * (HW - 70.f), 0.f);
				Builder.AddCylinder(Granite, Crane, 60.f, 55.f, 50.f, 10, false, true);
				Builder.AddCylinder(Iron, Crane + FVector(0.f, 0.f, 50.f), 18.f, 14.f, 640.f, 10, false, true);
				const FVector JibTip = Crane + FVector(120.f, ShipSide * 520.f, 760.f);
				Builder.AddBeam(Iron, Crane + FVector(0.f, 0.f, 260.f), JibTip, 16.f);
				Builder.AddBeam(Iron, Crane + FVector(0.f, 0.f, 690.f), JibTip, 7.f);
				Builder.AddBeam(Rope, JibTip, JibTip - FVector(0.f, 0.f, 380.f), 2.5f);
				Builder.AddBlob(Iron, JibTip - FVector(0.f, 0.f, 390.f), FVector(14.f, 14.f, 22.f), 1, 0.f, 1.f);
				Builder.AddRoughBox(Planks, JibTip - FVector(0.f, 0.f, 470.f), FVector(60.f, 60.f, 55.f), 2.f);
			}
			UStaticMesh* CellRack = GetHarbourProp(TEXT("CellRack"));
			for (int32 Pile = 0; Pile < 3; ++Pile)
			{
				const FVector At(RimAlong + 280.f + Pile * 220.f, -ShipSide * (HW - 80.f), 0.f);
				if (Pile == 1 && CellRack)
				{
					// A rack of charged aether cells waiting to be loaded, against the rail.
					SpawnKitProp(*CellRack, FTransform(FRotator(0.f, ShipSide > 0.f ? 0.f : 180.f, 0.f), At + FVector(0.f, -ShipSide * 15.f, 0.f)) * Frame, TEXT("GaleportCells"));
					continue;
				}
				AddClutterPile(Builder, At, Builder.GetRandom().FRandRange(0.f, 360.f), Pile);
			}
			if (!GetHarbourProp(TEXT("MooringMast")))
			{
				// (The kit's mast is raised with the ships, facing the one moored here: BuildPierMasts.)
				const FVector Mast(L - 70.f, -ShipSide * (HW - 45.f), 0.f);
				Builder.AddCylinder(DarkPlanks, Mast, 16.f, 11.f, 950.f, 8, false, true);
				Builder.AddBlob(Aether, Mast + FVector(0.f, 0.f, 975.f), FVector(20.f), 1, 0.f, 1.f);
				Builder.AddCone(Iron, Mast + FVector(0.f, 0.f, 992.f), Mast + FVector(0.f, 0.f, 1030.f), 24.f, 8);
				Builder.AddBeam(Rope, Mast + FVector(0.f, 0.f, 940.f), Mast + FVector(-260.f, ShipSide * (2.f * HW + 300.f), 700.f), 2.f);
			}
			if (Deck.Name == TEXT("GrandPier"))
			{
				// The ferry gate at the pier's root, a shelter for those waiting, the ticket booth.
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					Builder.AddBox(Ashlar, FVector(RimAlong + 40.f, Side * (HW + 40.f), 230.f), FVector(55.f, 55.f, 230.f));
					Builder.AddCone(Copper, FVector(RimAlong + 40.f, Side * (HW + 40.f), 460.f), FVector(RimAlong + 40.f, Side * (HW + 40.f), 620.f), 70.f, 4);
				}
				TArray<FVector> Arch;
				for (int32 Step = 0; Step <= 12; ++Step)
				{
					const float A = PI * Step / 12;
					Arch.Add(FVector(RimAlong + 40.f, -FMath::Cos(A) * (HW + 40.f), 440.f + FMath::Sin(A) * 170.f));
				}
				Builder.AddTube(Iron, Arch, Same(Arch.Num(), 9.f), 6, false);
				Builder.AddBox(Brass, FVector(RimAlong + 40.f, 0.f, 560.f), FVector(4.f, 120.f, 30.f));
				const float Shelter = L * 0.42f;
				for (int32 Post = 0; Post < 4; ++Post)
				{
					Builder.AddBeam(Iron, FVector(Shelter + (Post / 2 ? 260.f : -260.f), (Post % 2 ? 1.f : -1.f) * 110.f, 0.f), FVector(Shelter + (Post / 2 ? 260.f : -260.f), (Post % 2 ? 1.f : -1.f) * 110.f, 300.f), 10.f);
				}
				Builder.AddGableRoof(Copper, Ashlar, FVector(Shelter, 0.f, 300.f), 600.f, 300.f, 110.f, 20.f, 8.f);
				Builder.AddBox(DarkPlanks, FVector(Shelter, 0.f, 45.f), FVector(220.f, 26.f, 4.f));
				const FVector Booth(L - 520.f, HW - 120.f, 0.f);
				Builder.AddBox(Planks, Booth + FVector(0.f, 0.f, 130.f), FVector(90.f, 80.f, 130.f));
				Builder.AddGableRoof(Copper, Planks, Booth + FVector(0.f, 0.f, 260.f), 210.f, 190.f, 70.f, 12.f, 6.f);
				Builder.AddBox(DimGlow, Booth + FVector(-91.f, 0.f, 150.f), FVector(2.f, 40.f, 30.f));
			}
		}
		Spawn(Builder, TEXT("GaleportDeck"));
	}
}

void FShadowGodsSliceArt::BuildGaleportRounds()
{
	const FPlan& Plan = GetPlan();
	for (const FRound& Round : Plan.Rounds)
	{
		FShadowGodsMeshBuilder Builder(3800 + static_cast<int32>(Round.Center.X));
		const FVector Base = ToWorld(Round.Center);
		const FVector Out = FVector(Polar(AngleOf(-Round.Center), 1.f).GetRotated(GaleportFrontYaw), 0.f);
		if (Round.Name == TEXT("Monument"))
		{
			// The Wind Monument: stepped plinth, pedestal, column, a brass armillary round an aether core,
			// and above it all the city's vane - a little brass airship.
			for (int32 Step = 0; Step < 3; ++Step)
			{
				Builder.AddCylinder(Granite, Base + FVector(0.f, 0.f, Step * 26.f), 440.f - Step * 60.f, 440.f - Step * 60.f, 26.f, 32, false, true);
			}
			Builder.AddCylinder(Ashlar, Base + FVector(0.f, 0.f, 78.f), 210.f, 200.f, 250.f, 24, false, false);
			Builder.AddCylinder(Granite, Base + FVector(0.f, 0.f, 328.f), 235.f, 235.f, 24.f, 24, true, true);
			for (int32 Plaque = 0; Plaque < 4; ++Plaque)
			{
				const FVector Face = FRotator(0.f, 45.f + 90.f * Plaque, 0.f).Vector();
				Builder.AddBox(Brass, Base + Face * 204.f + FVector(0.f, 0.f, 200.f), Face.GetAbs() * 3.f + Across(Face).GetAbs() * 70.f + FVector(0.f, 0.f, 50.f));
			}
			Builder.AddCylinder(Ashlar, Base + FVector(0.f, 0.f, 352.f), 85.f, 70.f, 620.f, 16, false, false, 0.f, 4);
			for (float Z : { 420.f, 700.f, 960.f })
			{
				Builder.AddCylinder(Brass, Base + FVector(0.f, 0.f, Z), 90.f - (Z - 400.f) * 0.025f, 88.f - (Z - 400.f) * 0.025f, 12.f, 16, true, true);
			}
			Builder.AddCylinder(Granite, Base + FVector(0.f, 0.f, 972.f), 115.f, 115.f, 30.f, 16, true, true);
			const FVector Sphere = Base + FVector(0.f, 0.f, 1150.f);
			Builder.AddBlob(Aether, Sphere, FVector(42.f), 2, 0.f, 1.f);
			for (int32 Hoop = 0; Hoop < 4; ++Hoop)
			{
				TArray<FVector> Points;
				const FRotator Tilt(Hoop == 0 ? 0.f : 90.f, Hoop * 60.f, Hoop == 3 ? 23.f : 0.f);
				for (int32 Step = 0; Step <= 24; ++Step)
				{
					const float A = 2.f * PI * Step / 24;
					Points.Add(Sphere + Tilt.RotateVector(FVector(FMath::Cos(A) * 150.f, FMath::Sin(A) * 150.f, 0.f)));
				}
				Builder.AddTube(Brass, Points, Same(Points.Num(), 5.f), 5, false);
			}
			Builder.AddBeam(Iron, Sphere - FVector(0.f, 0.f, 150.f), Sphere + FVector(0.f, 0.f, 330.f), 7.f);
			const FVector Vane = Sphere + FVector(0.f, 0.f, 360.f);
			Builder.AddBlob(Brass, Vane, FVector(90.f, 26.f, 26.f), 2, 0.f, 1.f);
			Builder.AddBox(Brass, Vane - FVector(0.f, 0.f, 40.f), FVector(40.f, 12.f, 12.f));
			Builder.AddBeam(Brass, Vane + FVector(-130.f, 0.f, 0.f), Vane + FVector(150.f, 0.f, 0.f), 5.f);
			for (int32 Lamp = 0; Lamp < 4; ++Lamp)
			{
				AddAetherLamp(Builder, Base + FRotator(0.f, 90.f * Lamp, 0.f).Vector() * 540.f, 380.f, Lamp % 2 == 0);
			}
		}
		else if (Round.Name == TEXT("Lighthouse"))
		{
			// A tapering tower of pale stone banded in red, a gallery, the lantern room, a copper cap.
			const float Tower = 3000.f;
			Builder.AddCylinder(Granite, Base - FVector(0.f, 0.f, 300.f), Round.Radius + 80.f, Round.Radius + 70.f, 420.f, 24, false, true, 8.f);
			Builder.AddCylinder(Ashlar, Base + FVector(0.f, 0.f, 120.f), Round.Radius, Round.Radius * 0.74f, Tower, 24, false, false, 0.f, 10);
			for (float Z : { 900.f, 1900.f, 2700.f })
			{
				const float R = FMath::Lerp(Round.Radius, Round.Radius * 0.74f, Z / Tower) + 3.f;
				Builder.AddCylinder(Brick, Base + FVector(0.f, 0.f, 120.f + Z), R, R - 6.f, 220.f, 24, false, false);
			}
			for (int32 Window = 0; Window < 9; ++Window)
			{
				const float Z = 400.f + Window * 300.f;
				const FVector Face = FRotator(0.f, 70.f * Window + 20.f, 0.f).Vector();
				const float R = FMath::Lerp(Round.Radius, Round.Radius * 0.74f, Z / Tower);
				AddWindow(Builder, Base + Face * (R + 1.f) + FVector(0.f, 0.f, 120.f + Z), Across(Face), Face, 22.f, 40.f, Window % 3 == 0, Granite, false);
			}
			// The door toward the city, and beside it the valve that feeds the lens.
			const FVector Door = Base + Out * (Round.Radius - 6.f);
			Builder.AddBox(DarkPlanks, Door + FVector(0.f, 0.f, 125.f), Out.GetAbs() * 8.f + Across(Out).GetAbs() * 60.f + FVector(0.f, 0.f, 125.f));
			ShadowGodsCastleArt::AddArchedPanel(Builder, Granite, Door + Out * 6.f, Across(Out), 150.f, 300.f, 8.f, 0.5f);
			const FVector Valve = Base + Out * (Round.Radius + 30.f) + Across(Out) * 120.f + FVector(0.f, 0.f, 120.f);
			Builder.AddTube(Brass, { Valve - FVector(0.f, 0.f, 120.f), Valve + FVector(0.f, 0.f, 200.f), Valve + FVector(0.f, 0.f, 200.f) - Out * 30.f }, Same(3, 7.f), 6, false);
			TArray<FVector> Wheel;
			for (int32 Step = 0; Step <= 16; ++Step)
			{
				const float A = 2.f * PI * Step / 16;
				Wheel.Add(Valve + Out * 14.f + Across(Out) * FMath::Cos(A) * 30.f + FVector(0.f, 0.f, FMath::Sin(A) * 30.f));
			}
			Builder.AddTube(Brass, Wheel, Same(Wheel.Num(), 4.f), 5, false);
			Builder.AddBeam(Brass, Valve + Out * 14.f - Across(Out) * 30.f, Valve + Out * 14.f + Across(Out) * 30.f, 3.f);
			Builder.AddBeam(Brass, Valve + Out * 14.f - FVector(0.f, 0.f, 30.f), Valve + Out * 14.f + FVector(0.f, 0.f, 30.f), 3.f);
			const float Top = 120.f + Tower;
			const float TopR = Round.Radius * 0.74f;
			Builder.AddCylinder(Granite, Base + FVector(0.f, 0.f, Top), TopR + 90.f, TopR + 90.f, 30.f, 24, true, true);
			for (int32 Post = 0; Post < 24; ++Post)
			{
				const FVector Face = FRotator(0.f, 15.f * Post, 0.f).Vector();
				Builder.AddBeam(Iron, Base + Face * (TopR + 80.f) + FVector(0.f, 0.f, Top + 30.f), Base + Face * (TopR + 80.f) + FVector(0.f, 0.f, Top + 140.f), 5.f);
			}
			Builder.AddTube(Iron, Ring(Base + FVector(0.f, 0.f, Top + 140.f), TopR + 80.f, TopR + 80.f, 24), Same(25, 5.f), 5, false);
			const float Lantern = Top + 30.f;
			Builder.AddCylinder(Iron, Base + FVector(0.f, 0.f, Lantern), TopR * 0.8f, TopR * 0.8f, 40.f, 12, false, true);
			for (int32 Bar = 0; Bar < 12; ++Bar)
			{
				const FVector Face = FRotator(0.f, 30.f * Bar, 0.f).Vector();
				Builder.AddBeam(Brass, Base + Face * TopR * 0.66f + FVector(0.f, 0.f, Lantern + 40.f), Base + Face * TopR * 0.66f + FVector(0.f, 0.f, Lantern + 420.f), 8.f);
			}
			Builder.AddCone(Copper, Base + FVector(0.f, 0.f, Lantern + 420.f), Base + FVector(0.f, 0.f, Lantern + 720.f), TopR * 0.85f, 12);
			Builder.AddCone(Brass, Base + FVector(0.f, 0.f, Lantern + 720.f), Base + FVector(0.f, 0.f, Lantern + 860.f), 12.f, 6);

			// The lantern's glass: dark while the lens is fouled; lit (lens, light and sweeping beams)
			// once the beacon quest relights it (Event_GaleportBeaconLit).
			FShadowGodsMeshBuilder Dark(3850);
			Dark.AddCylinder(Unlit, Base + FVector(0.f, 0.f, Lantern + 40.f), TopR * 0.64f, TopR * 0.64f, 380.f, 12, false, true);
			AActor* DarkGlass = Spawn(Dark, TEXT("BeaconDark"), true);
			FShadowGodsMeshBuilder Lit(3851);
			Lit.AddCylinder(Aether, FVector(0.f, 0.f, -190.f), TopR * 0.64f, TopR * 0.64f, 380.f, 12, false, true);
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Lit.AddBlob(Aether, FVector(Side * TopR * 0.5f, 0.f, 0.f), FVector(60.f, 110.f, 110.f), 2, 0.f, 1.f);
			}
			if (AActor* Beacon = Spawn(Lit, TEXT("BeaconLit"), true, false))
			{
				Beacon->SetActorLocation(Base + FVector(0.f, 0.f, Lantern + 230.f));
				URotatingMovementComponent* Sweep = NewObject<URotatingMovementComponent>(Beacon);
				Sweep->RotationRate = FRotator(0.f, 24.f, 0.f);
				Sweep->RegisterComponent();
				UShadowGodsWorldEventToggleComponent* Toggle = NewObject<UShadowGodsWorldEventToggleComponent>(Beacon);
				Toggle->EventTag = FGameplayTag::RequestGameplayTag(TEXT("Event_GaleportBeaconLit"), false);
				Toggle->Shown.Add(Beacon->GetRootComponent());
				if (DarkGlass)
				{
					Toggle->Hidden.Add(DarkGlass->GetRootComponent());
				}
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					USpotLightComponent* Spot = NewObject<USpotLightComponent>(Beacon);
					Spot->SetupAttachment(Beacon->GetRootComponent());
					Spot->SetRelativeRotation(FRotator(-5.f, Side < 0 ? 180.f : 0.f, 0.f));
					Spot->SetMobility(EComponentMobility::Movable);
					Spot->SetLightColor(FLinearColor(0.45f, 1.f, 0.92f));
					Spot->SetIntensity(400000.f);
					Spot->SetAttenuationRadius(45000.f);
					Spot->SetInnerConeAngle(1.5f);
					Spot->SetOuterConeAngle(4.5f);
					Spot->SetVolumetricScatteringIntensity(8.f);
					Spot->SetCastShadows(false);
					Spot->RegisterComponent();
				}
				UPointLightComponent* Glow = NewObject<UPointLightComponent>(Beacon);
				Glow->SetupAttachment(Beacon->GetRootComponent());
				Glow->SetMobility(EComponentMobility::Movable);
				Glow->SetLightColor(FLinearColor(0.4f, 1.f, 0.9f));
				Glow->SetIntensity(30000.f);
				Glow->SetAttenuationRadius(5000.f);
				Glow->SetCastShadows(false);
				Glow->RegisterComponent();
				Toggle->RegisterComponent();
			}
		}
		else if (Round.Name == TEXT("Shrine"))
		{
			// The Wind Shrine: a round temple of eight columns under a copper dome; inside, the wind
			// stone hung with brass chimes and strung with prayer flags to the columns.
			Builder.AddCylinder(Granite, Base - FVector(0.f, 0.f, 20.f), Round.Radius + 120.f, Round.Radius + 120.f, 40.f, 32, false, true);
			Builder.AddCylinder(Ashlar, Base + FVector(0.f, 0.f, 20.f), Round.Radius + 60.f, Round.Radius + 60.f, 40.f, 32, false, true);
			const float ColumnRing = Round.Radius - 40.f;
			for (int32 Column = 0; Column < 8; ++Column)
			{
				const FVector Foot = Base + FRotator(0.f, 22.5f + 45.f * Column, 0.f).Vector() * ColumnRing + FVector(0.f, 0.f, 60.f);
				Builder.AddBox(Granite, Foot + FVector(0.f, 0.f, 12.f), FVector(34.f, 34.f, 12.f));
				Builder.AddCylinder(Ashlar, Foot + FVector(0.f, 0.f, 24.f), 27.f, 23.f, 440.f, 12, false, false, 0.f, 2);
				Builder.AddBox(Granite, Foot + FVector(0.f, 0.f, 474.f), FVector(36.f, 36.f, 10.f));
			}
			Builder.AddCylinder(Ashlar, Base + FVector(0.f, 0.f, 544.f), Round.Radius + 10.f, Round.Radius + 10.f, 70.f, 32, true, true);
			Builder.AddBlob(Copper, Base + FVector(0.f, 0.f, 614.f), FVector(Round.Radius + 10.f, Round.Radius + 10.f, 300.f), 3, 0.f, 1.f, 0.f, true);
			Builder.AddCone(Brass, Base + FVector(0.f, 0.f, 900.f), Base + FVector(0.f, 0.f, 1050.f), 14.f, 6);
			const FVector Stone = Base + FVector(0.f, 0.f, 60.f);
			Builder.AddBlob(Rock, Stone + FVector(0.f, 0.f, 150.f), FVector(80.f, 70.f, 170.f), 2, 0.2f, 2.f, -0.9f);
			Builder.AddBlob(TEXT("Glow_Shrine"), Stone + FVector(0.f, 0.f, 330.f), FVector(22.f), 1, 0.f, 1.f);
			for (int32 Chime = 0; Chime < 7; ++Chime)
			{
				const FVector Hang = Stone + FRotator(0.f, Chime * 51.f, 0.f).Vector() * 150.f + FVector(0.f, 0.f, 470.f);
				Builder.AddBeam(Rope, Hang, Hang - FVector(0.f, 0.f, 60.f), 1.f);
				Builder.AddCylinder(Brass, Hang - FVector(0.f, 0.f, 60.f + 40.f + Chime * 6.f), 3.f, 3.f, 40.f + Chime * 6.f, 6, true, true);
			}
			const FName Colours[] = { Navy, Crimson, Canvas, Ochre, FName(TEXT("Cloth_Rough:Teal")) };
			for (int32 String = 0; String < 8; ++String)
			{
				const FVector To = Base + FRotator(0.f, 22.5f + 45.f * String, 0.f).Vector() * ColumnRing + FVector(0.f, 0.f, 460.f);
				const FVector From = Stone + FVector(0.f, 0.f, 330.f);
				Builder.AddBeam(Rope, From, To, 1.2f);
				for (int32 Flag = 1; Flag < 5; ++Flag)
				{
					const FVector Spot = FMath::Lerp(From, To, Flag / 5.f) - FVector(0.f, 0.f, 4.f + 12.f * FMath::Sin(PI * Flag / 5.f));
					Builder.AddBox(Colours[(String + Flag) % 5], Spot - FVector(0.f, 0.f, 16.f), FVector(10.f, 10.f, 15.f) * FVector(0.2f, 1.f, 1.f));
				}
			}
			SpawnLight(Stone + FVector(0.f, 0.f, 320.f), FLinearColor(1.f, 0.85f, 0.55f), 1800.f, 900.f, false);
		}
		else if (Round.Name == TEXT("Vat"))
		{
			// One of the Aether Works' copper stills: domed, banded, a gauge and a glowing sight-glass.
			Builder.AddCylinder(Granite, Base, Round.Radius + 15.f, Round.Radius + 15.f, 40.f, 16, false, true);
			Builder.AddCylinder(CopperMetal, Base + FVector(0.f, 0.f, 40.f), Round.Radius, Round.Radius - 8.f, Round.Height - 100.f, 18, false, false, 0.f, 3);
			Builder.AddBlob(CopperMetal, Base + FVector(0.f, 0.f, Round.Height - 60.f), FVector(Round.Radius - 6.f, Round.Radius - 6.f, 110.f), 2, 0.f, 1.f, 0.f, true);
			for (float Z : { 120.f, 260.f, 400.f })
			{
				Builder.AddCylinder(Brass, Base + FVector(0.f, 0.f, Z), Round.Radius + 4.f, Round.Radius + 4.f, 10.f, 18, true, true);
			}
			Builder.AddBox(Aether, Base + Out * (Round.Radius + 2.f) + FVector(0.f, 0.f, 200.f), Out.GetAbs() * 4.f + Across(Out).GetAbs() * 16.f + FVector(0.f, 0.f, 70.f));
			Builder.AddTube(Brass, { Base + FVector(0.f, 0.f, Round.Height + 40.f), Base + FVector(0.f, 0.f, Round.Height + 140.f), Base - Out * 500.f + FVector(0.f, 0.f, Round.Height + 160.f) }, Same(3, 9.f), 6, false);
		}
		Spawn(Builder, TEXT("GaleportRound"));
	}

	// The crag stair: steps up the ramp between low walls, the ledge's rock, moss on it.
	{
		FShadowGodsMeshBuilder Builder(3900);
		const FVector Foot = ToWorld(Plan.StairFoot);
		const FVector Head = ToWorld(Plan.StairHead);
		const FVector Along = (Head - Foot).GetSafeNormal2D();
		const FVector Side = Across(Along);
		const int32 Steps = 14;
		const float Run = FVector::Dist2D(Foot, Head);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			const FVector Center = Foot + Along * (Run * (Step + 0.5f) / Steps) + FVector(0.f, 0.f, LedgeHeight * (Step + 1.f) / Steps - 18.f);
			Builder.AddOrientedBox(Granite, Center, Along.Rotation(), FVector(Run * 0.5f / Steps + 2.f, Plan.StairHalfWidth, 18.f));
		}
		for (int32 Wall = -1; Wall <= 1; Wall += 2)
		{
			Builder.AddBeam(Ashlar, Foot + Side * Wall * (Plan.StairHalfWidth + 18.f) + FVector(0.f, 0.f, 50.f), Head + Side * Wall * (Plan.StairHalfWidth + 18.f) + FVector(0.f, 0.f, LedgeHeight + 50.f), 34.f, 100.f);
		}
		const FVector Ledge = ToWorld(Plan.LedgeCenter);
		Builder.AddBlob(TEXT("Stone_Rock:Ash"), Ledge + FVector(0.f, 0.f, -120.f), FVector(Plan.LedgeHalfSize * 1.45f, Plan.LedgeHalfSize * 1.45f, LedgeHeight + 160.f), 2, 0.22f, 1.6f, -0.4f);
		Builder.AddOrientedBox(Granite, Ledge + FVector(0.f, 0.f, LedgeHeight - 14.f), Along.Rotation(), FVector(Plan.LedgeHalfSize, Plan.LedgeHalfSize, 14.f), 2.f);
		FRandomStream& Random = Builder.GetRandom();
		for (int32 Tuft = 0; Tuft < 14; ++Tuft)
		{
			const FVector Spot = Ledge + FVector(Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f), 0.f) * Plan.LedgeHalfSize * 1.2f;
			Builder.AddBlob(Moss, Spot + FVector(0.f, 0.f, LedgeHeight + 4.f), FVector(Random.FRandRange(30.f, 70.f), Random.FRandRange(30.f, 70.f), 14.f), 1, 0.4f, 3.f, -0.2f);
		}
		Builder.AddRoughBox(Rock, Ledge + FVector(Plan.LedgeHalfSize * 0.5f, 0.f, LedgeHeight + 50.f), FVector(40.f, 40.f, 50.f), 6.f);
		Builder.AddRoughBox(Rock, Ledge + FVector(Plan.LedgeHalfSize * 0.5f, 0.f, LedgeHeight + 125.f), FVector(28.f, 28.f, 25.f), 6.f);
		Spawn(Builder, TEXT("GaleportCragStair"));
	}
}

// --- the harbour's ships, and the players' -------------------------------------------------------

FShadowGodsSliceArt::FAirship FShadowGodsSliceArt::GetShipDesign(FName Name)
{
	FAirship Ferry;
	Ferry.Length = 2400.f;
	Ferry.Beam = 520.f;
	Ferry.EnvelopeLength = 2700.f;
	Ferry.EnvelopeRadius = 420.f;
	Ferry.Envelope = Canvas;
	Ferry.Bands = Navy;
	Ferry.Seed = 1;
	Ferry.Kit = TEXT("Kittiwake");
	FAirship Merchant;
	Merchant.Length = 3000.f;
	Merchant.Beam = 680.f;
	Merchant.Depth = 300.f;
	Merchant.EnvelopeLength = 3300.f;
	Merchant.EnvelopeRadius = 520.f;
	Merchant.EnvelopeHeight = 1050.f;
	Merchant.Hull = Planks;
	Merchant.Envelope = Ochre;
	Merchant.Bands = DarkPlanks;
	Merchant.Seed = 2;
	Merchant.Kit = TEXT("Cormorant");
	if (Name == TEXT("Ferry"))
	{
		return Ferry;
	}
	if (Name == TEXT("Merchant"))
	{
		return Merchant;
	}
	if (Name == TEXT("Hauler"))
	{
		FAirship Hauler;
		Hauler.Length = 3200.f;
		Hauler.Beam = 760.f;
		Hauler.Depth = 320.f;
		Hauler.EnvelopeLength = 3200.f;
		Hauler.EnvelopeRadius = 400.f;
		Hauler.EnvelopeHeight = 1000.f;
		Hauler.Envelopes = 2;
		Hauler.Envelope = Canvas;
		Hauler.Bands = Crimson;
		Hauler.Seed = 3;
		Hauler.Kit = TEXT("Albatross");
		return Hauler;
	}
	if (Name == TEXT("Gannet") || Name == TEXT("Patrol"))
	{
		FAirship Gannet;
		Gannet.Length = 2900.f;
		Gannet.Beam = 560.f;
		Gannet.Depth = 280.f;
		Gannet.EnvelopeLength = 3200.f;
		Gannet.EnvelopeRadius = 460.f;
		Gannet.Hull = TEXT("Wood_Planks:Dark");
		Gannet.Envelope = TEXT("Cloth_Rough:Dark");
		Gannet.Bands = Crimson;
		Gannet.Cells = TEXT("Glow_Ember");
		Gannet.bFigurehead = true;
		Gannet.bGuns = true;
		Gannet.Seed = 4;
		Gannet.Kit = TEXT("Skua_Pirate");
		if (Name == TEXT("Gannet"))
		{
			return Gannet;
		}
		// The Guild's own frigate, of which the pirates' Gannet is a refit.
		FAirship Patrol = Gannet;
		Patrol.Hull = DarkPlanks;
		Patrol.Envelope = Navy;
		Patrol.Bands = Brass;
		Patrol.Cells = Aether;
		Patrol.bFigurehead = false;
		Patrol.Seed = 5;
		Patrol.Kit = TEXT("Skua");
		return Patrol;
	}
	if (Name == TEXT("Courier"))
	{
		FAirship Courier = Ferry;
		Courier.Length = 1700.f;
		Courier.Beam = 380.f;
		Courier.Depth = 180.f;
		Courier.EnvelopeLength = 2000.f;
		Courier.EnvelopeRadius = 300.f;
		Courier.EnvelopeHeight = 650.f;
		Courier.Bands = TEXT("Cloth_Rough:Teal");
		Courier.Seed = 6;
		Courier.Kit = TEXT("Tern");
		return Courier;
	}
	if (Name == TEXT("Trader"))
	{
		FAirship Trader = Merchant;
		Trader.Envelope = Canvas;
		Trader.Bands = Crimson;
		Trader.Seed = 7;
		Trader.Kit = TEXT("Cormorant_TraderCrimson");
		return Trader;
	}
	return Ferry;
}

float FShadowGodsSliceArt::GetLengthOverall(const FAirship& Ship)
{
	// Bowsprit or envelope's nose forward; rudder or envelope's tail aft (AddAirship's proportions).
	const float HalfLength = Ship.Length * 0.5f;
	const float Envelope = Ship.Length * 0.04f;
	const float Fore = FMath::Max(HalfLength + 320.f, Envelope + Ship.EnvelopeLength * 0.5f + 15.f);
	const float Aft = FMath::Min(-HalfLength - 120.f, Envelope - Ship.EnvelopeLength * 0.5f);
	return Fore - Aft;
}

void FShadowGodsSliceArt::AddVesselFallback(FShadowGodsMeshBuilder& Builder, const FShadowGodsVesselInfo& Vessel)
{
	FAirship Ship = GetShipDesign(Vessel.FallbackDesign ? FName(Vessel.FallbackDesign) : FName(TEXT("Ferry")));
	Ship.Hull = Vessel.FallbackHull ? FName(Vessel.FallbackHull) : Ship.Hull;
	Ship.Envelope = Vessel.FallbackEnvelope ? FName(Vessel.FallbackEnvelope) : Ship.Envelope;
	Ship.Bands = Vessel.FallbackBands ? FName(Vessel.FallbackBands) : Ship.Bands;
	Ship.Seed = 4300 + static_cast<int32>(FCrc::StrCrc32(*Vessel.ItemID.ToString()) % 100);
	// Scaled whole, fittings and all, to her class's length overall.
	const float Scale = Vessel.LengthMeters * 100.f / FMath::Max(GetLengthOverall(Ship), 1.f);
	const FTransform Saved = Builder.GetTransform();
	Builder.SetTransform(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(Scale)) * Saved);
	AddAirship(Builder, Ship);
	Builder.SetTransform(Saved);
}

namespace ShadowGodsGaleportArt
{
	/** Where a player's berth starts along its pier (ShadowGodsGaleport's plan): 3 m clear of the cliff's edge. */
	constexpr float BerthStart = GaleportRimInset + 120.f + 300.f;

	/**
	 * The harbour's own ships at the piers: the deck, its side, her design; her procedural design's
	 * middle this far from the pier's end; her kit ship as a player's ship would lie in a berth there
	 * (stern this far along the deck, or bow at its end; side this far off the deck's edge).
	 */
	struct FMooring
	{
		const TCHAR* Deck;
		float Side;
		float AlongFromTip;
		const TCHAR* Design;
		float KitSternAlong;
		float KitClearance;
	};
	const FMooring Moorings[] = {
		{ TEXT("GrandPier"), -1.f, 1300.f, TEXT("Ferry"), BerthStart, 70.f },
		// Exactly where the East Pier's second berth lies (a player's ship there takes her place).
		{ TEXT("EastPier"), 1.f, 1500.f, TEXT("Merchant"), 1500.f, 600.f },
		{ TEXT("WestPier"), -1.f, 1550.f, TEXT("Hauler"), BerthStart, 70.f },
		// Her stern quarters' screws a little further out, clear of the slipway.
		{ TEXT("SouthPier"), 1.f, 1450.f, TEXT("Gannet"), 1000.f, 70.f },
	};

	const FMooring* FindMooring(FName Deck, float Side)
	{
		for (const FMooring& Mooring : Moorings)
		{
			if (Deck == Mooring.Deck && Side == Mooring.Side)
			{
				return &Mooring;
			}
		}
		return nullptr;
	}

	/** Alongside, deck a little below the pier's. */
	FTransform GetMooringFrame(const FDeck& Deck, const FMooring& Mooring, float Beam, int32 Envelopes)
	{
		const float Along = Deck.Length() - Mooring.AlongFromTip;
		const float Lateral = Mooring.Side * (Deck.HalfWidth + Beam * 0.5f * (Envelopes == 2 ? 1.3f : 1.1f) + 160.f);
		return FTransform(FRotator(0.f, ToWorldYaw(Deck.Angle), 0.f), ToWorld(Deck.At(Along, Lateral), -60.f));
	}

	/** A kit ship, by her mesh's box: fitted as into a player's berth (PlaceInBerth), deck 60 cm below the pier's. */
	FTransform GetKitMooringFrame(const FDeck& Deck, const FMooring& Mooring, const FBox& Bounds)
	{
		FBerth Berth;
		Berth.Deck = Deck.Name;
		Berth.Side = Mooring.Side;
		Berth.AlongStart = Mooring.KitSternAlong;
		Berth.AlongEnd = Berth.AlongStart + BerthLength;
		Berth.LateralNear = Deck.HalfWidth + Mooring.KitClearance;
		Berth.LateralFar = Berth.LateralNear + BerthWidth;
		Berth.BowAlong = Deck.Length() - 70.f;
		return PlaceInBerth(Berth, Bounds) * GetDeckFrame(Deck);
	}

	FString MooringKey(const TCHAR* Deck, float Side)
	{
		return FString::Printf(TEXT("%s%+.0f"), Deck, Side);
	}

	/** A kit ship's socket in her mesh's space, if she has it. */
	bool FindKitSocket(const UStaticMesh& Mesh, FName Name, FVector& OutLocation)
	{
		const UStaticMeshSocket* Socket = Mesh.FindSocket(Name);
		if (Socket)
		{
			OutLocation = Socket->RelativeLocation;
		}
		return Socket != nullptr;
	}

	/** A bridle: three lines from Cone spreading to the envelope's nose cone (her bridle socket). */
	void AddBridle(FShadowGodsMeshBuilder& Builder, const FVector& Cone, const FVector& Nose, const FVector& Across)
	{
		for (const FVector& Spread : { Across * 45.f, -Across * 45.f, FVector(0.f, 0.f, -45.f) })
		{
			Builder.AddBeam(Rope, Cone, Nose + Spread, 2.f);
		}
	}
}

TArray<FShadowGodsSliceArt::FMooredShip> FShadowGodsSliceArt::GetMooredShips()
{
	return GetMooredShips([](const FString&) -> UStaticMesh* { return nullptr; });
}

TArray<FShadowGodsSliceArt::FMooredShip> FShadowGodsSliceArt::GetMooredShips(TFunctionRef<UStaticMesh*(const FString& ObjectPath)> LoadKit)
{
	TArray<FMooredShip> Ships;
	for (const FMooring& Mooring : Moorings)
	{
		const FDeck* Deck = GetPlan().FindDeck(Mooring.Deck);
		if (!Deck)
		{
			continue;
		}
		const FAirship Ship = GetShipDesign(Mooring.Design);
		FMooredShip& Moored = Ships.Add_GetRef({ Mooring.Deck, Mooring.Side, Mooring.Design });
		if (const UStaticMesh* Kit = Ship.Kit ? LoadKit(UShadowGodsAirshipComponent::GetKitPath(Ship.Kit)) : nullptr)
		{
			Moored.Kit = Ship.Kit;
			Moored.Bounds = Kit->GetBoundingBox();
			Moored.Frame = GetKitMooringFrame(*Deck, Mooring, Moored.Bounds);
			continue;
		}
		FShadowGodsMeshBuilder Builder;
		AddAirship(Builder, Ship);
		Moored.Bounds = Builder.GetBounds();
		Moored.Frame = GetMooringFrame(*Deck, Mooring, Ship.Beam, Ship.Envelopes);
	}
	return Ships;
}

void FShadowGodsSliceArt::BuildPierMasts(const TArray<FMooredShip>& Ships)
{
	// At each pier's end, on the side across from her ship (the players' berths' side), the cone
	// turned across the pier towards the ship moored on the other.
	UStaticMesh* Mast = GetHarbourProp(TEXT("MooringMast"));
	if (!Mast)
	{
		return;
	}
	FVector Cone(177.f, 0.f, 1313.5f);
	FindKitSocket(*Mast, TEXT("cone"), Cone);
	for (const FMooredShip& Ship : Ships)
	{
		const FDeck* Deck = GetPlan().FindDeck(Ship.Deck);
		if (!Deck)
		{
			continue;
		}
		const FTransform Frame = FTransform(FRotator(0.f, Ship.Side * 90.f, 0.f), FVector(Deck->Length() - 110.f, -Ship.Side * (Deck->HalfWidth - 100.f), 0.f)) * GetDeckFrame(*Deck);
		SpawnKitProp(*Mast, Frame, TEXT("GaleportMast"));
		MastCones.Add(Ship.Deck, Frame.TransformPosition(Cone));
	}
}

void FShadowGodsSliceArt::BuildAirships()
{
	const FPlan& Plan = GetPlan();
	// Ships moored alongside the piers, deck a little below the pier's: the kit's ships when the art
	// plugin has them (screws idling, nose bridled to the pier's mast), else the procedural designs.
	const TArray<FMooredShip> Ships = GetMooredShips([this](const FString& Path) { return Art.GetStaticMesh(Path); });
	BuildPierMasts(Ships);
	TMap<FString, AActor*> Moored;
	for (const FMooredShip& Ship : Ships)
	{
		const FDeck* Deck = Plan.FindDeck(Ship.Deck);
		const FMooring* Mooring = FindMooring(Ship.Deck, Ship.Side);
		if (!Deck || !Mooring)
		{
			continue;
		}
		const FAirship Design = GetShipDesign(Ship.Design);
		const FTransform& Frame = Ship.Frame;
		const FVector Across = Frame.GetUnitAxis(EAxis::Y);
		UStaticMesh* Kit = Ship.Kit.IsEmpty() ? nullptr : Art.GetStaticMesh(UShadowGodsAirshipComponent::GetKitPath(Ship.Kit));
		FShadowGodsMeshBuilder Builder(4000 + Design.Seed);
		if (Kit)
		{
			// Bow and stern lines from the pier's bollards to her near rail (into the hull's side).
			FVector Gangway(0.f, -Ship.Side * 300.f, 60.f);
			FindKitSocket(*Kit, Ship.Side < 0.f ? TEXT("gangway_R") : TEXT("gangway_L"), Gangway);
			const float Reach = static_cast<float>(Ship.Bounds.GetSize().X) * 0.22f;
			const float Middle = static_cast<float>(GetDeckFrame(*Deck).InverseTransformPosition(Frame.GetLocation()).X);
			for (float End : { -1.f, 1.f })
			{
				const float Along = FMath::Clamp(Middle + End * Reach, BerthStart, Deck->Length() - 100.f);
				const FVector Bollard = ToWorld(Deck->At(Along, Ship.Side * (Deck->HalfWidth - 34.f)), 50.f);
				Builder.AddBeam(Rope, Bollard, Frame.TransformPosition(FVector(End * Reach, Gangway.Y * 0.5f, Gangway.Z + 40.f)), 3.f);
			}
			if (FName(Mooring->Deck) == TEXT("GrandPier"))
			{
				// The ferry's gangway: a plank with rope rails from the pier's edge to her brow.
				const FVector To = Frame.TransformPosition(Gangway) + FVector(0.f, 0.f, 4.f);
				const float Along = static_cast<float>(GetDeckFrame(*Deck).InverseTransformPosition(To).X);
				const FVector From = ToWorld(Deck->At(Along, Ship.Side * (Deck->HalfWidth - 20.f)), 4.f);
				const FVector SideStep = Frame.GetUnitAxis(EAxis::X) * 50.f;
				Builder.AddBeam(Planks, From, To, 100.f, 8.f);
				for (int32 Rail = -1; Rail <= 1; Rail += 2)
				{
					Builder.AddBeam(Rope, From + SideStep * Rail + FVector(0.f, 0.f, 95.f), To + SideStep * Rail + FVector(0.f, 0.f, 95.f), 2.5f);
					Builder.AddBeam(Iron, From + SideStep * Rail, From + SideStep * Rail + FVector(0.f, 0.f, 100.f), 3.f);
					Builder.AddBeam(Iron, To + SideStep * Rail, To + SideStep * Rail + FVector(0.f, 0.f, 100.f), 3.f);
				}
			}
			// Her envelope's nose (each of an Albatross's two) bridled to the pier's mast.
			if (const FVector* Cone = MastCones.Find(Ship.Deck))
			{
				for (const TCHAR* Socket : { TEXT("bridle"), TEXT("bridle_0"), TEXT("bridle_1") })
				{
					FVector Nose;
					if (FindKitSocket(*Kit, Socket, Nose))
					{
						AddBridle(Builder, *Cone, Frame.TransformPosition(Nose), Across);
					}
				}
			}
		}
		else
		{
			const float Along = Deck->Length() - Mooring->AlongFromTip;
			Builder.SetTransform(Frame);
			AddAirship(Builder, Design);
			// Mooring lines from the pier's edge to bow and stern; the ferry's gangway.
			Builder.ResetTransform();
			for (float End : { -0.35f, 0.35f })
			{
				const FVector Bollard = ToWorld(Deck->At(Along + End * Design.Length, Mooring->Side * (Deck->HalfWidth - 34.f)), 50.f);
				const FVector Hull = Frame.TransformPosition(FVector(End * Design.Length, -Mooring->Side * Design.Beam * 0.4f, 60.f));
				Builder.AddBeam(Rope, Bollard, Hull, 3.f);
			}
			if (FName(Mooring->Deck) == TEXT("GrandPier"))
			{
				const FVector From = ToWorld(Deck->At(Along, Mooring->Side * (Deck->HalfWidth + 10.f)), 112.f);
				const FVector To = Frame.TransformPosition(FVector(0.f, -Mooring->Side * Design.Beam * 0.45f, 50.f));
				const FVector Run = (To - From);
				const FVector SideStep = ShadowGodsGaleportArt::Across(Run.GetSafeNormal2D()) * 50.f;
				Builder.AddBeam(Planks, From - FVector(0.f, 0.f, 60.f), To, 90.f, 8.f);
				for (int32 Rail = -1; Rail <= 1; Rail += 2)
				{
					Builder.AddBeam(Rope, From + SideStep * Rail, To + SideStep * Rail + FVector(0.f, 0.f, 90.f), 2.5f);
				}
			}
		}
		AActor* Actor = Spawn(Builder, TEXT("Airship"));
		if (!Actor && Kit)
		{
			Actor = SpawnShipActor(TEXT("Airship"), false);
		}
		if (Actor && Kit)
		{
			UShadowGodsAirshipComponent::Create(*Actor, *Kit, Frame, UShadowGodsAirshipComponent::MooredRevolutionsPerSecond, false, FName(FString::Printf(TEXT("Ship_%s"), *Ship.Design.ToString())));
		}
		Moored.Add(MooringKey(Mooring->Deck, Mooring->Side), Actor);
	}

	// The players' flagships at their berths (drawn from the replicated inventories, on every
	// client); a player's ship berthed where one of the harbour's own is moored takes her place.
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.Name = MakeUniqueObjectName(World.PersistentLevel, AActor::StaticClass(), TEXT("Art_Berths"));
		if (AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params))
		{
			USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
			Actor->SetRootComponent(Root);
			Root->RegisterComponent();
			UShadowGodsBerthComponent* Berths = NewObject<UShadowGodsBerthComponent>(Actor, TEXT("Berths"));
			for (int32 Index = 0; Index < Plan.Berths.Num(); ++Index)
			{
				const FBerth& Berth = Plan.Berths[Index];
				Berths->AddBerth(Index, Moored.FindRef(MooringKey(*Berth.Deck.ToString(), Berth.Side)));
			}
			Berths->RegisterComponent();
		}
	}

	// Ships under way, circling: a navy patrol round Greyspire above the city (high enough to clear
	// the tallest ship at a berth), a courier round it below the summit the other way, and a trader
	// circling the Vale.
	struct FCircler
	{
		FVector Pivot;
		float Radius;
		float Height;
		float Rate;
		const TCHAR* Name;
	};
	const FCircler Circlers[] = {
		{ FVector(GreyspireCenter, 0.f), 10500.f, GaleportHeight + 3300.f, 1.6f, TEXT("Patrol") },
		{ FVector(GreyspireCenter, 0.f), 13200.f, 6800.f, -2.2f, TEXT("Courier") },
		{ FVector(2000.f, 4000.f, 0.f), 11000.f, 7200.f, 1.2f, TEXT("Trader") },
	};
	for (const FCircler& Circler : Circlers)
	{
		const FAirship Ship = GetShipDesign(Circler.Name);
		// Bow along the direction of travel round the pivot.
		const FTransform OnOrbit(FRotator(0.f, Circler.Rate > 0.f ? 90.f : -90.f, 0.f), FVector(Circler.Radius, 0.f, Circler.Height));
		AActor* Actor = nullptr;
		if (UStaticMesh* Kit = Ship.Kit ? Art.GetStaticMesh(UShadowGodsAirshipComponent::GetKitPath(Ship.Kit)) : nullptr)
		{
			Actor = SpawnShipActor(TEXT("AirshipUnderWay"), true, Circler.Pivot);
			if (Actor)
			{
				UShadowGodsAirshipComponent::Create(*Actor, *Kit, OnOrbit * Actor->GetActorTransform(), UShadowGodsAirshipComponent::UnderWayRevolutionsPerSecond, true, FName(FString::Printf(TEXT("Ship_%s"), Circler.Name)));
			}
		}
		else
		{
			FShadowGodsMeshBuilder Builder(4100 + Ship.Seed);
			Builder.SetTransform(OnOrbit);
			AddAirship(Builder, Ship);
			Actor = Spawn(Builder, TEXT("AirshipUnderWay"), true, true, Circler.Pivot);
		}
		if (Actor)
		{
			Actor->SetActorRotation(FRotator(0.f, Ship.Seed * 77.f, 0.f));
			URotatingMovementComponent* Orbit = NewObject<URotatingMovementComponent>(Actor);
			Orbit->RotationRate = FRotator(0.f, Circler.Rate, 0.f);
			Orbit->RegisterComponent();
		}
	}
}

void FShadowGodsSliceArt::BuildMooringMast(const FMooringMast& Mast, int32 Seed, bool bFerry)
{
	// A mooring mast in the Vale: an iron lattice tower on stone footings, a stair up its front, a
	// platform at its head, the keeper's booth at its foot; at the ferry's, the ferry moored alongside.
	FShadowGodsMeshBuilder Builder(Seed);
	const float Ground = GetGroundHeight(Mast.Center);
	const FVector Base(Mast.Center, Ground);
	const FVector2D Toward = Mast.Front;
	const float Yaw = Mast.FrontYaw();
	Builder.SetTransform(FTransform(FRotator(0.f, Yaw, 0.f), Base));
	const float Height = 2600.f;
	constexpr int32 Levels = 8;
	auto Leg = [Height](int32 SX, int32 SY, float Z)
	{
		const float Half = FMath::Lerp(240.f, 120.f, Z / Height);
		return FVector(SX * Half, SY * Half, Z);
	};
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			Builder.AddRoughBox(Granite, Leg(SX, SY, 0.f) + FVector(0.f, 0.f, 30.f), FVector(55.f, 55.f, 60.f), 2.f);
			Builder.AddBeam(Iron, Leg(SX, SY, 0.f), Leg(SX, SY, Height), 20.f);
		}
	}
	for (int32 Level = 1; Level <= Levels; ++Level)
	{
		const float Z0 = Height * (Level - 1) / Levels;
		const float Z1 = Height * Level / Levels;
		const FIntPoint Corners[] = { FIntPoint(-1, -1), FIntPoint(1, -1), FIntPoint(1, 1), FIntPoint(-1, 1) };
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const FIntPoint A = Corners[Corner], B = Corners[(Corner + 1) % 4];
			Builder.AddBeam(Iron, Leg(A.X, A.Y, Z1), Leg(B.X, B.Y, Z1), 12.f);
			Builder.AddBeam(Iron, Leg(A.X, A.Y, Z0), Leg(B.X, B.Y, Z1), 7.f);
			Builder.AddBeam(Iron, Leg(B.X, B.Y, Z0), Leg(A.X, A.Y, Z1), 7.f);
		}
		// A flight of the stair up the town face (+X), switching back each level.
		const float Dir = Level % 2 ? 1.f : -1.f;
		const float Face = FMath::Lerp(240.f, 120.f, (Z0 + Z1) * 0.5f / Height) + 70.f;
		const FVector From(Face, -Dir * 200.f, Z0);
		const FVector To(Face, Dir * 200.f, Z1);
		Builder.AddBeam(DarkPlanks, From, To, 90.f, 10.f);
		Builder.AddBeam(Iron, From + FVector(50.f, 0.f, 90.f), To + FVector(50.f, 0.f, 90.f), 4.f);
		Builder.AddBox(DarkPlanks, To + FVector(0.f, Dir * 45.f, 0.f), FVector(50.f, 50.f, 5.f));
	}
	// The head: a platform with a rail and a lamp, a winch, the mooring boom.
	Builder.AddBox(DarkPlanks, FVector(0.f, 0.f, Height), FVector(260.f, 260.f, 12.f));
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const FVector Out = FRotator(0.f, 90.f * Side, 0.f).Vector();
		Builder.AddBeam(Iron, Out * 255.f + Across(Out) * -255.f + FVector(0.f, 0.f, Height + 110.f), Out * 255.f + Across(Out) * 255.f + FVector(0.f, 0.f, Height + 110.f), 6.f);
	}
	AddAetherLamp(Builder, FVector(180.f, 180.f, Height + 12.f), 300.f, false);
	Builder.AddCylinder(Iron, FVector(-120.f, 120.f, Height + 12.f), 40.f, 40.f, 80.f, 10, true, true);
	Builder.AddBeam(Iron, FVector(0.f, -200.f, Height + 60.f), FVector(0.f, -900.f, Height + 220.f), 16.f);
	Builder.AddBeam(Iron, FVector(0.f, -200.f, Height + 350.f), FVector(0.f, -900.f, Height + 220.f), 8.f);
	Builder.AddCylinder(Iron, FVector(0.f, -200.f, Height + 12.f), 10.f, 8.f, 360.f, 6, false, true);
	// A windsock and pennant at the very top.
	Builder.AddCylinder(Iron, FVector(-200.f, -200.f, Height + 12.f), 6.f, 5.f, 600.f, 6, false, true);
	Builder.AddCone(Crimson, FVector(-200.f, -170.f, Height + 590.f), FVector(-200.f, 60.f, Height + 550.f), 36.f, 10);
	// The booth at the foot, on the front, beside where the keeper stands.
	FBuilding Booth;
	Booth.Location = FVector(Mast.Center + Toward * 600.f + FVector2D(-Toward.Y, Toward.X) * -420.f, Ground);
	Booth.Yaw = Yaw - 90.f;
	Booth.Width = 520.f;
	Booth.Depth = 400.f;
	Booth.Storeys = 1;
	Booth.Style = EBuildingStyle::Harbor;
	Booth.bRidgeAlongStreet = true;
	Booth.Seed = Seed + 42;
	AddHarborHouse(Builder, Booth);
	Builder.SetTransform(FTransform(FRotator(0.f, Yaw, 0.f), Base));
	Builder.AddBox(DarkPlanks, FVector(560.f, 300.f, 45.f), FVector(80.f, 25.f, 4.f));
	AddClutterPile(Builder, FVector(500.f, -260.f, 0.f), 30.f, 1);
	Spawn(Builder, bFerry ? TEXT("FerryMast") : TEXT("MooringMast"));
	SpawnLight(Base + FRotator(0.f, Yaw, 0.f).RotateVector(FVector(180.f, 180.f, Height + 290.f)), FLinearColor(0.35f, 1.f, 0.9f), 1500.f, 1500.f, false);

	if (!bFerry)
	{
		return;
	}

	const FTransform MastFrame(FRotator(0.f, Yaw, 0.f), Base);
	const FVector BoomTip(0.f, -900.f, Height + 220.f);
	if (UStaticMesh* Kit = Art.GetStaticMesh(UShadowGodsAirshipComponent::GetKitPath(TEXT("Kittiwake"))))
	{
		// The ferry riding at the mast as airships do, her envelope's nose bridled to the boom's end,
		// lying out from it across the town's view - her side to Millhaven, not her nose.
		FVector Nose(1903.f, 0.f, 590.f);
		FindKitSocket(*Kit, TEXT("bridle"), Nose);
		const FTransform Frame = FTransform(FRotator(0.f, 90.f, 0.f), BoomTip - FVector(0.f, Nose.X + 40.f, Nose.Z)) * MastFrame;
		FShadowGodsMeshBuilder Lines(Seed + 1);
		AddBridle(Lines, MastFrame.TransformPosition(BoomTip), Frame.TransformPosition(Nose), Frame.GetUnitAxis(EAxis::Y));
		if (AActor* Actor = Spawn(Lines, TEXT("FerryAtMast")))
		{
			UShadowGodsAirshipComponent::Create(*Actor, *Kit, Frame, UShadowGodsAirshipComponent::MooredRevolutionsPerSecond, false, TEXT("Ship_FerryAtMast"));
		}
		return;
	}

	// The ferry moored at the head, alongside the boom.
	FShadowGodsMeshBuilder Ship(Seed + 1);
	FAirship Ferry = GetShipDesign(TEXT("Ferry"));
	Ferry.Seed = 8;
	const FTransform Frame = FTransform(FRotator(0.f, 0.f, 0.f), FVector(-300.f, -900.f - Ferry.Beam * 0.6f, Height - 40.f)) * FTransform(FRotator(0.f, Yaw, 0.f), Base);
	Ship.SetTransform(Frame);
	AddAirship(Ship, Ferry);
	Ship.ResetTransform();
	Ship.AddBeam(Rope, Base + FRotator(0.f, Yaw, 0.f).RotateVector(FVector(0.f, -900.f, Height + 220.f)), Frame.TransformPosition(FVector(Ferry.Length * 0.3f, 0.f, 80.f)), 3.f);
	Ship.AddBeam(Rope, Base + FRotator(0.f, Yaw, 0.f).RotateVector(FVector(0.f, -260.f, Height + 20.f)), Frame.TransformPosition(FVector(-Ferry.Length * 0.25f, Ferry.Beam * 0.4f, 60.f)), 3.f);
	Spawn(Ship, TEXT("FerryAtMast"));
}
