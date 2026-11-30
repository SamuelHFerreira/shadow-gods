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
	FString Name = Surface.ToString();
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
			Dynamic->SetVectorParameterValue(TEXT("Color"), NamedTint(Tint));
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
