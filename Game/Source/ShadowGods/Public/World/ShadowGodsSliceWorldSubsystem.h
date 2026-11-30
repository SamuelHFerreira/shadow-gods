#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/ShadowGodsSliceLayout.h"
#include "ShadowGodsSliceWorldSubsystem.generated.h"

class AStaticMeshActor;
class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;
struct FActorsInitializedParams;

/**
 * Builds the Emberfall Vale vertical-slice blockout (Game/Docs/vertical-slice-level-blockout.md)
 * at runtime from engine basic shapes: Millhaven (Eric's Herald, the trader, the shrine), the
 * Sunken Field, Thornhollow Wood (Beastkin Alpha), Duskwatch Tower and Ashgrave Barrow (Barrow
 * Warden). It runs on any game world whose map has no PlayerStart - i.e. the empty
 * Continent_01_P map - so the slice is playable and testable with no hand-built level. An
 * authored map (anything with a PlayerStart) takes over automatically once one exists.
 *
 * Static geometry and lights are built on every machine (they don't replicate); characters,
 * NPCs and the player start only on the server. Pass -NoShadowGodsSlice to disable.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsSliceWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Builds the slice if this world should have it. Safe to call repeatedly. */
	void EnsureBuilt();

	/** True when the runtime blockout is (or will be) used in this world. */
	bool IsSliceActive() const { return bSliceActive; }

	/** How many blocks and hill chunks Valcrest's blockout placed (the golden checks, ShadowGods.World.ValcrestBuildUnchanged). */
	int32 GetBlockoutActorCount() const { return BlockoutActors.Num(); }

	/** Named points of interest (quest waypoints, respawn points, NPC spots). */
	bool GetPointOfInterest(FName PointID, FVector& OutLocation) const;
	const TMap<FName, FVector>& GetPointsOfInterest() const { return PointsOfInterest; }

	/**
	 * Waypoints from From to the point of interest Goal that avoid the blockout's walls - through the
	 * town wall's gates, along the main streets and round the citadel's crag - for agents that steer
	 * without a navmesh. Always ends at the goal itself.
	 */
	void GetRoute(const FVector& From, FName Goal, TArray<FVector>& OutRoute) const;
	void GetRouteToLocation(const FVector& From, const FVector& GoalLocation, TArray<FVector>& OutRoute) const;

	// Point-of-interest IDs used by the quest table, respawning and the autoplay bot.
	static const FName POI_PlayerStart;
	static const FName POI_Millhaven;
	static const FName POI_MillhavenShrine;
	static const FName POI_Herald;
	static const FName POI_Trader;
	static const FName POI_SunkenField;
	static const FName POI_Thornhollow;
	static const FName POI_ThornhollowClearing;
	static const FName POI_Duskwatch;
	static const FName POI_DuskwatchTop;
	static const FName POI_AshgraveEntrance;
	static const FName POI_AshgraveHall;
	/** The ferry's landings: at the mooring mast in the Vale, and on Galeport's Grand Pier. */
	static const FName POI_FerryVale;
	static const FName POI_GaleportFerry;
	/** The landings at the Vale's two masts for ships of one's own (see UShadowGodsVoyageSubsystem). */
	static const FName POI_DuskwatchMast;
	static const FName POI_AshgraveMast;

private:
	void HandleActorsInitialized(const FActorsInitializedParams& Params);
	bool ShouldBuildForWorld(const UWorld& World) const;

	void BuildGeometry();
	/** Collision (and, with the blockout look, a visible ground) for the hills - see ShadowGodsSliceLayout::GetGroundHeight. */
	void BuildTerrainCollision();
	/** The citadel's crag, terrace, stair, walls and towers. */
	void BuildCitadel();
	/** The town wall, the houses along the streets (ShadowGodsSliceTown), the square. */
	void BuildTown();
	/** The mill on its hill, the farmsteads and their fields, the gallows. */
	void BuildOutskirts();
	/** Galeport on Greyspire's summit (ShadowGodsGaleportLayout): its rim, decks, buildings, yards, the crag stair; the Vale's mooring masts. */
	void BuildGaleport();
	/** Galeport's people, the ferry masters and dockhands at the moorings, and Galeport's enemies. */
	void SpawnGaleportActors();
	/** Open country clear of the level ground, fields and buildings (for copses). */
	bool IsOpenCountry(const FVector2D& Spot, float Margin) const;
	void BuildLighting();
	/** Dresses the blockout with the ShadowGodsArt plugin's look, when available (clients only). */
	void BuildArt();
	void SpawnGameplayActors();

	AStaticMeshActor* SpawnBlock(UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color, bool bCollision = true);
	/** A block with no collision that only matters for the blockout look (skipped when the art layer dresses the slice). */
	AStaticMeshActor* SpawnCosmetic(UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color);
	AStaticMeshActor* SpawnBox(const FVector& Center, const FVector& Size, const FLinearColor& Color, float Yaw = 0.f);
	/** A solid wedge whose top face rises Rise from Foot to Head (raised by Lift: balustrades), from a floor at BaseZ. */
	void SpawnRamp(const FVector2D& Foot, const FVector2D& Head, float HalfWidth, float Rise, float Lift, const FLinearColor& Color, float BaseZ = 0.f);
	void SpawnWallSegment(const FVector& From, const FVector& To, float Height, float Thickness, const FLinearColor& Color, uint8 Kind);
	UMaterialInstanceDynamic* GetColorMaterial(const FLinearColor& Color);

	FDelegateHandle ActorsInitializedHandle;
	bool bBuilt = false;
	bool bSliceActive = false;
	/** Nothing dresses the blockout here (no art layer, not a dedicated server): spawn its cosmetic blocks. */
	bool bBlockoutLook = false;

	TMap<FName, FVector> PointsOfInterest;

	/** What the blockout placed, for the art layer. */
	FShadowGodsSliceArtLayout ArtLayout;

	/** Every blockout block and hill chunk; hidden (collision kept) once the art layer replaces their look. */
	TArray<TWeakObjectPtr<AActor>> BlockoutActors;

	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> MaterialCache;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> SphereMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> ConeMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BaseMaterial;
};
