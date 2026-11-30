#pragma once

#include "CoreMinimal.h"
#include "World/ShadowGodsSliceLayout.h"

class AActor;
class FShadowGodsMeshBuilder;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UShadowGodsArtSubsystem;
class UStaticMesh;
class UWorld;
struct FShadowGodsVesselInfo;

/** Surface names (see Game/Tools/art/generate_textures.py; ":Tint" picks a named tint). */
namespace ShadowGodsSliceArtPrivate
{
	inline const FName Masonry(TEXT("Stone_Masonry"));
	inline const FName PaleMasonry(TEXT("Stone_Masonry:Ash"));
	inline const FName Rock(TEXT("Stone_Rock"));
	inline const FName Planks(TEXT("Wood_Planks"));
	inline const FName DarkPlanks(TEXT("Wood_Planks:Dark"));
	inline const FName Bark(TEXT("Wood_Bark"));
	inline const FName Slate(TEXT("Roof_Slate"));
	inline const FName Thatch(TEXT("Roof_Thatch"));
	inline const FName Plaster(TEXT("Plaster_Daub"));
	inline const FName Rust(TEXT("Metal_RustIron"));
	inline const FName Steel(TEXT("Metal_DarkSteel"));
	inline const FName Bone(TEXT("Bone_Aged"));
	inline const FName Mud(TEXT("Ground_Mud"));
	inline const FName Grass(TEXT("Ground_AutumnGrass"));
	inline const FName Cobble(TEXT("Ground_Cobble"));
	inline const FName Leaves(TEXT("Foliage_Autumn"));
	inline const FName Needles(TEXT("Foliage_Dark"));
	inline const FName Sackcloth(TEXT("Cloth_Rough:Umber"));
	inline const FName Terrain(TEXT("Terrain"));
	inline const FName Unlit(TEXT("Stone_Rock:Void"));
	inline const FName Water(TEXT("Stone_Rock:Water"));
	inline const FName CandleGlow(TEXT("Glow_Candle"));
	/** Warm light through big windows, which would blaze at full brightness. */
	inline const FName DimGlow(TEXT("Glow_Candle:Dim"));
	inline const FName Gilt(TEXT("Metal_DarkSteel:Gold"));

	float Smooth(float Edge0, float Edge1, float X);
	uint8 ToByte(float Value);
}

/** The citadel's gothic vocabulary, shared with the town's chapel and guildhall. */
namespace ShadowGodsCastleArt
{
	inline const FName Stone(TEXT("Stone_Masonry:Dark"));
	inline const FName Trim(TEXT("Stone_Masonry:Ash"));
	inline const FName Gold(TEXT("Metal_DarkSteel:Gold"));
	inline const FName Void(TEXT("Stone_Rock:Void"));
	inline const FName ColdGlow(TEXT("Glow_Rune"));
	inline const FName WarmGlow(TEXT("Glow_Candle"));

	/** A pointed arch's outline (X across, Y up, base on Y = 0); RadiusScale 1 is equilateral, lower is blunter. */
	TArray<FVector2D> PointedArch(float Width, float Height, float RadiusScale = 1.f);
	/** Half the opening's width at height Z inside the arch above (same parameters as PointedArch). */
	float ArchHalfWidthAt(float Width, float Height, float Z, float RadiusScale = 1.f);
	/** An arched slab standing on Base, its face across Along (the current space's up stays up). */
	void AddArchedPanel(FShadowGodsMeshBuilder& Builder, FName Surface, const FVector& Base, const FVector& Along, float Width, float Height, float Depth, float RadiusScale = 1.f);
	/** A lancet window on a wall face: a pale surround, the glass (or darkness) proud of it, a mullion and a sill. */
	void AddLancet(FShadowGodsMeshBuilder& Builder, FName Glass, const FVector& Base, const FVector& Along, const FVector& Out, float Width, float Height, FName Surround = Trim);
	/** A round window with spokes of tracery, facing Out. */
	void AddRoseWindow(FShadowGodsMeshBuilder& Builder, FName Glass, const FVector& Center, const FVector& Out, float Radius);
	/** A needle spire of slate with banding and a gilded finial. */
	void AddSpire(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Radius, float Height, int32 Sides);
	/** A slender pinnacle: a shaft, a pale collar, a pointed cap and a knob. */
	void AddPinnacle(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Size, float Height, FName Surface = Stone);
}

