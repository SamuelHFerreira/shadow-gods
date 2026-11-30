#include "Art/ShadowGodsArtSubsystem.h"
#include "Animation/AnimSequenceBase.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Engine/Texture.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ShadowGods.h"

const TCHAR* UShadowGodsArtSubsystem::MountRoot = TEXT("/ShadowGodsArt");

namespace ShadowGodsArtSubsystemPrivate
{
	/**
	 * Builder surface names that a texture set of the 2026-11 recalibration now covers: pale stone,
	 * whitewash, verdigris and brass are materials of their own, not tints (materials review 3.7).
	 * Only names that mean the same material everywhere the game uses them are listed; shared ones,
	 * such as "Cloth_Rough:Pale" (Galeport canvas and envelopes, but also robes) or "Cloth_Rough:Umber"
	 * (rope, awnings and sackcloth), stay dyes until their call sites name the new sets. A remap only
	 * applies when the plugin has the target's MI_<Set> (an older plugin keeps the tinted surface).
	 */
	struct FSurfaceRemap
	{
		const TCHAR* From;
		const TCHAR* To;
	};

	const FSurfaceRemap SurfaceRemaps[] = {
		{ TEXT("Stone_Masonry:Pale"), TEXT("Limestone_PaleAshlar") },        // Galeport's ashlar
		{ TEXT("Stone_Masonry:Bone"), TEXT("Limestone_PaleAshlar:Bone") },   // its warmer second ashlar
		{ TEXT("Stone_Masonry:Crimson"), TEXT("Stone_Masonry:Brick") },      // Galeport's brick stacks
		{ TEXT("Stone_Rock:Pale"), TEXT("Limestone_PaleNatural") },          // Greyspire's limestone cliffs
		{ TEXT("Stone_Rock:Ash"), TEXT("Limestone_PaleNatural:Ash") },       // their greyer courses and ledges
		{ TEXT("Stone_Rock:Bone"), TEXT("Limestone_PaleNatural:Bone") },     // and warmer ones
		{ TEXT("Plaster_Daub:Pale"), TEXT("Plaster_Whitewash") },            // whitewashed houses
		{ TEXT("Roof_Slate:Copper"), TEXT("Copper_Verdigris") },             // verdigris roofs and domes
		{ TEXT("Metal_DarkSteel:Gold"), TEXT("Metal_Brass") },               // brass and gilt fittings, trims
		{ TEXT("Metal_DarkSteel:Umber"), TEXT("Metal_Brass:Copper") },       // Galeport's beaten-copper stills
	};

	const TCHAR* FindRemap(const FString& Name)
	{
		for (const FSurfaceRemap& Remap : SurfaceRemaps)
		{
			if (Name.Equals(Remap.From, ESearchCase::CaseSensitive))
			{
				return Remap.To;
			}
		}
		return nullptr;
	}

	/**
	 * M_SG_Surface v2's dye for a tint name: the texture's value structure in the dye's hue
	 * (DyeAmount), its mean value moved onto the dye colour's own value (DyeValueMatch 1) or kept
	 * (0), then ValueScale. Dark cloth on a light texture lands on its palette colour instead of a
	 * multiply crushing value and saturation together. Colours are the materials review's 3.1 swatches.
	 */
	struct FNamedDye
	{
		FLinearColor Color;
		float Amount;
		float ValueMatch;
		float ValueScale;
	};

