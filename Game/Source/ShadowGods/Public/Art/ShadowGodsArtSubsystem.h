#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ShadowGodsArtSubsystem.generated.h"

class UMaterialInterface;
class USkeletalMesh;
class UStaticMesh;
class UAnimSequenceBase;

/**
 * Access to the generated art in the ShadowGodsArt content plugin (Game/Docs/art-pipeline.md).
 * The plugin lives outside the repository and is mounted through UE_ADDITIONAL_PLUGIN_PATHS, so
 * every lookup is by path and may fail: callers keep the blockout look when IsAvailable() is false.
 * Art is a visual layer only - collision and gameplay never depend on it - so it is skipped on
 * dedicated servers, in -nullrhi runs (headless playtests) and with -NoArt.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsArtSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UShadowGodsArtSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	bool IsAvailable() const { return bAvailable; }

	/** World surface MI_<Name> (UVs in centimetres), e.g. "Stone_Masonry". */
	UMaterialInterface* GetSurface(FName Name);

	/** The same surface for skeletal meshes' 0..1 UVs (MI_Char_<Name>). */
	UMaterialInterface* GetCharacterSurface(FName Name);

	/** Emissive accent MI_Glow_<Name> ("Shrine", "CultFire", "Ember", "Candle", "Corona", "Rune"). */
	UMaterialInterface* GetGlow(FName Name);

	/** The Vale's vertex-blended ground material. */
	UMaterialInterface* GetTerrain();

	/** Any material or instance under Materials/ by asset name (e.g. "M_SG_SkyDome"); null when missing. */
	UMaterialInterface* GetMaterial(FName Name);

	/**
	 * MPC_SG_World: the time and weather values the plugin's materials read (NightFactor, Wetness,
	 * Puddles, RainIntensity, Lightning, WindStrength...), set by AShadowGodsSkyDirector.
	 */
	class UMaterialParameterCollection* GetWorldParameters();

	/** A texture under Textures/ by asset name (e.g. "T_SG_Starfield"); null when missing. */
	class UTexture* GetTexture(FName Name);

	/**
	 * Mesh-builder surface names: "Glow_<Name>", "Terrain", a world surface name, or any of those
	 * followed by ":<Tint>" (Crimson, Violet, Umber, Dark, Void, Water, Gold, Moss, Pale, Bone, Ash)
	 * for a tinted instance. Prefix "Char_" picks the character (0..1 UV) variant.
	 */
	UMaterialInterface* ResolveBuilderSurface(FName Surface);

	static FLinearColor NamedTint(const FString& Name);

	USkeletalMesh* GetMannequin(bool bFemale);

	/** A generated gear piece, /ShadowGodsArt/Meshes/<Kit>/SM_<Name> (ShadowGodsGearKit). */
	UStaticMesh* GetGearMesh(const FString& Kit, const FString& Name);

	/**
	 * The mannequin with its surface split into one material slot per body region (Body_Head,
	 * Body_Torso, ...), on the mannequin's skeleton: SKM_SGBody_<Manny|Quinn>.
	 */
	USkeletalMesh* GetGarmentBody(bool bFemale);

	/** A skinned undersuit garment on the mannequin's skeleton, SKM_Garment_<Manny|Quinn>_<Name>. */
	USkeletalMesh* GetGarment(bool bFemale, const FString& Name);

	/** A blueprint material family's instance, MI_SGDE_<Family> (null when it isn't built). */
	UMaterialInterface* GetFamily(const FString& Family);
	UClass* GetMannequinAnimClass();

	/** An animation under the mannequin's Anims folder, e.g. "Unarmed/Attack/MM_Attack_01". */
	UAnimSequenceBase* GetAnimation(const FString& RelativePath);

	/** A static mesh by object path (e.g. an airship kit mesh); null if the plugin doesn't have it (yet). */
	UStaticMesh* GetStaticMesh(const FString& ObjectPath);

	static const TCHAR* MountRoot;

private:
	UObject* LoadCached(const FString& ObjectPath, UClass* Class);

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UObject>> Cache;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UMaterialInterface>> TintedSurfaces;

	TSet<FString> Missing;
	bool bAvailable = false;
};