/**
 * Dresses the Emberfall Vale blockout with generated meshes and the ShadowGodsArt materials:
 * terrain rolling into the Vale's wooded sides and the mountains beyond (Corvane Keep on the
 * northern skyline), the walled market town of Millhaven - rows of jettied half-timbered houses,
 * a guildhall, a tavern and a chapel round streets and a square - its gothic citadel raised on a
 * crag, farmsteads and the mill outside the walls, the battlefield's graves, Thornhollow's trees,
 * the ruined Duskwatch tower and its cult circle, the barrow's masonry, the eclipse and the
 * clouds. Purely visual: every mesh has collision disabled and follows the blockout's footprints
 * (FShadowGodsSliceArtLayout), which keep their collision. Client-side only (see
 * UShadowGodsSliceWorldSubsystem::BuildArt).
 */
class FShadowGodsSliceArt
{
public:
	FShadowGodsSliceArt(UWorld& InWorld, UShadowGodsArtSubsystem& InArt, const FShadowGodsSliceArtLayout& InLayout, const TMap<FName, FVector>& InPointsOfInterest);

	/** Builds everything; returns the number of triangles generated. */
	int32 Build();

	/**
	 * A player's ship until her kit mesh exists (ShadowGodsVessels.h): the harbour ship design her
	 * class maps to, in her livery, scaled to her length overall - in the builder's current space,
	 * bow along +X, deck edge amidships at the origin.
	 */
	static void AddVesselFallback(FShadowGodsMeshBuilder& Builder, const FShadowGodsVesselInfo& Vessel);

	/**
	 * One of the harbour's own ships moored at a pier: which side, where (world), her mesh's box (ship
	 * space), and the kit ship she is drawn as (UShadowGodsAirshipComponent::GetKitPath; empty: her
	 * procedural design).
	 */
	struct FMooredShip
	{
		FName Deck;
		float Side = 1.f;
		FName Design;
		FTransform Frame;
		FBox Bounds = FBox(ForceInit);
		FString Kit;
	};
	/** The moored ships as drawn without the art plugin (their procedural designs). */
	static TArray<FMooredShip> GetMooredShips();
	/**
	 * As drawn with it: LoadKit finds a kit ship's mesh by object path (null: her procedural design).
	 * A kit ship lies where a player's ship would in a berth there (ShadowGodsGaleport::PlaceInBerth).
	 */
	static TArray<FMooredShip> GetMooredShips(TFunctionRef<UStaticMesh*(const FString& ObjectPath)> LoadKit);

	/** A harbour prop's object path (SGDE's kit "Harbour"): /ShadowGodsArt/Meshes/Harbour/SM_Harbour_<Name>. */
	static FString GetHarbourPropPath(const TCHAR* Name);

private:
	/** Spawns the builder's mesh; Offset moves it, CullDistance > 0 hides it beyond that range, Scale scales it about Offset. */
	AActor* Spawn(const FShadowGodsMeshBuilder& Builder, const TCHAR* Label, bool bMovable = false, bool bCastShadow = true, const FVector& Offset = FVector::ZeroVector, float CullDistance = 0.f, const FVector& Scale = FVector::OneVector);
	/** Spawns a static mesh from the art plugin (no collision, static) at Offset. */
	AActor* SpawnStaticMesh(UStaticMesh* Mesh, const TCHAR* Label, const FVector& Offset = FVector::ZeroVector, bool bCastShadow = true);
	UMaterialInterface* MaterialFor(FName Surface);
	/** A static mesh from the art plugin at Transform (world): no collision, never moves. */
	UStaticMeshComponent* SpawnKitProp(UStaticMesh& Mesh, const FTransform& Transform, const TCHAR* Label);
	/** An empty actor (a root at Location) to hang a kit ship on (UShadowGodsAirshipComponent::Create). */
	AActor* SpawnShipActor(const TCHAR* Label, bool bMovable, const FVector& Location = FVector::ZeroVector);
	/** A Galeport harbour prop from the art plugin (GetHarbourPropPath); null when it lacks it. */
	UStaticMesh* GetHarbourProp(const TCHAR* Name);
	/** A point light; flickering ones are flames, and FireVolume > 0 gives them a crackling loop. */
	void SpawnLight(const FVector& Location, const FLinearColor& Color, float Intensity, float Radius, bool bFlicker, float FireVolume = 0.f);