	const FNamedDye* FindDye(const FString& Name)
	{
		static const TMap<FString, FNamedDye> Dyes = {
			{ TEXT("Crimson"), { FLinearColor::FromSRGBColor(FColor(0x5c, 0x1a, 0x1a)), 1.f, 1.f, 1.f } },
			{ TEXT("Navy"), { FLinearColor::FromSRGBColor(FColor(0x2a, 0x36, 0x54)), 1.f, 1.f, 1.f } },
			{ TEXT("Violet"), { FLinearColor::FromSRGBColor(FColor(0x4a, 0x2c, 0x5a)), 1.f, 1.f, 1.f } },
			{ TEXT("Teal"), { FLinearColor::FromSRGBColor(FColor(0x2e, 0x6a, 0x64)), 1.f, 1.f, 1.f } },
			{ TEXT("Umber"), { FLinearColor::FromSRGBColor(FColor(0x7a, 0x5c, 0x3e)), 1.f, 1.f, 1.f } },
			{ TEXT("Moss"), { FLinearColor::FromSRGBColor(FColor(0x55, 0x60, 0x3a)), 0.75f, 1.f, 1.f } },
			{ TEXT("Pale"), { FLinearColor::FromSRGBColor(FColor(0xd0, 0xc4, 0xa8)), 1.f, 1.f, 1.f } },    // canvas cream
			{ TEXT("Bone"), { FLinearColor::FromSRGBColor(FColor(0xc4, 0xb8, 0x9a)), 0.5f, 0.f, 1.05f } },  // warmer, same value
			{ TEXT("Ash"), { FLinearColor(0.5f, 0.5f, 0.5f), 0.6f, 0.f, 0.85f } },                         // greyer, a little darker
			{ TEXT("Dark"), { FLinearColor::White, 0.f, 0.f, 0.6f } },
			{ TEXT("Gold"), { FLinearColor::FromSRGBColor(FColor(0xcf, 0xae, 0x6a)), 1.f, 1.f, 1.f } },
			{ TEXT("Copper"), { FLinearColor::FromSRGBColor(FColor(0xc9, 0x8a, 0x62)), 1.f, 1.f, 1.f } },  // bare copper F0
			{ TEXT("Brick"), { FLinearColor::FromSRGBColor(FColor(0x8a, 0x44, 0x34)), 1.f, 1.f, 1.f } },
			{ TEXT("Void"), { FLinearColor::FromSRGBColor(FColor(0x1e, 0x1e, 0x22)), 1.f, 1.f, 1.f } },    // the albedo floor
			{ TEXT("Water"), { FLinearColor::FromSRGBColor(FColor(0x28, 0x30, 0x35)), 1.f, 1.f, 1.f } },
		};
		return Dyes.Find(Name);
	}

	/** Dyes the instance when its master has the v2 dye (DyeAmount), else multiplies Color as before. */
	void ApplyTint(UMaterialInstanceDynamic& Dynamic, const UMaterialInterface& Parent, const FString& Tint)
	{
		float CurrentDye = 0.f;
		const FNamedDye* Dye = FindDye(Tint);
		if (Dye && Parent.GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("DyeAmount")), CurrentDye))
		{
			Dynamic.SetVectorParameterValue(TEXT("DyeColor"), Dye->Color);
			Dynamic.SetScalarParameterValue(TEXT("DyeAmount"), Dye->Amount);
			Dynamic.SetScalarParameterValue(TEXT("DyeValueMatch"), Dye->ValueMatch);
			Dynamic.SetScalarParameterValue(TEXT("ValueScale"), Dye->ValueScale);
			return;
		}
		Dynamic.SetVectorParameterValue(TEXT("Color"), UShadowGodsArtSubsystem::NamedTint(Tint));
	}
}

UShadowGodsArtSubsystem* UShadowGodsArtSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UShadowGodsArtSubsystem>() : nullptr;
}

void UShadowGodsArtSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (IsRunningDedicatedServer() || !FApp::CanEverRender())
	{
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("NoArt")))
	{
		UE_LOG(LogShadowGods, Display, TEXT("Art: disabled by -NoArt; using the blockout look."));
		return;
	}

	bAvailable = LoadCached(FString::Printf(TEXT("%s/Materials/M_SG_Surface.M_SG_Surface"), MountRoot), UMaterialInterface::StaticClass()) != nullptr;
	if (bAvailable)
	{
		UE_LOG(LogShadowGods, Display, TEXT("Art: ShadowGodsArt plugin found; building the dressed level and characters."));
	}
	else
	{
		UE_LOG(LogShadowGods, Display, TEXT("Art: ShadowGodsArt plugin not mounted (set UE_ADDITIONAL_PLUGIN_PATHS - see Game/Docs/art-pipeline.md); using the blockout look."));
	}
}