	// The land (ShadowGodsSliceArtLand.cpp).
	void BuildTerrain();
	/** SGDE's generated horizon (when the plugin has it): the panorama's sectors and the Greyspire's sister stacks. */
	void BuildHorizon();
	void BuildBoundary();
	void BuildSky();
	/** Ground height for art outside the Vale: the Vale's own, or with the horizon, the rim that runs from the Vale's sides into it. */
	float GetArtGroundHeight(const FVector2D& Point) const;
	/** A cheap dark pine for distant slopes: a trunk and stacked cones. */
	void AddPine(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Height, float Radius);
	/**
	 * Corvane Keep. Spread scales its plan (not its heights): 1 for the old silhouette on its own
	 * butte, about 3 for the true-scale keep on the horizon's spur.
	 */
	void AddCorvaneKeep(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Spread = 1.f, bool bButte = true);

	// Millhaven (ShadowGodsSliceArtTown.cpp).
	void BuildTown();
	void BuildTownWall();
	void BuildSquare();
	void BuildOutskirts();
	void AddBuilding(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FBuilding& Building);
	void AddTownhouse(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FBuilding& House);
	void AddGuildhall(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FBuilding& Hall);
	void AddChapel(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FBuilding& Chapel);
	void AddFarmBuilding(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FBuilding& Farm);
	/** A window on a wall (in the builder's current space): Out is the wall's outward normal. */
	void AddWindow(FShadowGodsMeshBuilder& Builder, const FVector& Center, const FVector& Along, const FVector& Out, float HalfWidth, float HalfHeight, bool bLit, FName Frame, bool bShutters);
	/** An open archway through a wall: piers, a pointed arch of voussoirs, coursed spandrels up to Top. */
	void AddArchway(FShadowGodsMeshBuilder& Builder, float HalfOpening, float PierHalf, float Depth, float Spring, float Top, FName Surface);
	void AddLantern(FShadowGodsMeshBuilder& Builder, const FVector& Base, const FVector& ArmDirection, float FireVolume = 0.f);
	void AddStall(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& Stall, bool bTrader);
	void AddCart(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Yaw);
	void AddClutterPile(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Yaw, int32 Kind);

	// Greyspire and Galeport (ShadowGodsSliceArtGaleport.cpp).
	void BuildGaleport();
	/** Rock on Greyspire's cliffs and round its crag, pines on its skirts. */
	void BuildGreyspire();
	/** Galeport's paving, the rim's balustrade and the rock beyond it, lamps, trees, market stalls. */
	void BuildGaleportStreets();
	/** The piers, overlooks and slipway: decks on struts, rails, bollards, cranes, cargo. */
	void BuildGaleportDecks();
	/** The Wind Monument, the lighthouse and its beacon, the Wind Shrine, the crag stair and ledge. */
	void BuildGaleportRounds();
	/** Airships: moored at the piers, the pirates' flagship, the hull on the slip, those circling the mountain and the Vale; the players' berths. */
	void BuildAirships();
	/** A mooring mast in the Vale; at the ferry's, the ferry moored at its head. */
	void BuildMooringMast(const ShadowGodsSliceLayout::FMooringMast& Mast, int32 Seed, bool bFerry);
	void AddHarborHouse(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FBuilding& House);
	void AddGaleportLandmark(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FBuilding& Building);
	/** A round window (a porthole) on a wall facing Out: a brass ring and the glass. */
	void AddPorthole(FShadowGodsMeshBuilder& Builder, const FVector& Center, const FVector& Out, float Radius, bool bLit);
	/**
	 * Galeport's street lamp: an iron post and a glass globe of aether light (the kit's harbour lamp,
	 * gathered onto one actor by SpawnKitLamps, when the art plugin has it).
	 */
	void AddAetherLamp(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Height = 340.f, bool bLight = false);
	void SpawnKitLamps();
	/** The pier's mooring mast, its cone turned towards the ship moored there (whose nose bridle runs to it). */
	void BuildPierMasts(const TArray<FMooredShip>& Ships);
	struct FAirship;
	/** An airship in the builder's current space: bow along +X, deck at Z = 0. */
	static void AddAirship(FShadowGodsMeshBuilder& Builder, const FAirship& Ship);
	/** The harbour's ship designs by name: Ferry, Courier, Merchant, Trader, Hauler, Gannet (the pirates' frigate), Patrol. */
	static FAirship GetShipDesign(FName Name);
	/** Length overall (bowsprit to rudder or envelope's end to end), the measure the classes are sized by. */
	static float GetLengthOverall(const FAirship& Ship);

	// The citadel and the wild (ShadowGodsSliceArt.cpp).
	/** Millhaven's citadel: the crag and its stair, curtain wall, towers and gatehouse, and the gothic keep within. */
	void BuildCastle();
	void BuildCrag();
	void BuildSunkenField();
	void BuildThornhollow();
	void BuildDuskwatch();
	void BuildBarrow();

	void AddTree(FShadowGodsMeshBuilder& Builder, const FVector& Base, float TrunkHeight, float CanopyRadius, int32 Seed, bool bDead, bool bSimple = false);
	void AddGrave(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& Grave, int32 Index);
	void AddBrokenColumn(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FPlacement& Pillar);
	void AddMasonryWall(FShadowGodsMeshBuilder& Builder, const FShadowGodsSliceArtLayout::FWall& Wall, bool bCrenellated, bool bRuined);
	void AddBarrel(FShadowGodsMeshBuilder& Builder, const FVector& Base);
	void AddBrazier(FShadowGodsMeshBuilder& Builder, const FVector& Base);
	void AddBanner(FShadowGodsMeshBuilder& Builder, const FVector& Top, float Yaw, float Height, FName Cloth, bool bSigil);
	/** A round tower: battered foot, string courses, corbelled crenellated crown, a spire or cap; slits and a lit window face Outward. */
	void AddRoundTower(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Radius, float Height, float SpireHeight, const FVector& Outward, FName WindowGlow, FName Surface = ShadowGodsCastleArt::Stone, bool bConicalCap = false);
	/** A square belfry tower: clasping buttresses, paired belfry lancets, corner pinnacles, an octagonal spire. */
	void AddBelfryTower(FShadowGodsMeshBuilder& Builder, const FVector& Base, float Half, float Height, float SpireHeight, FName Glow, FName Surface = ShadowGodsCastleArt::Stone);

	UWorld& World;
	UShadowGodsArtSubsystem& Art;
	const FShadowGodsSliceArtLayout& Layout;
	const TMap<FName, FVector>& PointsOfInterest;
	TMap<FName, UMaterialInterface*> Materials;
	int32 Triangles = 0;
	/** Galeport's lamps (world), when drawn with the kit's lamp. */
	TArray<FTransform> KitLamps;
	/** Where each pier's mooring mast's cone is (world), by deck name. */
	TMap<FName, FVector> MastCones;
	/** True when the art plugin has SGDE's horizon meshes: they replace the far rings. */
	bool bHorizon = false;
};