UObject* UShadowGodsArtSubsystem::LoadCached(const FString& ObjectPath, UClass* Class)
{
	if (const TObjectPtr<UObject>* Found = Cache.Find(ObjectPath))
	{
		return Found->Get();
	}
	if (Missing.Contains(ObjectPath))
	{
		return nullptr;
	}
	UObject* Loaded = StaticLoadObject(Class, nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Loaded)
	{
		Missing.Add(ObjectPath);
		UE_LOG(LogShadowGods, Verbose, TEXT("Art: missing %s"), *ObjectPath);
		return nullptr;
	}
	Cache.Add(ObjectPath, Loaded);
	return Loaded;
}

UMaterialInterface* UShadowGodsArtSubsystem::GetSurface(FName Name)
{
	const FString Leaf = FString::Printf(TEXT("MI_%s"), *Name.ToString());
	UMaterialInterface* Material = Cast<UMaterialInterface>(LoadCached(FString::Printf(TEXT("%s/Materials/%s.%s"), MountRoot, *Leaf, *Leaf), UMaterialInterface::StaticClass()));
	return Material ? Material : Cast<UMaterialInterface>(LoadCached(FString::Printf(TEXT("%s/Materials/M_SG_Surface.M_SG_Surface"), MountRoot), UMaterialInterface::StaticClass()));
}

UMaterialInterface* UShadowGodsArtSubsystem::GetCharacterSurface(FName Name)
{
	const FString Leaf = FString::Printf(TEXT("MI_Char_%s"), *Name.ToString());
	UMaterialInterface* Material = Cast<UMaterialInterface>(LoadCached(FString::Printf(TEXT("%s/Materials/%s.%s"), MountRoot, *Leaf, *Leaf), UMaterialInterface::StaticClass()));
	return Material ? Material : GetSurface(Name);
}

UMaterialInterface* UShadowGodsArtSubsystem::GetGlow(FName Name)
{
	const FString Leaf = FString::Printf(TEXT("MI_Glow_%s"), *Name.ToString());
	UMaterialInterface* Material = Cast<UMaterialInterface>(LoadCached(FString::Printf(TEXT("%s/Materials/%s.%s"), MountRoot, *Leaf, *Leaf), UMaterialInterface::StaticClass()));
	if (!Material && Name == TEXT("Aether"))
	{
		// Galeport's lift-gas light: no asset of its own, the rune glow recoloured a cold sea-green.
		const FName Key(TEXT("Glow_Aether"));
		if (const TObjectPtr<UMaterialInterface>* Found = TintedSurfaces.Find(Key))
		{
			return *Found;
		}
		UMaterialInterface* Rune = GetGlow(TEXT("Rune"));
		UMaterialInstanceDynamic* Aether = Rune ? UMaterialInstanceDynamic::Create(Rune, this) : nullptr;
		if (Aether)
		{
			Aether->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.35f, 2.2f, 1.9f));
			Aether->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.12f, 0.3f, 0.28f));
		}
		UMaterialInterface* Result = Aether ? static_cast<UMaterialInterface*>(Aether) : Rune;
		TintedSurfaces.Add(Key, Result);
		return Result;
	}
	return Material ? Material : GetSurface(TEXT("Stone_Rock"));
}

UMaterialInterface* UShadowGodsArtSubsystem::GetTerrain()
{
	UMaterialInterface* Material = Cast<UMaterialInterface>(LoadCached(FString::Printf(TEXT("%s/Materials/MI_Terrain_Vale.MI_Terrain_Vale"), MountRoot), UMaterialInterface::StaticClass()));
	return Material ? Material : GetSurface(TEXT("Ground_AutumnGrass"));
}

UMaterialInterface* UShadowGodsArtSubsystem::GetMaterial(FName Name)
{
	if (!bAvailable)
	{
		return nullptr;
	}
	const FString Leaf = Name.ToString();
	return Cast<UMaterialInterface>(LoadCached(FString::Printf(TEXT("%s/Materials/%s.%s"), MountRoot, *Leaf, *Leaf), UMaterialInterface::StaticClass()));
}

UMaterialParameterCollection* UShadowGodsArtSubsystem::GetWorldParameters()
{
	if (!bAvailable)
	{
		return nullptr;
	}
	return Cast<UMaterialParameterCollection>(LoadCached(FString::Printf(TEXT("%s/Materials/MPC_SG_World.MPC_SG_World"), MountRoot), UMaterialParameterCollection::StaticClass()));
}

UTexture* UShadowGodsArtSubsystem::GetTexture(FName Name)
{
	if (!bAvailable)
	{
		return nullptr;
	}
	const FString Leaf = Name.ToString();
	return Cast<UTexture>(LoadCached(FString::Printf(TEXT("%s/Textures/%s.%s"), MountRoot, *Leaf, *Leaf), UTexture::StaticClass()));
}

FLinearColor UShadowGodsArtSubsystem::NamedTint(const FString& Name)
{
	// The multiply tint: what M_SG_Surface v1 understands, and what the character bodies still use
	// (ShadowGodsCharacterArtComponent multiplies it into their Color). Builder surfaces on a v2
	// master get a dye instead (ShadowGodsArtSubsystemPrivate::FindDye).
	static const TMap<FString, FLinearColor> Tints = {
		{ TEXT("Crimson"), FLinearColor(0.55f, 0.07f, 0.06f) },
		{ TEXT("Violet"), FLinearColor(0.32f, 0.11f, 0.45f) },
		{ TEXT("Umber"), FLinearColor(0.6f, 0.46f, 0.32f) },
		{ TEXT("Dark"), FLinearColor(0.42f, 0.42f, 0.42f) },
		{ TEXT("Void"), FLinearColor(0.02f, 0.02f, 0.025f) },
		{ TEXT("Water"), FLinearColor(0.1f, 0.12f, 0.14f) },
		{ TEXT("Gold"), FLinearColor(1.6f, 1.15f, 0.5f) },
		{ TEXT("Moss"), FLinearColor(0.55f, 0.7f, 0.42f) },
		{ TEXT("Pale"), FLinearColor(1.25f, 1.2f, 1.1f) },
		{ TEXT("Bone"), FLinearColor(1.1f, 1.05f, 0.9f) },
		{ TEXT("Ash"), FLinearColor(0.7f, 0.7f, 0.72f) },
		{ TEXT("Navy"), FLinearColor(0.16f, 0.22f, 0.42f) },
		{ TEXT("Teal"), FLinearColor(0.2f, 0.5f, 0.48f) },
		{ TEXT("Copper"), FLinearColor(0.45f, 0.75f, 0.62f) },
	};
	const FLinearColor* Found = Tints.Find(Name);
	return Found ? *Found : FLinearColor::White;
}

UMaterialInterface* UShadowGodsArtSubsystem::ResolveBuilderSurface(FName Surface)
{
	using namespace ShadowGodsArtSubsystemPrivate;
	FString Name = Surface.ToString();
	if (const TCHAR* Remapped = FindRemap(Name))
	{
		if (const TObjectPtr<UMaterialInterface>* Found = TintedSurfaces.Find(Surface))
		{
			return *Found;
		}
		FString Set(Remapped);
		int32 Colon = INDEX_NONE;
		if (Set.FindChar(TEXT(':'), Colon))
		{
			Set.LeftInline(Colon);
		}
		const FString Leaf = FString::Printf(TEXT("MI_%s"), *Set);
		if (LoadCached(FString::Printf(TEXT("%s/Materials/%s.%s"), MountRoot, *Leaf, *Leaf), UMaterialInterface::StaticClass()))
		{
			UMaterialInterface* Result = ResolveBuilderSurface(FName(Remapped));
			TintedSurfaces.Add(Surface, Result);
			return Result;
		}
	}
	FString Base, Tint;
	if (Name.Split(TEXT(":"), &Base, &Tint))
	{
		if (const TObjectPtr<UMaterialInterface>* Found = TintedSurfaces.Find(Surface))
		{
			return *Found;
		}
		UMaterialInterface* Parent = ResolveBuilderSurface(FName(*Base));
		UMaterialInstanceDynamic* Dynamic = Parent ? UMaterialInstanceDynamic::Create(Parent, this) : nullptr;
		// Glows take a brightness instead of a tint: "Glow_Candle:Dim" for big windows that would
		// otherwise blaze, "Glow_Candle:Faint" for the farthest.
		const float Dimming = Tint == TEXT("Dim") ? 0.3f : (Tint == TEXT("Faint") ? 0.1f : 1.f);
		FLinearColor Emissive;
		if (Dynamic && Base.StartsWith(TEXT("Glow_")) && Dimming < 1.f && Parent->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("EmissiveColor")), Emissive))
		{
			Dynamic->SetVectorParameterValue(TEXT("EmissiveColor"), Emissive * Dimming);
		}
		else if (Dynamic)
		{
			ApplyTint(*Dynamic, *Parent, Tint);
		}
		UMaterialInterface* Result = Dynamic ? Dynamic : Parent;
		TintedSurfaces.Add(Surface, Result);
		return Result;
	}
	if (Name.StartsWith(TEXT("Char_")))
	{
		return GetCharacterSurface(FName(*Name.RightChop(5)));
	}
	if (Name == TEXT("Terrain"))
	{
		return GetTerrain();
	}
	if (Name.StartsWith(TEXT("Glow_")))
	{
		return GetGlow(FName(*Name.RightChop(5)));
	}
	return GetSurface(Surface);
}

USkeletalMesh* UShadowGodsArtSubsystem::GetMannequin(bool bFemale)
{
	const TCHAR* Leaf = bFemale ? TEXT("SKM_Quinn_Simple") : TEXT("SKM_Manny_Simple");
	return Cast<USkeletalMesh>(LoadCached(FString::Printf(TEXT("%s/Characters/Mannequins/Meshes/%s.%s"), MountRoot, Leaf, Leaf), USkeletalMesh::StaticClass()));
}

UStaticMesh* UShadowGodsArtSubsystem::GetGearMesh(const FString& Kit, const FString& Name)
{
	return Cast<UStaticMesh>(LoadCached(FString::Printf(TEXT("%s/Meshes/%s/SM_%s.SM_%s"), MountRoot, *Kit, *Name, *Name), UStaticMesh::StaticClass()));
}

USkeletalMesh* UShadowGodsArtSubsystem::GetGarmentBody(bool bFemale)
{
	const TCHAR* Leaf = bFemale ? TEXT("SKM_SGBody_Quinn") : TEXT("SKM_SGBody_Manny");
	return Cast<USkeletalMesh>(LoadCached(FString::Printf(TEXT("%s/Meshes/Garments/%s.%s"), MountRoot, Leaf, Leaf), USkeletalMesh::StaticClass()));
}

USkeletalMesh* UShadowGodsArtSubsystem::GetGarment(bool bFemale, const FString& Name)
{
	const FString Leaf = FString::Printf(TEXT("SKM_Garment_%s_%s"), bFemale ? TEXT("Quinn") : TEXT("Manny"), *Name);
	return Cast<USkeletalMesh>(LoadCached(FString::Printf(TEXT("%s/Meshes/Garments/%s.%s"), MountRoot, *Leaf, *Leaf), USkeletalMesh::StaticClass()));
}

UMaterialInterface* UShadowGodsArtSubsystem::GetFamily(const FString& Family)
{
	const FString Leaf = FString::Printf(TEXT("MI_SGDE_%s"), *Family);
	return Cast<UMaterialInterface>(LoadCached(FString::Printf(TEXT("%s/Materials/%s.%s"), MountRoot, *Leaf, *Leaf), UMaterialInterface::StaticClass()));
}

UClass* UShadowGodsArtSubsystem::GetMannequinAnimClass()
{
	return Cast<UClass>(LoadCached(FString::Printf(TEXT("%s/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"), MountRoot), UClass::StaticClass()));
}

UStaticMesh* UShadowGodsArtSubsystem::GetStaticMesh(const FString& ObjectPath)
{
	return bAvailable ? Cast<UStaticMesh>(LoadCached(ObjectPath, UStaticMesh::StaticClass())) : nullptr;
}

UAnimSequenceBase* UShadowGodsArtSubsystem::GetAnimation(const FString& RelativePath)
{
	FString Leaf;
	if (!RelativePath.Split(TEXT("/"), nullptr, &Leaf, ESearchCase::IgnoreCase, ESearchDir::FromEnd))
	{
		Leaf = RelativePath;
	}
	return Cast<UAnimSequenceBase>(LoadCached(FString::Printf(TEXT("%s/Characters/Mannequins/Anims/%s.%s"), MountRoot, *RelativePath, *Leaf), UAnimSequenceBase::StaticClass()));
}
