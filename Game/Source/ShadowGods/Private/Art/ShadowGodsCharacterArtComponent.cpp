#include "Art/ShadowGodsCharacterArtComponent.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Art/ShadowGodsGearKit.h"
#include "Art/ShadowGodsImpactFlash.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "Animation/AnimInstance.h"
#include "AnimationRuntime.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "ShadowGods.h"
#include "ShadowGodsGameplayTags.h"

namespace ShadowGodsCharacterArt
{
	const FName SlotName(TEXT("DefaultSlot"));
	const FName ColorParameter(TEXT("Color"));
	const FName EmissiveParameter(TEXT("EmissiveColor"));

	enum class EMain : uint8 { None, Sword, Mace, Staff, Dagger, GreatBlade, Claws, Spear, Cutlass, Pistol, Flask };
	enum class EOff : uint8 { None, KiteShield, Buckler, Dagger, Claws, Pistol };
	enum class EHead : uint8 { None, GreatHelm, Coif, Hood, Horns, HornedHelm, RustHelm, Bandana, Tricorn, TopHat, Cap, Goggles };

}

using namespace ShadowGodsCharacterArt;

struct UShadowGodsCharacterArtComponent::FLook
{
	bool bFemale = false;
	FVector Scale = FVector(1.f);
	FName Body = TEXT("Metal_DarkSteel");
	FLinearColor BodyTint = FLinearColor::White;
	FName Limbs = TEXT("Leather_Worn");
	FLinearColor LimbTint = FLinearColor::White;
	EMain Main = EMain::None;
	EOff Off = EOff::None;
	EHead Head = EHead::None;
	FName WeaponSurface = TEXT("Metal_DarkSteel");
	FName CasterGlow = TEXT("Glow_Rune");
	FName EyeGlow = NAME_None;
	FName Cloth = TEXT("Cloth_Rough:Dark");
	bool bCaster = false;
	// Silhouette pieces (NAME_None = none).
	FName Chest = NAME_None;
	FName Pauldron = NAME_None;
	float PauldronScale = 1.f;
	FName Robe = NAME_None;
	FName Cloak = NAME_None;
	float CloakLength = 110.f;
	bool bBelt = true;
	/** A gold chain of office across the chest (Galeport's mayor). */
	bool bChain = false;
	/** Hat trim and feather (tricorns), bandana and cap cloth. */
	FName HatTrim = TEXT("Metal_DarkSteel:Gold");
	FName HatCloth = TEXT("Cloth_Rough:Dark");
	/** Lenses on goggles; the pistol's aether vial. */
	FName LensGlow = NAME_None;
};

UShadowGodsCharacterArtComponent::FLook UShadowGodsCharacterArtComponent::MakeLook(FName Archetype, FName Race)
{
	FLook Look;
	const FString Id = Archetype.ToString();
	if (Id == TEXT("Class_Warrior"))
	{
		Look.Body = TEXT("Metal_DarkSteel");
		Look.BodyTint = FLinearColor(1.5f, 1.5f, 1.55f);
		Look.Limbs = TEXT("Leather_Worn");
		Look.LimbTint = FLinearColor(1.2f, 1.15f, 1.1f);
		Look.Main = EMain::Sword;
		Look.Off = EOff::KiteShield;
		Look.Head = EHead::GreatHelm;
		Look.Cloth = TEXT("Wood_Planks:Crimson");
		Look.Chest = TEXT("Metal_DarkSteel");
		Look.Pauldron = TEXT("Metal_DarkSteel");
		Look.Cloak = TEXT("Cloth_Rough:Crimson");
	}
	else if (Id == TEXT("Class_Cleric"))
	{
		Look.bFemale = true;
		Look.Body = TEXT("Cloth_Rough");
		Look.BodyTint = FLinearColor(1.15f, 1.1f, 1.0f);
		Look.Limbs = TEXT("Metal_DarkSteel");
		Look.Main = EMain::Mace;
		Look.Off = EOff::Buckler;
		Look.Head = EHead::Coif;
		Look.Robe = TEXT("Cloth_Rough:Pale");
		Look.Pauldron = TEXT("Metal_DarkSteel");
		Look.PauldronScale = 0.8f;
	}
	else if (Id == TEXT("Class_Sorcerer"))
	{
		Look.bFemale = true;
		Look.Body = TEXT("Cloth_Rough");
		Look.BodyTint = FLinearColor(0.62f, 0.42f, 0.85f);
		Look.Limbs = TEXT("Leather_Worn");
		Look.LimbTint = FLinearColor(0.6f, 0.6f, 0.6f);
		Look.Main = EMain::Staff;
		Look.Head = EHead::Hood;
		Look.Cloth = TEXT("Cloth_Rough:Violet");
		Look.Robe = TEXT("Cloth_Rough:Violet");
		Look.bCaster = true;
	}
	else if (Id == TEXT("Class_Rogue"))
	{
		Look.Body = TEXT("Leather_Worn");
		Look.BodyTint = FLinearColor(1.05f, 1.f, 0.95f);
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.3f, 0.3f, 0.32f);
		Look.Main = EMain::Dagger;
		Look.Off = EOff::Dagger;
		Look.Head = EHead::Hood;
		Look.Cloth = TEXT("Cloth_Rough:Dark");
		Look.Cloak = TEXT("Cloth_Rough:Dark");
		Look.CloakLength = 85.f;
		Look.Pauldron = TEXT("Leather_Worn:Dark");
		Look.PauldronScale = 0.75f;
	}
	else if (Id == TEXT("Enemy_Undead_Wight"))
	{
		Look.Body = TEXT("Bone_Aged");
		Look.BodyTint = FLinearColor(0.85f, 0.82f, 0.74f);
		Look.Limbs = TEXT("Metal_RustIron");
		Look.Main = EMain::Sword;
		Look.WeaponSurface = TEXT("Metal_RustIron");
		Look.Head = EHead::RustHelm;
		Look.EyeGlow = TEXT("Glow_CultFire");
		Look.Scale = FVector(0.95f, 0.95f, 1.02f);
		Look.Pauldron = TEXT("Metal_RustIron");
		Look.Cloak = TEXT("Cloth_Rough:Dark");
		Look.CloakLength = 75.f;
	}
	else if (Id == TEXT("Enemy_Beastkin_Alpha"))
	{
		Look.Body = TEXT("Fur_Coarse");
		Look.BodyTint = FLinearColor(0.8f, 0.62f, 0.45f);
		Look.Limbs = TEXT("Fur_Coarse");
		Look.LimbTint = FLinearColor(0.55f, 0.45f, 0.36f);
		Look.Main = EMain::Claws;
		Look.Off = EOff::Claws;
		Look.Head = EHead::Horns;
		Look.EyeGlow = TEXT("Glow_Ember");
		Look.Scale = FVector(1.08f, 1.08f, 1.f);
		Look.Pauldron = TEXT("Fur_Coarse");
		Look.PauldronScale = 1.6f;
	}
	else if (Id == TEXT("Enemy_Cultist_Warlock"))
	{
		Look.bFemale = true;
		Look.Body = TEXT("Cloth_Rough");
		Look.BodyTint = FLinearColor(0.55f, 0.22f, 0.7f);
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.16f, 0.12f, 0.18f);
		Look.Main = EMain::Staff;
		Look.CasterGlow = TEXT("Glow_CultFire");
		Look.Head = EHead::Hood;
		Look.Cloth = TEXT("Cloth_Rough:Violet");
		Look.EyeGlow = TEXT("Glow_CultFire");
		Look.Robe = TEXT("Cloth_Rough:Violet");
		Look.bCaster = true;
	}
	else if (Id == TEXT("Enemy_Barrow_Warden"))
	{
		Look.Body = TEXT("Metal_RustIron");
		Look.Limbs = TEXT("Metal_DarkSteel");
		Look.LimbTint = FLinearColor(0.7f, 0.7f, 0.75f);
		Look.Main = EMain::GreatBlade;
		Look.WeaponSurface = TEXT("Metal_RustIron");
		Look.Head = EHead::HornedHelm;
		Look.EyeGlow = TEXT("Glow_Ember");
		Look.Chest = TEXT("Metal_RustIron");
		Look.Pauldron = TEXT("Metal_RustIron");
		Look.PauldronScale = 1.3f;
		Look.Cloak = TEXT("Cloth_Rough:Crimson");
		Look.CloakLength = 125.f;
	}
	else if (Id == TEXT("Npc_Herald"))
	{
		Look.Body = TEXT("Cloth_Rough");
		Look.BodyTint = FLinearColor(0.9f, 0.14f, 0.12f);
		Look.Limbs = TEXT("Metal_DarkSteel");
		Look.Main = EMain::Spear;
		Look.Head = EHead::Coif;
		Look.Cloth = TEXT("Cloth_Rough:Crimson");
		Look.Robe = TEXT("Cloth_Rough:Crimson");
		Look.Pauldron = TEXT("Metal_DarkSteel");
		Look.Cloak = TEXT("Cloth_Rough:Dark");
	}
	else if (Id == TEXT("Class_Sailor"))
	{
		// Shirt sleeves, a leather waistcoat, a navy sash and bandana; cutlass and alchemical pistol.
		Look.Body = TEXT("Leather_Worn");
		Look.BodyTint = FLinearColor(1.1f, 0.95f, 0.8f);
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(1.15f, 1.1f, 1.f);
		Look.Main = EMain::Cutlass;
		Look.Off = EOff::Pistol;
		Look.Head = EHead::Bandana;
		Look.HatCloth = TEXT("Cloth_Rough:Navy");
		Look.Cloth = TEXT("Cloth_Rough:Navy");
		Look.LensGlow = TEXT("Glow_Aether");
	}
	else if (Id == TEXT("Class_Captain"))
	{
		// A navy greatcoat with gold epaulettes, a gold-trimmed tricorn.
		Look.Body = TEXT("Cloth_Rough:Navy");
		Look.BodyTint = FLinearColor(0.85f, 0.85f, 0.9f);
		Look.Limbs = TEXT("Leather_Worn:Dark");
		Look.Main = EMain::Cutlass;
		Look.Off = EOff::Pistol;
		Look.Head = EHead::Tricorn;
		Look.HatCloth = TEXT("Cloth_Rough:Dark");
		Look.Cloth = TEXT("Cloth_Rough:Crimson");
		Look.Robe = TEXT("Cloth_Rough:Navy");
		Look.Pauldron = TEXT("Metal_DarkSteel:Gold");
		Look.PauldronScale = 0.7f;
		Look.LensGlow = TEXT("Glow_Aether");
	}
	else if (Id == TEXT("Enemy_SkyPirate"))
	{
		Look.Body = TEXT("Leather_Worn");
		Look.BodyTint = FLinearColor(0.75f, 0.6f, 0.5f);
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.55f, 0.5f, 0.45f);
		Look.Main = EMain::Cutlass;
		Look.WeaponSurface = TEXT("Metal_RustIron");
		Look.Head = EHead::Bandana;
		Look.HatCloth = TEXT("Cloth_Rough:Crimson");
		Look.Cloak = TEXT("Cloth_Rough:Crimson");
		Look.CloakLength = 70.f;
	}
	else if (Id == TEXT("Enemy_PirateGunner"))
	{
		Look.Body = TEXT("Leather_Worn:Dark");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.45f, 0.4f, 0.38f);
		Look.Main = EMain::Pistol;
		Look.Head = EHead::Tricorn;
		Look.HatCloth = TEXT("Cloth_Rough:Dark");
		Look.HatTrim = TEXT("Metal_RustIron");
		Look.LensGlow = TEXT("Glow_Ember");
		Look.Cloak = TEXT("Cloth_Rough:Dark");
		Look.CloakLength = 90.f;
	}
	else if (Id == TEXT("Enemy_Smuggler"))
	{
		Look.Body = TEXT("Leather_Worn:Dark");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.35f, 0.33f, 0.3f);
		Look.Main = EMain::Dagger;
		Look.Head = EHead::Hood;
		Look.Cloth = TEXT("Cloth_Rough:Umber");
		Look.Cloak = TEXT("Cloth_Rough:Umber");
		Look.CloakLength = 80.f;
	}
	else if (Id == TEXT("Enemy_AetherWraith"))
	{
		// A shape of spoiled lift-gas in a scorched alchemist's coat: teal light through the cloth.
		Look.Body = TEXT("Cloth_Rough:Ash");
		Look.BodyTint = FLinearColor(0.45f, 1.1f, 1.05f);
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.3f, 0.75f, 0.75f);
		Look.Main = EMain::Flask;
		Look.CasterGlow = TEXT("Glow_Aether");
		Look.EyeGlow = TEXT("Glow_Aether");
		Look.Head = EHead::Hood;
		Look.Cloth = TEXT("Cloth_Rough:Ash");
		Look.Robe = TEXT("Cloth_Rough:Ash");
		Look.bCaster = true;
		Look.Scale = FVector(0.98f, 0.98f, 1.06f);
	}
	else if (Id == TEXT("Enemy_Duelist"))
	{
		Look.bFemale = true;
		Look.Body = TEXT("Leather_Worn:Crimson");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.9f, 0.85f, 0.8f);
		Look.Main = EMain::Sword;
		Look.Head = EHead::Bandana;
		Look.HatCloth = TEXT("Cloth_Rough:Dark");
		Look.Cloak = TEXT("Cloth_Rough:Crimson");
		Look.CloakLength = 75.f;
		Look.Pauldron = TEXT("Leather_Worn:Dark");
		Look.PauldronScale = 0.7f;
	}
	else if (Id == TEXT("Enemy_PirateLord"))
	{
		Look.bFemale = true;
		Look.Body = TEXT("Cloth_Rough:Dark");
		Look.Limbs = TEXT("Leather_Worn:Dark");
		Look.Main = EMain::Cutlass;
		Look.Off = EOff::Pistol;
		Look.WeaponSurface = TEXT("Metal_DarkSteel");
		Look.Head = EHead::Tricorn;
		Look.HatCloth = TEXT("Cloth_Rough:Dark");
		Look.HatTrim = TEXT("Cloth_Rough:Crimson");
		Look.Cloth = TEXT("Cloth_Rough:Crimson");
		Look.Robe = TEXT("Cloth_Rough:Dark");
		Look.Pauldron = TEXT("Metal_DarkSteel:Gold");
		Look.PauldronScale = 0.85f;
		Look.Cloak = TEXT("Cloth_Rough:Crimson");
		Look.CloakLength = 120.f;
		Look.LensGlow = TEXT("Glow_Ember");
		Look.Scale = FVector(1.05f);
	}
	else if (Id == TEXT("Npc_Mayor"))
	{
		Look.bFemale = true;
		Look.Body = TEXT("Cloth_Rough:Navy");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.3f, 0.28f, 0.3f);
		Look.Head = EHead::TopHat;
		Look.HatCloth = TEXT("Cloth_Rough:Dark");
		Look.Robe = TEXT("Cloth_Rough:Navy");
		Look.Cloak = TEXT("Cloth_Rough:Crimson");
		Look.CloakLength = 125.f;
		Look.bChain = true;
	}
	else if (Id == TEXT("Npc_Harbormaster"))
	{
		Look.Body = TEXT("Leather_Worn:Dark");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.5f, 0.55f, 0.6f);
		Look.Main = EMain::Spear;
		Look.Head = EHead::Cap;
		Look.HatCloth = TEXT("Cloth_Rough:Navy");
		Look.Robe = TEXT("Leather_Worn:Dark");
		Look.Pauldron = TEXT("Leather_Worn");
		Look.PauldronScale = 0.8f;
	}
	else if (Id == TEXT("Npc_Commodore"))
	{
		Look.bFemale = true;
		Look.Body = TEXT("Cloth_Rough:Navy");
		Look.Limbs = TEXT("Leather_Worn:Dark");
		Look.Main = EMain::Cutlass;
		Look.Head = EHead::Tricorn;
		Look.HatCloth = TEXT("Cloth_Rough:Navy");
		Look.Robe = TEXT("Cloth_Rough:Navy");
		Look.Pauldron = TEXT("Metal_DarkSteel:Gold");
		Look.PauldronScale = 0.75f;
		Look.Cloak = TEXT("Cloth_Rough:Navy");
		Look.CloakLength = 130.f;
	}
	else if (Id == TEXT("Npc_Alchemist"))
	{
		Look.Body = TEXT("Cloth_Rough:Ash");
		Look.BodyTint = FLinearColor(1.2f, 1.2f, 1.15f);
		Look.Limbs = TEXT("Leather_Worn:Dark");
		Look.Main = EMain::Flask;
		Look.CasterGlow = TEXT("Glow_Aether");
		Look.Head = EHead::Goggles;
		Look.LensGlow = TEXT("Glow_Aether");
		Look.Robe = TEXT("Cloth_Rough:Ash");
		Look.Chest = TEXT("Leather_Worn");
	}
	else if (Id == TEXT("Npc_Shipwright"))
	{
		Look.bFemale = true;
		Look.Body = TEXT("Cloth_Rough");
		Look.BodyTint = FLinearColor(0.85f, 0.8f, 0.7f);
		Look.Limbs = TEXT("Leather_Worn");
		Look.Main = EMain::Mace;
		Look.WeaponSurface = TEXT("Metal_RustIron");
		Look.Head = EHead::Bandana;
		Look.HatCloth = TEXT("Cloth_Rough:Umber");
		Look.Chest = TEXT("Leather_Worn");
	}
	else if (Id == TEXT("Npc_Shipbroker"))
	{
		// A broker dressed to sell: a teal frock coat, a top hat, a watch chain.
		Look.Body = TEXT("Cloth_Rough:Teal");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.25f, 0.24f, 0.26f);
		Look.Head = EHead::TopHat;
		Look.HatCloth = TEXT("Cloth_Rough:Dark");
		Look.Robe = TEXT("Cloth_Rough:Teal");
		Look.Cloak = TEXT("Cloth_Rough:Navy");
		Look.CloakLength = 110.f;
		Look.bChain = true;
	}
	else if (Id == TEXT("Npc_Dockhand"))
	{
		Look.Body = TEXT("Cloth_Rough:Umber");
		Look.Limbs = TEXT("Leather_Worn");
		Look.Head = EHead::Bandana;
		Look.HatCloth = TEXT("Cloth_Rough:Navy");
		Look.Chest = TEXT("Leather_Worn");
	}
	else if (Id == TEXT("Npc_Chandler"))
	{
		Look.bFemale = true;
		Look.Body = TEXT("Leather_Worn");
		Look.BodyTint = FLinearColor(0.9f, 0.8f, 0.65f);
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.45f, 0.5f, 0.6f);
		Look.Head = EHead::Cap;
		Look.HatCloth = TEXT("Cloth_Rough:Umber");
		Look.Robe = TEXT("Cloth_Rough:Umber");
	}
	else if (Id == TEXT("Npc_Ferryman") || Id == TEXT("Npc_Ferrywoman"))
	{
		Look.bFemale = Id == TEXT("Npc_Ferrywoman");
		Look.Body = TEXT("Leather_Worn");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.5f, 0.5f, 0.55f);
		Look.Head = EHead::Goggles;
		Look.Cloak = TEXT("Cloth_Rough:Umber");
		Look.CloakLength = 100.f;
	}
	else if (Id == TEXT("Npc_Lamplighter"))
	{
		Look.Body = TEXT("Cloth_Rough:Dark");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.4f, 0.38f, 0.35f);
		Look.Main = EMain::Staff;
		Look.CasterGlow = TEXT("Glow_Aether");
		Look.Head = EHead::Hood;
		Look.Cloth = TEXT("Cloth_Rough:Dark");
		Look.Robe = TEXT("Cloth_Rough:Dark");
		Look.Scale = FVector(1.f, 1.f, 0.96f);
	}
	else if (Id == TEXT("Npc_Cartographer"))
	{
		Look.bFemale = true;
		Look.Body = TEXT("Cloth_Rough:Moss");
		Look.Limbs = TEXT("Leather_Worn");
		Look.Head = EHead::Goggles;
		Look.Robe = TEXT("Cloth_Rough:Moss");
		Look.Cloak = TEXT("Cloth_Rough:Umber");
		Look.CloakLength = 95.f;
	}
	else if (Id == TEXT("Npc_Innkeeper"))
	{
		Look.bFemale = true;
		Look.Body = TEXT("Cloth_Rough:Crimson");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.9f, 0.85f, 0.8f);
		Look.Robe = TEXT("Cloth_Rough:Pale");
		Look.Head = EHead::Bandana;
		Look.HatCloth = TEXT("Cloth_Rough:Pale");
	}
	else if (Id == TEXT("Npc_Tollwarden"))
	{
		Look.Body = TEXT("Cloth_Rough:Navy");
		Look.Limbs = TEXT("Leather_Worn:Dark");
		Look.Main = EMain::Spear;
		Look.Head = EHead::Cap;
		Look.HatCloth = TEXT("Cloth_Rough:Navy");
		Look.Pauldron = TEXT("Metal_DarkSteel:Gold");
		Look.PauldronScale = 0.7f;
		Look.Robe = TEXT("Cloth_Rough:Navy");
	}
	else if (Id == TEXT("Npc_Trader"))
	{
		Look.Body = TEXT("Leather_Worn");
		Look.BodyTint = FLinearColor(0.85f, 0.75f, 0.6f);
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.6f, 0.46f, 0.32f);
		Look.Head = EHead::Hood;
		Look.Cloth = TEXT("Cloth_Rough:Umber");
		Look.Robe = TEXT("Cloth_Rough:Umber");
	}

	const FString RaceId = Race.ToString();
	if (RaceId == TEXT("Race_Dwarf"))
	{
		Look.Scale *= FVector(1.12f, 1.12f, 0.82f);
	}
	else if (RaceId == TEXT("Race_Halfling"))
	{
		Look.Scale *= 0.74f;
	}
	else if (RaceId == TEXT("Race_Elf"))
	{
		Look.Scale *= FVector(0.97f, 0.97f, 1.05f);
	}
	return Look;
}

UShadowGodsCharacterArtComponent::UShadowGodsCharacterArtComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UShadowGodsCharacterArtComponent* UShadowGodsCharacterArtComponent::AddTo(AShadowGodsCharacterBase* InCharacter)
{
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(InCharacter);
	if (!InCharacter || !Art || !Art->IsAvailable() || InCharacter->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}
	UShadowGodsCharacterArtComponent* Component = NewObject<UShadowGodsCharacterArtComponent>(InCharacter, TEXT("CharacterArt"));
	Component->Character = InCharacter;
	Component->TargetMesh = InCharacter->GetMesh();
	Component->FigureHalfHeight = InCharacter->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	Component->RegisterComponent();
	InCharacter->OnHitFeedback.AddUObject(Component, &UShadowGodsCharacterArtComponent::HandleHitFeedback);
	return Component;
}

UShadowGodsCharacterArtComponent* UShadowGodsCharacterArtComponent::AddToFigure(AActor* Owner, USceneComponent* Parent, float HalfHeight, FName Archetype)
{
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(Owner);
	if (!Owner || !Parent || !Art || !Art->IsAvailable() || Owner->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}
	USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(Owner, TEXT("ArtFigure"));
	Mesh->SetupAttachment(Parent);
	Mesh->RegisterComponent();
	UShadowGodsCharacterArtComponent* Component = NewObject<UShadowGodsCharacterArtComponent>(Owner, TEXT("CharacterArt"));
	Component->TargetMesh = Mesh;
	Component->FixedArchetype = Archetype;
	Component->FigureHalfHeight = HalfHeight;
	Component->RegisterComponent();
	Component->TryDress();
	return Component;
}

bool UShadowGodsCharacterArtComponent::TryDress()
{
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(GetOwner());
	USkeletalMeshComponent* Mesh = TargetMesh;
	if (!Art || !Mesh)
	{
		return false;
	}

	FName Archetype = FixedArchetype;
	FName Race;
	if (const AShadowGodsCharacterBase* Owner = Character.Get())
	{
		Archetype = Owner->GetArtArchetype();
		Race = Owner->GetArtRace();
	}
	if (Archetype.IsNone())
	{
		return false; // a player whose class hasn't replicated yet
	}

	const FLook Look = MakeLook(Archetype, Race);
	if (TryDressKit(Look, Archetype, Race))
	{
		bCaster = Look.bCaster;
		bKitDressed = true;
		DressedArchetype = Archetype;
		bDressed = true;
		return true;
	}
	USkeletalMesh* Skeletal = Art->GetMannequin(Look.bFemale);
	UClass* AnimClass = Art->GetMannequinAnimClass();
	if (!Skeletal || !AnimClass)
	{
		return false;
	}

	Mesh->SetSkeletalMeshAsset(Skeletal);
	Mesh->SetAnimInstanceClass(AnimClass);
	Mesh->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -FigureHalfHeight), FRotator(0.f, -90.f, 0.f));
	Mesh->SetRelativeScale3D(Look.Scale);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetVisibility(true);
	Mesh->bCastDynamicShadow = true;
	if (UAnimInstance* Instance = Mesh->GetAnimInstance())
	{
		// Gameplay drives movement; animations stay in place.
		Instance->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	}

	// "Cloth_Rough:Navy" on the body reads as the surface with the named tint folded into the colour.
	auto SplitTint = [](FName Surface, const FLinearColor& Tint, FLinearColor& OutTint)
	{
		FString Base, Suffix;
		if (Surface.ToString().Split(TEXT(":"), &Base, &Suffix))
		{
			OutTint = Tint * UShadowGodsArtSubsystem::NamedTint(Suffix);
			return FName(*Base);
		}
		OutTint = Tint;
		return Surface;
	};
	FLinearColor BodyColor, LimbColor;
	const FName BodySurface = SplitTint(Look.Body, Look.BodyTint, BodyColor);
	const FName LimbSurface = SplitTint(Look.Limbs, Look.LimbTint, LimbColor);

	BodyMaterials.Reset();
	for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
	{
		const bool bBody = Slot == 0;
		if (UMaterialInstanceDynamic* Material = Mesh->CreateDynamicMaterialInstance(Slot, Art->GetCharacterSurface(bBody ? BodySurface : LimbSurface)))
		{
			Material->SetVectorParameterValue(ColorParameter, bBody ? BodyColor : LimbColor);
			BodyMaterials.Add(Material);
		}
	}

	bCaster = Look.bCaster;
	BaseBodyTint = BodyColor;
	BuildGear(Look);
	DressedArchetype = Archetype;
	bDressed = true;
	return true;
}

void UShadowGodsCharacterArtComponent::Undress()
{
	for (UPrimitiveComponent* Piece : Gear)
	{
		if (Piece)
		{
			Piece->DestroyComponent();
		}
	}
	Gear.Reset();
	for (USkeletalMeshComponent* Garment : Garments)
	{
		if (Garment)
		{
			Garment->DestroyComponent();
		}
	}
	Garments.Reset();
	KitPieces.Reset();
	KitPhase2.Reset();
	BodyBaseColors.Reset();
	if (TargetMesh)
	{
		for (int32 LOD = 0; LOD < TargetMesh->GetNumLODs(); ++LOD)
		{
			TargetMesh->ShowAllMaterialSections(LOD);
		}
		if (bHeadBoneHidden)
		{
			TargetMesh->UnHideBoneByName(TEXT("head"));
		}
	}
	bHeadBoneHidden = false;
	bKitDressed = false;
	ShieldPiece = nullptr;
	ShieldMaterials.Reset();
	WeaponMaterials.Reset();
	BodyMaterials.Reset();
	DressedArchetype = NAME_None;
	bDressed = false;
}

UProceduralMeshComponent* UShadowGodsCharacterArtComponent::AttachGear(FShadowGodsMeshBuilder& Builder, FName Bone, const FTransform& Offset, bool bTracksGlow)
{
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(GetOwner());
	if (!Art || Builder.IsEmpty() || !TargetMesh)
	{
		return nullptr;
	}
	UProceduralMeshComponent* Piece = NewObject<UProceduralMeshComponent>(GetOwner());
	Piece->SetupAttachment(TargetMesh, Bone);
	Piece->SetRelativeTransform(Offset);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece->SetCanEverAffectNavigation(false);
	Piece->RegisterComponent();
	Builder.Commit(Piece, [Art](FName Surface) { return Art->ResolveBuilderSurface(Surface); });
	if (bTracksGlow)
	{
		for (int32 Section = 0; Section < Piece->GetNumSections(); ++Section)
		{
			if (UMaterialInstanceDynamic* Material = Piece->CreateDynamicMaterialInstance(Section))
			{
				WeaponMaterials.Add(Material);
			}
		}
	}
	Gear.Add(Piece);
	return Piece;
}

void UShadowGodsCharacterArtComponent::BuildGear(const FLook& Look)
{
	USkeletalMesh* Skeletal = TargetMesh ? TargetMesh->GetSkeletalMeshAsset() : nullptr;
	if (!Skeletal)
	{
		return;
	}
	const FName Grip(TEXT("Leather_Worn:Dark"));
	const FName Weapon = Look.WeaponSurface;

	// Every piece is placed from the skeleton's reference pose - knuckles, fingers, the face's
	// direction - so nothing depends on how each bone's axes happen to be oriented.
	const FReferenceSkeleton& Ref = Skeletal->GetRefSkeleton();
	auto BoneTransform = [&Ref](const FString& Bone, FTransform& Out)
	{
		const int32 Index = Ref.FindBoneIndex(FName(*Bone));
		if (Index == INDEX_NONE)
		{
			return false;
		}
		Out = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Index);
		return true;
	};
	auto Location = [&BoneTransform](const FString& Bone)
	{
		FTransform Transform;
		return BoneTransform(Bone, Transform) ? Transform.GetLocation() : FVector::ZeroVector;
	};
	// Attaches Builder to Bone so its local frame (X forward, Z up) lands at LocationCS with those axes.
	auto Mount = [&](FShadowGodsMeshBuilder& Builder, const FString& Bone, const FVector& LocationCS, const FVector& ForwardCS, const FVector& UpCS, bool bGlow) -> UProceduralMeshComponent*
	{
		FTransform BoneCS;
		if (Builder.IsEmpty() || !BoneTransform(Bone, BoneCS))
		{
			return nullptr;
		}
		const FTransform FrameCS(FRotationMatrix::MakeFromXZ(ForwardCS, UpCS).ToQuat(), LocationCS);
		return AttachGear(Builder, FName(*Bone), FrameCS.GetRelativeTransform(BoneCS), bGlow);
	};

	// The mannequin faces +Y in its own space.
	const FVector Forward(0.f, 1.f, 0.f);
	const FVector Up(0.f, 0.f, 1.f);

	struct FHand
	{
		FVector Wrist, Grip, Finger, Knuckle, Back;
	};
	auto MakeHand = [&Location](bool bRight)
	{
		const FString Side = bRight ? TEXT("_r") : TEXT("_l");
		const FVector Middle = Location(TEXT("middle_01") + Side);
		FHand Hand;
		Hand.Wrist = Location(TEXT("hand") + Side);
		Hand.Finger = (Middle - Hand.Wrist).GetSafeNormal();
		Hand.Knuckle = (Location(TEXT("index_01") + Side) - Location(TEXT("pinky_01") + Side)).GetSafeNormal();
		// The back of the hand; the two sides mirror each other.
		Hand.Back = FVector::CrossProduct(Hand.Knuckle, Hand.Finger).GetSafeNormal() * (bRight ? 1.f : -1.f);
		Hand.Grip = Hand.Wrist + (Middle - Hand.Wrist) * 0.8f - Hand.Back * 2.5f;
		return Hand;
	};
	const FHand Right = MakeHand(true);
	const FHand Left = MakeHand(false);

	// A sabre in the grip frame (+Z along the blade, flats facing X): the edge on -Y, a gentle
	// backward sweep toward the tip, a shell guard and a knuckle bow over the fist.
	auto AddCutlass = [&](FShadowGodsMeshBuilder& B)
	{
		const FTransform Plane(FMatrix(FVector(0.f, 1.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(1.f, 0.f, 0.f), FVector::ZeroVector));
		B.SetTransform(Plane);
		const int32 Segments = 6;
		const float Base = 10.f;
		const float Length = 70.f;
		auto Spine = [&](float T) { return 10.f * T * T; };
		auto Width = [&](float T) { return FMath::Lerp(4.4f, 5.2f, T); }; // cutlasses broaden toward the tip
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			const float T0 = static_cast<float>(Segment) / Segments;
			const float T1 = static_cast<float>(Segment + 1) / Segments;
			const float Z0 = Base + Length * T0;
			const float Z1 = Base + Length * T1;
			if (Segment == Segments - 1)
			{
				// The clipped point: the edge sweeps up to meet the spine.
				B.AddExtrudedPolygon(Weapon, { FVector2D(Spine(T0) - Width(T0), Z0), FVector2D(Spine(T0) + 1.2f, Z0), FVector2D(Spine(T1) + 1.f, Z1 + 3.f) }, 1.4f, 0.f);
			}
			else
			{
				B.AddExtrudedPolygon(Weapon, { FVector2D(Spine(T0) - Width(T0), Z0), FVector2D(Spine(T0) + 1.2f, Z0), FVector2D(Spine(T1) + 1.2f, Z1), FVector2D(Spine(T1) - Width(T1), Z1) }, 1.4f, 0.f);
			}
		}
		B.ResetTransform();
		const FName Brass(TEXT("Metal_DarkSteel:Gold"));
		B.AddBlob(Brass, FVector(0.f, -1.5f, Base - 0.5f), FVector(4.f, 6.5f, 1.6f), 1, 0.f, 1.f);
		B.AddTube(Brass, { FVector(0.f, -6.5f, Base - 0.5f), FVector(0.f, -9.f, 3.f), FVector(0.f, -8.5f, -5.f), FVector(0.f, -3.f, -10.5f) }, { 1.f, 0.9f, 0.9f, 1.f }, 6, true);
		B.AddBeam(Brass, FVector(0.f, 0.f, Base - 0.5f), FVector(0.f, 5.f, Base + 1.5f), 1.4f);
		B.AddBeam(Grip, FVector(0.f, 0.f, -9.5f), FVector(0.f, 0.f, Base - 1.5f), 3.2f);
		B.AddBlob(Brass, FVector(0.f, 0.f, -11.f), FVector(2.2f, 2.2f, 2.f), 1, 0.f, 1.f);
	};
	// An alchemical flintlock in the grip frame: the grip along Z, the barrel along -Y (out past the
	// knuckles), a glass aether cell glowing on top of the lock.
	auto AddPistol = [&](FShadowGodsMeshBuilder& B)
	{
		const FName Brass(TEXT("Metal_DarkSteel:Gold"));
		const FName Cell = Look.LensGlow.IsNone() ? FName(TEXT("Glow_Aether")) : Look.LensGlow;
		B.AddBeam(TEXT("Wood_Planks:Dark"), FVector(0.f, 2.f, -8.f), FVector(0.f, 0.f, 7.f), 3.4f, 2.6f);
		B.AddBlob(Brass, FVector(0.f, 2.6f, -9.f), FVector(2.f, 2.6f, 1.6f), 1, 0.f, 1.f);
		B.AddBox(TEXT("Wood_Planks:Dark"), FVector(0.f, -3.f, 8.f), FVector(1.7f, 6.f, 2.f));
		B.AddTube(TEXT("Metal_DarkSteel"), { FVector(0.f, 2.f, 10.5f), FVector(0.f, -25.f, 10.5f) }, { 1.5f, 1.3f }, 8, true);
		for (const float Y : { -4.f, -14.f, -24.f })
		{
			B.AddTube(Brass, { FVector(0.f, Y + 0.6f, 10.5f), FVector(0.f, Y - 0.6f, 10.5f) }, { 1.9f, 1.9f }, 8, true);
		}
		B.AddBox(Brass, FVector(0.f, 3.5f, 11.5f), FVector(1.f, 2.5f, 1.8f));
		B.AddBeam(TEXT("Metal_DarkSteel"), FVector(0.f, 5.5f, 11.f), FVector(0.f, 6.5f, 15.f), 0.9f);
		B.AddBlob(Cell, FVector(0.f, -7.f, 13.3f), FVector(1.3f, 4.f, 1.4f), 1, 0.f, 1.f);
		B.AddTube(Brass, { FVector(0.f, -2.5f, 12.3f), FVector(0.f, -2.5f, 14.4f), FVector(0.f, -11.5f, 14.4f), FVector(0.f, -11.5f, 12.3f) }, { 0.4f, 0.4f, 0.4f, 0.4f }, 4, false);
		B.AddTube(TEXT("Metal_DarkSteel"), { FVector(0.f, -1.f, 7.f), FVector(0.f, -3.5f, 3.f), FVector(0.f, 0.f, 1.f) }, { 0.45f, 0.45f, 0.45f }, 4, true);
	};

	auto MainHand = [&](FShadowGodsMeshBuilder& B)
	{
		// Grip at the origin, the weapon along +Z.
		switch (Look.Main)
		{
		case EMain::Sword:
		case EMain::GreatBlade:
		case EMain::Dagger:
		{
			const bool bGreat = Look.Main == EMain::GreatBlade;
			const bool bDagger = Look.Main == EMain::Dagger;
			const float Length = bGreat ? 150.f : (bDagger ? 32.f : 92.f);
			const float Width = bGreat ? 15.f : (bDagger ? 4.5f : 7.f);
			B.SetTransform(FTransform(FRotator(180.f, 0.f, 0.f), FVector(0.f, 0.f, Width * 0.4f + Length * 0.1f)));
			B.AddBlade(Weapon, Grip, Length, Width, Length);
			B.ResetTransform();
			break;
		}
		case EMain::Mace:
			B.AddBeam(TEXT("Wood_Planks:Dark"), FVector(0.f, 0.f, -16.f), FVector(0.f, 0.f, 42.f), 3.6f);
			B.AddBlob(Weapon, FVector(0.f, 0.f, 50.f), FVector(7.f, 7.f, 9.f), 1, 0.05f, 2.f);
			for (int32 Flange = 0; Flange < 6; ++Flange)
			{
				const float Angle = 60.f * Flange;
				B.AddOrientedBox(Weapon, FVector(FMath::Cos(FMath::DegreesToRadians(Angle)) * 8.f, FMath::Sin(FMath::DegreesToRadians(Angle)) * 8.f, 50.f), FRotator(0.f, Angle, 0.f), FVector(5.f, 1.2f, 10.f));
			}
			B.AddBlob(Weapon, FVector(0.f, 0.f, -19.f), FVector(3.f), 1, 0.f, 1.f);
			break;
		case EMain::Staff:
		case EMain::Spear:
		{
			const bool bSpear = Look.Main == EMain::Spear;
			B.AddTube(TEXT("Wood_Bark"), { FVector(0.f, 0.f, -85.f), FVector(1.5f, 0.f, 20.f), FVector(-1.f, 0.f, 110.f) }, { 2.4f, 2.6f, 2.8f }, 7, true);
			if (bSpear)
			{
				B.SetTransform(FTransform(FRotator(180.f, 0.f, 0.f), FVector(0.f, 0.f, 112.f + 40.f)));
				B.AddExtrudedPolygon(Weapon, { FVector2D(0.f, -42.f), FVector2D(6.f, -6.f), FVector2D(0.f, 0.f), FVector2D(-6.f, -6.f) }, 2.f, 1.f);
				B.ResetTransform();
				B.AddBox(Look.Cloth, FVector(0.f, 9.f, 98.f), FVector(0.8f, 9.f, 12.f));
			}
			else
			{
				for (int32 Prong = 0; Prong < 3; ++Prong)
				{
					const float Angle = 2.f * PI * Prong / 3;
					const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
					B.AddCone(TEXT("Metal_RustIron"), FVector(0.f, 0.f, 108.f) + Out * 3.f, FVector(0.f, 0.f, 128.f) + Out * 8.f, 1.6f, 5);
				}
				B.AddBlob(Look.CasterGlow, FVector(0.f, 0.f, 122.f), FVector(4.5f, 4.5f, 7.f), 1, 0.15f, 3.f);
			}
			break;
		}
		case EMain::Claws:
			for (int32 Claw = -1; Claw <= 1; ++Claw)
			{
				B.AddCone(TEXT("Bone_Aged"), FVector(0.f, Claw * 3.5f, 4.f), FVector(4.f, Claw * 5.f, 24.f), 1.6f, 5);
			}
			break;
		case EMain::Cutlass:
			AddCutlass(B);
			break;
		case EMain::Pistol:
			AddPistol(B);
			break;
		case EMain::Flask:
			// Held by the neck: a caged glass bulb of glowing aether below a brass collar.
			B.AddCylinder(TEXT("Metal_DarkSteel:Gold"), FVector(0.f, 0.f, -4.f), 2.2f, 2.f, 9.f, 10, true, true);
			B.AddBlob(Look.CasterGlow, FVector(0.f, 0.f, 13.f), FVector(6.5f, 6.5f, 7.5f), 2, 0.f, 1.f);
			for (int32 Strap = 0; Strap < 4; ++Strap)
			{
				const float Angle = HALF_PI * Strap;
				const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
				B.AddTube(TEXT("Metal_DarkSteel:Gold"), { FVector(0.f, 0.f, 5.f) + Out * 2.5f, FVector(0.f, 0.f, 10.f) + Out * 7.f, FVector(0.f, 0.f, 17.f) + Out * 6.4f, FVector(0.f, 0.f, 21.2f) }, { 0.5f, 0.5f, 0.5f, 0.5f }, 4, true);
			}
			B.AddBlob(TEXT("Wood_Planks:Dark"), FVector(0.f, 0.f, -5.f), FVector(1.8f, 1.8f, 1.5f), 1, 0.f, 1.f);
			break;
		default:
			break;
		}
	};

	if (Look.Main != EMain::None)
	{
		// Blades leave the fist past the index knuckle, flats facing out; staves run along the forearm.
		FShadowGodsMeshBuilder Builder(1);
		MainHand(Builder);
		const bool bPole = Look.Main == EMain::Staff || Look.Main == EMain::Spear;
		if (Look.Main == EMain::Claws)
		{
			Mount(Builder, TEXT("hand_r"), Right.Wrist + Right.Finger * 9.f, Right.Back, Right.Finger, true);
		}
		else
		{
			Mount(Builder, TEXT("hand_r"), Right.Grip, Right.Back, bPole ? -Right.Finger : Right.Knuckle, true);
		}
	}

	{
		FShadowGodsMeshBuilder Builder(2);
		switch (Look.Off)
		{
		case EOff::KiteShield:
		{
			// Face along +X, outline in the Y-Z plane.
			const FTransform Plane(FMatrix(FVector(0.f, 1.f, 0.f), FVector(0.f, 0.f, 1.f), FVector(1.f, 0.f, 0.f), FVector::ZeroVector));
			Builder.SetTransform(Plane);
			const TArray<FVector2D> Kite = { FVector2D(0.f, 46.f), FVector2D(26.f, 34.f), FVector2D(24.f, -6.f), FVector2D(0.f, -52.f), FVector2D(-24.f, -6.f), FVector2D(-26.f, 34.f) };
			Builder.AddExtrudedPolygon(Look.Cloth, Kite, 4.f, 2.f);
			Builder.ResetTransform();
			TArray<FVector> Rim;
			TArray<float> Radii;
			for (int32 Point = 0; Point <= Kite.Num(); ++Point)
			{
				const FVector2D& Corner = Kite[Point % Kite.Num()];
				Rim.Add(FVector(2.2f, Corner.X, Corner.Y));
				Radii.Add(1.6f);
			}
			Builder.AddTube(TEXT("Metal_DarkSteel"), Rim, Radii, 5, false);
			Builder.AddBlob(TEXT("Metal_DarkSteel:Gold"), FVector(3.f, 0.f, 14.f), FVector(3.f, 7.f, 7.f), 1, 0.f, 1.f);
			if (UProceduralMeshComponent* Shield = Mount(Builder, TEXT("hand_l"), Left.Wrist - Left.Finger * 12.f + Left.Back * 7.f, Left.Back, -Left.Finger, false))
			{
				ShieldPiece = Shield;
				ShieldRest = Shield->GetRelativeTransform();
				for (int32 Section = 0; Section < Shield->GetNumSections(); ++Section)
				{
					ShieldMaterials.Add(Shield->CreateDynamicMaterialInstance(Section));
				}
			}
			break;
		}
		case EOff::Buckler:
		{
			Builder.SetTransform(FTransform(FRotator(90.f, 0.f, 0.f), FVector::ZeroVector));
			Builder.AddCylinder(TEXT("Metal_DarkSteel"), FVector(0.f, 0.f, -2.f), 25.f, 23.f, 4.f, 18, true, true);
			Builder.AddBlob(TEXT("Metal_DarkSteel:Gold"), FVector(0.f, 0.f, 2.f), FVector(6.f, 6.f, 4.f), 1, 0.f, 1.f);
			Builder.ResetTransform();
			if (UProceduralMeshComponent* Shield = Mount(Builder, TEXT("hand_l"), Left.Wrist - Left.Finger * 8.f + Left.Back * 6.f, Left.Back, -Left.Finger, false))
			{
				ShieldPiece = Shield;
				ShieldRest = Shield->GetRelativeTransform();
				for (int32 Section = 0; Section < Shield->GetNumSections(); ++Section)
				{
					ShieldMaterials.Add(Shield->CreateDynamicMaterialInstance(Section));
				}
			}
			break;
		}
		case EOff::Dagger:
			Builder.SetTransform(FTransform(FRotator(180.f, 0.f, 0.f), FVector(0.f, 0.f, 4.5f * 0.4f + 3.2f)));
			Builder.AddBlade(Weapon, Grip, 30.f, 4.5f, 30.f);
			Builder.ResetTransform();
			Mount(Builder, TEXT("hand_l"), Left.Grip, Left.Back, Left.Knuckle, true);
			break;
		case EOff::Claws:
			for (int32 Claw = -1; Claw <= 1; ++Claw)
			{
				Builder.AddCone(TEXT("Bone_Aged"), FVector(0.f, Claw * 3.5f, 4.f), FVector(4.f, Claw * 5.f, 24.f), 1.6f, 5);
			}
			Mount(Builder, TEXT("hand_l"), Left.Wrist + Left.Finger * 9.f, Left.Back, Left.Finger, true);
			break;
		case EOff::Pistol:
			// The left hand's frame is mirrored: flip the forward axis so the barrel leaves past the knuckles.
			AddPistol(Builder);
			Mount(Builder, TEXT("hand_l"), Left.Grip, -Left.Back, Left.Knuckle, true);
			break;
		default:
			break;
		}
	}

	{
		FShadowGodsMeshBuilder Builder(3);
		// Head frame: +Z up out of the crown, +X forward (the face).
		switch (Look.Head)
		{
		case EHead::GreatHelm:
			Builder.AddBlob(TEXT("Metal_DarkSteel"), FVector(1.f, 0.f, 6.f), FVector(13.5f, 12.5f, 15.f), 2, 0.f, 1.f, -0.62f);
			Builder.AddBox(TEXT("Stone_Rock:Void"), FVector(12.8f, 0.f, 3.f), FVector(1.5f, 9.f, 1.2f));
			Builder.AddBox(TEXT("Metal_DarkSteel"), FVector(13.5f, 0.f, -1.f), FVector(1.2f, 1.2f, 7.f));
			Builder.AddBeam(TEXT("Cloth_Rough:Crimson"), FVector(-2.f, 0.f, 21.f), FVector(-15.f, 0.f, 13.f), 2.f, 6.f);
			break;
		case EHead::Coif:
			Builder.AddBlob(TEXT("Metal_DarkSteel"), FVector(-2.f, 0.f, 5.f), FVector(12.5f, 12.f, 13.5f), 2, 0.f, 1.f, -0.55f);
			break;
		case EHead::Hood:
			Builder.AddBlob(Look.Cloth, FVector(-5.5f, 0.f, 4.f), FVector(15.f, 14.5f, 17.f), 2, 0.06f, 2.f, -0.85f);
			Builder.AddCone(Look.Cloth, FVector(-13.f, 0.f, 13.f), FVector(-30.f, 0.f, 0.f), 8.f, 8);
			break;
		case EHead::RustHelm:
			Builder.AddBlob(TEXT("Metal_RustIron"), FVector(-1.f, 0.f, 8.f), FVector(12.f, 11.5f, 10.f), 2, 0.04f, 2.f, -0.1f);
			Builder.AddCylinder(TEXT("Metal_RustIron"), FVector(-1.f, 0.f, 6.f), 14.f, 14.f, 1.5f, 14, true, true);
			break;
		case EHead::HornedHelm:
			Builder.AddBlob(TEXT("Metal_RustIron"), FVector(1.f, 0.f, 6.f), FVector(14.f, 13.f, 15.f), 2, 0.04f, 2.f, -0.62f);
			Builder.AddBox(TEXT("Stone_Rock:Void"), FVector(13.3f, 0.f, 3.f), FVector(1.5f, 9.f, 1.5f));
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Builder.AddTube(TEXT("Bone_Aged"), { FVector(0.f, Side * 11.f, 14.f), FVector(-2.f, Side * 26.f, 22.f), FVector(4.f, Side * 34.f, 40.f), FVector(12.f, Side * 30.f, 54.f) }, { 3.8f, 3.f, 2.f, 0.6f }, 7, true);
			}
			break;
		case EHead::Horns:
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Builder.AddTube(TEXT("Bone_Aged"), { FVector(2.f, Side * 7.f, 16.f), FVector(-6.f, Side * 18.f, 26.f), FVector(-18.f, Side * 22.f, 30.f), FVector(-26.f, Side * 16.f, 40.f) }, { 3.2f, 2.6f, 1.6f, 0.5f }, 7, true);
			}
			break;
		case EHead::Bandana:
			// A cloth cap knotted at the back of the head, two tails hanging behind.
			Builder.AddBlob(Look.HatCloth, FVector(-1.f, 0.f, 7.5f), FVector(11.8f, 11.3f, 10.5f), 2, 0.03f, 2.f, -0.15f);
			Builder.AddBlob(Look.HatCloth, FVector(-11.5f, 0.f, 8.5f), FVector(3.f, 3.6f, 2.8f), 1, 0.05f, 2.f);
			Builder.AddBeam(Look.HatCloth, FVector(-12.f, 1.5f, 7.f), FVector(-16.f, 4.5f, -6.f), 0.8f, 3.6f);
			Builder.AddBeam(Look.HatCloth, FVector(-12.f, -1.5f, 7.f), FVector(-15.f, -3.5f, -9.f), 0.8f, 3.2f);
			break;
		case EHead::Tricorn:
		{
			// The brim turned up on three sides into a triangle, point at the front, trimmed.
			const FVector Crown(-1.f, 0.f, 11.f);
			Builder.AddBlob(Look.HatCloth, Crown + FVector(0.f, 0.f, 4.f), FVector(10.8f, 10.3f, 8.f), 2, 0.f, 1.f, -0.35f);
			Builder.AddCylinder(Look.HatCloth, Crown, 23.f, 23.f, 1.2f, 3, true, true);
			// The turned-up brim: walls flaring out and up, highest at the back corners.
			Builder.AddCylinder(Look.HatCloth, Crown + FVector(0.f, 0.f, 1.f), 23.f, 29.f, 14.f, 3, false, false);
			TArray<FVector> Trim;
			TArray<float> Radii;
			for (int32 Corner = 0; Corner <= 3; ++Corner)
			{
				const float Angle = 2.f * PI * Corner / 3;
				Trim.Add(Crown + FVector(FMath::Cos(Angle) * 29.f, FMath::Sin(Angle) * 29.f, 15.f));
				Radii.Add(0.9f);
			}
			Builder.AddTube(Look.HatTrim, Trim, Radii, 5, false);
			Builder.AddBlob(Look.HatTrim, Crown + FVector(27.f, 0.f, 15.f), FVector(1.8f), 1, 0.f, 1.f);
			break;
		}
		case EHead::TopHat:
			Builder.AddCylinder(Look.HatCloth, FVector(-1.f, 0.f, 13.f), 17.f, 17.f, 1.2f, 22, true, true);
			Builder.AddCylinder(Look.HatCloth, FVector(-1.f, 0.f, 13.5f), 10.6f, 11.2f, 19.f, 18, false, true);
			Builder.AddCylinder(Look.HatTrim, FVector(-1.f, 0.f, 14.f), 10.9f, 11.f, 3.f, 18, false, false);
			break;
		case EHead::Cap:
			Builder.AddBlob(Look.HatCloth, FVector(-1.f, 0.f, 13.f), FVector(12.5f, 12.f, 6.5f), 2, 0.f, 1.f, -0.35f);
			Builder.AddCylinder(Look.HatCloth, FVector(-1.f, 0.f, 8.5f), 11.2f, 11.4f, 4.f, 18, false, false);
			Builder.AddBlob(TEXT("Leather_Worn:Dark"), FVector(9.5f, 0.f, 9.f), FVector(6.f, 9.f, 0.9f), 1, 0.f, 1.f);
			Builder.AddBlob(Look.HatTrim, FVector(10.8f, 0.f, 11.5f), FVector(0.8f, 1.6f, 1.4f), 1, 0.f, 1.f);
			break;
		case EHead::Goggles:
		{
			// A leather aviator's cap, goggles pushed up onto the brow.
			Builder.AddBlob(TEXT("Leather_Worn"), FVector(-1.5f, 0.f, 7.f), FVector(11.9f, 11.4f, 11.f), 2, 0.02f, 2.f, -0.1f);
			TArray<FVector> Strap;
			TArray<float> Radii;
			for (int32 Step = 0; Step <= 20; ++Step)
			{
				const float Angle = 2.f * PI * Step / 20;
				Strap.Add(FVector(-1.5f + FMath::Cos(Angle) * 12.1f, FMath::Sin(Angle) * 11.6f, 11.f - FMath::Cos(Angle) * 1.5f));
				Radii.Add(0.9f);
			}
			Builder.AddTube(TEXT("Leather_Worn:Dark"), Strap, Radii, 4, false);
			const FName Lens = Look.LensGlow.IsNone() ? FName(TEXT("Stone_Rock:Void")) : Look.LensGlow;
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Builder.AddTube(TEXT("Metal_DarkSteel:Gold"), { FVector(9.f, Side * 4.3f, 12.f), FVector(13.f, Side * 4.5f, 13.f) }, { 3.f, 2.9f }, 10, true);
				Builder.AddBlob(Lens, FVector(13.3f, Side * 4.5f, 13.1f), FVector(0.6f, 2.3f, 2.3f), 1, 0.f, 1.f);
			}
			break;
		}
		default:
			break;
		}
		if (!Look.EyeGlow.IsNone())
		{
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Builder.AddBlob(Look.EyeGlow, FVector(10.5f, Side * 3.6f, 2.5f), FVector(1.3f), 1, 0.f, 1.f);
			}
		}
		Mount(Builder, TEXT("head"), Location(TEXT("head")) + FVector(0.f, 0.5f, 3.5f), Forward, Up, false);
	}

	// Silhouette: breastplate, pauldrons, belt, robe, cloak.
	const FVector Pelvis = Location(TEXT("pelvis"));
	const FVector Chest = Location(TEXT("spine_04"));
	if (!Look.Chest.IsNone())
	{
		FShadowGodsMeshBuilder Builder(4);
		Builder.AddBlob(Look.Chest, FVector(3.f, 0.f, 0.f), FVector(13.f, 19.f, 20.f), 2, 0.02f, 2.f);
		Builder.AddBlob(Look.Chest, FVector(5.f, 0.f, -17.f), FVector(10.f, 16.f, 9.f), 1, 0.02f, 2.f);
		Builder.AddCylinder(Look.Chest, FVector(-1.f, 0.f, 16.f), 13.f, 10.f, 7.f, 14, false, true);
		Mount(Builder, TEXT("spine_04"), Chest, Forward, Up, false);
	}
	if (Look.bChain)
	{
		// A gold chain of office hanging across the chest to a medallion with an aether stone.
		FShadowGodsMeshBuilder Builder(4);
		TArray<FVector> Links;
		TArray<float> Radii;
		for (int32 Step = 0; Step <= 12; ++Step)
		{
			const float T = static_cast<float>(Step) / 12;
			const float Across = FMath::Lerp(-1.f, 1.f, T);
			Links.Add(FVector(FMath::Lerp(-3.f, 15.5f, 1.f - FMath::Abs(Across)), Across * 15.f, 16.f - 21.f * (1.f - Across * Across)));
			Radii.Add(1.1f);
		}
		Builder.AddTube(TEXT("Metal_DarkSteel:Gold"), Links, Radii, 6, true);
		Builder.AddBlob(TEXT("Metal_DarkSteel:Gold"), FVector(16.5f, 0.f, -9.f), FVector(1.4f, 4.2f, 4.2f), 1, 0.f, 1.f);
		Builder.AddBlob(TEXT("Glow_Aether"), FVector(17.6f, 0.f, -9.f), FVector(0.8f, 1.8f, 1.8f), 1, 0.f, 1.f);
		Mount(Builder, TEXT("spine_04"), Chest, Forward, Up, false);
	}
	if (!Look.Pauldron.IsNone())
	{
		for (const TCHAR* Side : { TEXT("_r"), TEXT("_l") })
		{
			const FVector Shoulder = Location(FString(TEXT("upperarm")) + Side);
			const float Lateral = FMath::Sign(Shoulder.X - Chest.X);
			const float S = Look.PauldronScale;
			FShadowGodsMeshBuilder Builder(5);
			Builder.AddBlob(Look.Pauldron, FVector::ZeroVector, FVector(11.f, 10.f, 7.f) * S, 2, 0.05f, 2.f, -0.25f);
			Builder.AddBlob(Look.Pauldron, FVector(0.f, Lateral * 2.f, -5.f) * S, FVector(10.f, 9.f, 4.5f) * S, 1, 0.05f, 2.f, -0.3f);
			Mount(Builder, FString(TEXT("clavicle")) + Side, Shoulder + FVector(Lateral * 2.f, 0.f, 5.f), Forward, Up, false);
		}
	}
	if (Look.bBelt)
	{
		FShadowGodsMeshBuilder Builder(6);
		TArray<FVector> Ring;
		TArray<float> Radii;
		for (int32 Step = 0; Step <= 24; ++Step)
		{
			const float Angle = 2.f * PI * Step / 24;
			Ring.Add(FVector(FMath::Cos(Angle) * 14.f, FMath::Sin(Angle) * 18.5f, 0.f));
			Radii.Add(2.2f);
		}
		Builder.AddTube(TEXT("Leather_Worn:Dark"), Ring, Radii, 6, false);
		Builder.AddBox(TEXT("Metal_DarkSteel:Gold"), FVector(15.f, 0.f, 0.f), FVector(1.f, 3.5f, 3.f));
		Builder.AddBox(TEXT("Leather_Worn"), FVector(9.f, 13.f, -8.f), FVector(4.f, 5.f, 6.f));
		Mount(Builder, TEXT("pelvis"), Pelvis + FVector(0.f, 1.f, 9.f), Forward, Up, false);
	}
	if (!Look.Robe.IsNone())
	{
		FShadowGodsMeshBuilder Builder(7);
		const float Height = Pelvis.Z - 4.f;
		Builder.AddCylinder(Look.Robe, FVector(0.f, 0.f, -Height), 34.f, 19.f, Height + 10.f, 20, false, false, 2.f, 4);
		Mount(Builder, TEXT("pelvis"), Pelvis + FVector(0.f, 0.f, 6.f), Forward, Up, false);
	}
	if (!Look.Cloak.IsNone())
	{
		// A curved sheet from the shoulders down the back, two-sided.
		FShadowGodsMeshBuilder Builder(8);
		const float Length = Look.CloakLength;
		auto Point = [Length](float Angle, float Z)
		{
			const float Radius = FMath::Lerp(17.f, 30.f, -Z / Length);
			return FVector(-FMath::Cos(Angle) * Radius * 0.65f, FMath::Sin(Angle) * Radius, Z);
		};
		const int32 Columns = 8;
		for (int32 Column = 0; Column < Columns; ++Column)
		{
			const float A0 = FMath::Lerp(-1.3f, 1.3f, static_cast<float>(Column) / Columns);
			const float A1 = FMath::Lerp(-1.3f, 1.3f, static_cast<float>(Column + 1) / Columns);
			const float Ragged = (Column % 2 == 0) ? 0.f : 8.f;
			const FVector P0 = Point(A0, 0.f), P1 = Point(A1, 0.f), P2 = Point(A1, -Length + Ragged), P3 = Point(A0, -Length - Ragged);
			const FVector Out = FVector(P0.X + P1.X, P0.Y + P1.Y, 0.f).GetSafeNormal();
			Builder.AddQuad(Look.Cloak, P0, P1, P2, P3, Out);
			Builder.AddQuad(Look.Cloak, P0 - Out * 0.4f, P1 - Out * 0.4f, P2 - Out * 0.4f, P3 - Out * 0.4f, -Out);
		}
		Mount(Builder, TEXT("spine_05"), Location(TEXT("spine_05")) + FVector(0.f, -5.f, 3.f), Forward, Up, false);
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("ArtGizmos")))
	{
		// Debug: the reference-pose hand frames (red = blade axis, green = fingers, blue = back of hand).
		for (const FHand* HandFrame : { &Right, &Left })
		{
			FShadowGodsMeshBuilder Gizmo(9);
			Gizmo.AddBeam(TEXT("Glow_Ember"), FVector::ZeroVector, FVector(0.f, 0.f, 25.f), 1.f);
			Gizmo.AddBeam(TEXT("Glow_CultFire"), FVector::ZeroVector, FVector(25.f, 0.f, 0.f), 1.f);
			Mount(Gizmo, HandFrame == &Right ? TEXT("hand_r") : TEXT("hand_l"), HandFrame->Grip, HandFrame->Finger, HandFrame->Knuckle, false);
		}
	}
}

bool UShadowGodsCharacterArtComponent::TryDressKit(const FLook& Look, FName Archetype, FName Race)
{
	using namespace ShadowGodsGearKit;
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(GetOwner());
	USkeletalMeshComponent* Mesh = TargetMesh;
	const FGearLook* Kit = FindLook(Archetype);
	if (!Art || !Mesh || !Kit || FParse::Param(FCommandLine::Get(), TEXT("NoGearKit")))
	{
		return false;
	}
	const bool bQuinn = FCString::Strcmp(Kit->Body, TEXT("Quinn")) == 0;
	UClass* AnimClass = Art->GetMannequinAnimClass();
	if (!AnimClass)
	{
		return false;
	}

	// Every piece must exist, or the figure keeps its procedural look whole.
	struct FItem
	{
		const FGearPiece* Piece;
		UStaticMesh* StaticMesh;
		FString Side;
		bool bAnySide;
		EGearRole Role;
	};
	TArray<FItem> Items;
	TArray<FString> Missing;
	auto AddItem = [&](const FString& Name, const TCHAR* Side, EGearRole Role)
	{
		const FGearPiece* Piece = FindPiece(Name);
		UStaticMesh* StaticMesh = Piece ? Art->GetGearMesh(Piece->Kit, Piece->Name) : nullptr;
		if (!StaticMesh || Attaches(*Piece, bQuinn).Num() == 0)
		{
			Missing.Add(Name);
			return;
		}
		Items.Add({ Piece, StaticMesh, Side ? FString(Side) : FString(), Side == nullptr, Role });
	};
	TArray<FString> Hide = SplitList(Kit->Hide);
	const FGearRaceHead* RaceHead = FindRaceHead(Race, bQuinn);
	if (Kit->bRaceHead && RaceHead)
	{
		const TArray<FString> Hair = SplitList(RaceHead->Hair);
		for (const FString& Name : SplitList(RaceHead->Pieces))
		{
			if (Kit->bRaceHair || !Hair.Contains(Name))
			{
				AddItem(Name, nullptr, EGearRole::None);
			}
		}
		Hide.AddUnique(TEXT("Body_Head"));
	}
	for (int32 Index = 0; Index < Kit->NumItems; ++Index)
	{
		AddItem(Kit->Items[Index].Piece, Kit->Items[Index].Side, Kit->Items[Index].Role);
	}
	if (Missing.Num() > 0)
	{
		static TSet<FName> Reported;
		if (!Reported.Contains(Archetype))
		{
			Reported.Add(Archetype);
			UE_LOG(LogShadowGods, Display, TEXT("Art: gear kit incomplete for %s (missing %s); using the procedural look."), *Archetype.ToString(), *FString::Join(Missing, TEXT(", ")));
		}
		return false;
	}

	// The region-split body with its garments; without them the plain mannequin dressed in the
	// garments' cloth families (still clothing, not a tinted nude body).
	const TArray<TPair<FString, FString>> GarmentList = SplitPairs(Kit->Garments);
	USkeletalMesh* Body = Art->GetGarmentBody(bQuinn);
	TArray<TPair<USkeletalMesh*, FString>> GarmentMeshes;
	bool bSkinned = Body != nullptr;
	for (const TPair<FString, FString>& Garment : GarmentList)
	{
		USkeletalMesh* GarmentMesh = Art->GetGarment(bQuinn, Garment.Key);
		bSkinned &= GarmentMesh != nullptr;
		GarmentMeshes.Emplace(GarmentMesh, Garment.Value);
	}
	USkeletalMesh* Skeletal = bSkinned ? Body : Art->GetMannequin(bQuinn);
	if (!Skeletal)
	{
		return false;
	}

	Mesh->SetSkeletalMeshAsset(Skeletal);
	Mesh->SetAnimInstanceClass(AnimClass);
	Mesh->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -FigureHalfHeight), FRotator(0.f, -90.f, 0.f));
	Mesh->SetRelativeScale3D(Look.Scale);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetVisibility(true);
	Mesh->bCastDynamicShadow = true;
	if (UAnimInstance* Instance = Mesh->GetAnimInstance())
	{
		Instance->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	}

	BodyMaterials.Reset();
	BodyBaseColors.Reset();
	auto Dress = [&](UMeshComponent* Component, int32 Slot, const FString& Family)
	{
		UMaterialInterface* Base = Art->GetFamily(Family);
		if (!Base)
		{
			Base = Art->GetFamily(TEXT("Default"));
		}
		UMaterialInstanceDynamic* Material = Base ? Component->CreateDynamicMaterialInstance(Slot, Base) : nullptr;
		if (Material)
		{
			// Garment UVs are in centimetres; families tuned for sails and awnings tile over metres,
			// which would turn a shirt's weave into burlap squares. Nothing on a character tiles
			// coarser than 40 cm.
			float UVScale = 0.f;
			if (Component != Mesh && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("UVScale")), UVScale) && UVScale > 0.f && UVScale < 1.f / 40.f)
			{
				Material->SetScalarParameterValue(TEXT("UVScale"), 1.f / 40.f);
			}
			FLinearColor Color = FLinearColor::White;
			Material->GetVectorParameterValue(FHashedMaterialParameterInfo(ColorParameter), Color);
			BodyMaterials.Add(Material);
			BodyBaseColors.Add(Color);
		}
	};
	if (bSkinned)
	{
		TMap<FString, FString> Slots;
		for (const TPair<FString, FString>& Pair : SplitPairs(Kit->BodySlots))
		{
			Slots.Add(Pair.Key, Pair.Value);
		}
		const TArray<FName> SlotNames = Mesh->GetMaterialSlotNames();
		for (int32 Slot = 0; Slot < SlotNames.Num(); ++Slot)
		{
			const FString* Family = Slots.Find(SlotNames[Slot].ToString());
			Dress(Mesh, Slot, Family ? *Family : FString(Kit->Skin));
		}
		// Hide the regions the garments cover, and the look's own (a replaced head, a wraith's legs).
		TSet<FString> Hidden(Hide);
		bool bTunic = false;
		bool bTrousers = false;
		for (const TPair<FString, FString>& Garment : GarmentList)
		{
			Hidden.Append(GarmentCovers(bQuinn, Garment.Key));
			bTunic |= Garment.Key == TEXT("Tunic");
			bTrousers |= Garment.Key == TEXT("Trousers");
		}
		if (bTunic && bTrousers)
		{
			Hidden.Add(TEXT("Body_Pelvis"));
		}
		if (const FSkeletalMeshRenderData* Render = Skeletal->GetResourceForRendering())
		{
			for (int32 LOD = 0; LOD < Render->LODRenderData.Num(); ++LOD)
			{
				const TArray<FSkelMeshRenderSection>& Sections = Render->LODRenderData[LOD].RenderSections;
				for (int32 Section = 0; Section < Sections.Num(); ++Section)
				{
					const int32 MaterialIndex = Sections[Section].MaterialIndex;
					if (SlotNames.IsValidIndex(MaterialIndex) && Hidden.Contains(SlotNames[MaterialIndex].ToString()))
					{
						Mesh->ShowMaterialSection(MaterialIndex, Section, false, LOD);
					}
				}
			}
		}
		for (const TPair<USkeletalMesh*, FString>& Garment : GarmentMeshes)
		{
			USkeletalMeshComponent* Component = NewObject<USkeletalMeshComponent>(GetOwner());
			Component->SetupAttachment(Mesh);
			Component->SetSkeletalMeshAsset(Garment.Key);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCanEverAffectNavigation(false);
			Component->bCastDynamicShadow = true;
			Component->RegisterComponent();
			Component->SetLeaderPoseComponent(Mesh);
			for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
			{
				Dress(Component, Slot, Garment.Value);
			}
			Garments.Add(Component);
		}
	}
	else
	{
		// The mannequin's two slots (legs and head, torso) in the trousers' and tunic's cloth.
		const FString Torso = GarmentList.Num() > 0 ? GarmentList[0].Value : FString(Kit->Skin);
		const FString Legs = GarmentList.Num() > 1 ? GarmentList[1].Value : Torso;
		for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			Dress(Mesh, Slot, Slot == 0 ? Legs : Torso);
		}
		if (Hide.Contains(TEXT("Body_Head")))
		{
			Mesh->HideBoneByName(TEXT("head"), EPhysBodyOp::PBO_None);
			bHeadBoneHidden = true;
		}
	}

	// Rigid pieces on the bones. Head pieces keep true proportions whatever the race's body scale.
	const float ArchetypeScale = MakeLook(Archetype, NAME_None).Scale.X;
	const float HeadScale = ArchetypeScale * (RaceHead ? RaceHead->HeadScale : 1.f);
	for (const FItem& Item : Items)
	{
		for (const FGearAttach& Attach : Attaches(*Item.Piece, bQuinn))
		{
			if (!Item.bAnySide && Item.Side != Attach.Side)
			{
				continue;
			}
			UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(GetOwner());
			const FName Bone(Attach.Bone);
			const FTransform Relative(FQuat(Attach.Rotation), FVector(Attach.Translation), FVector(Attach.Scale));
			const bool bHead = Bone == TEXT("head");
			Piece->SetupAttachment(Mesh, Bone);
			Piece->SetRelativeTransform(Relative);
			Piece->SetStaticMesh(Item.StaticMesh);
			Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Piece->SetCanEverAffectNavigation(false);
			Piece->SetUsingAbsoluteScale(bHead);
			Piece->RegisterComponent();
			if (bHead)
			{
				Piece->SetWorldScale3D(FVector(Attach.Scale) * HeadScale);
			}
			Gear.Add(Piece);
			KitPieces.Add(FString(Item.Piece->Name) + TEXT(":") + Attach.Side, Piece);
			if (Item.Role == EGearRole::Main || Item.Role == EGearRole::Off)
			{
				for (int32 Slot = 0; Slot < Piece->GetNumMaterials(); ++Slot)
				{
					if (UMaterialInstanceDynamic* Material = Piece->CreateDynamicMaterialInstance(Slot))
					{
						WeaponMaterials.Add(Material);
					}
				}
			}
			else if (Item.Role == EGearRole::Shield && !ShieldPiece)
			{
				ShieldPiece = Piece;
				ShieldRest = Relative;
				for (int32 Slot = 0; Slot < Piece->GetNumMaterials(); ++Slot)
				{
					ShieldMaterials.Add(Piece->CreateDynamicMaterialInstance(Slot));
				}
			}
		}
	}
	KitPhase2 = SplitPairs(Kit->Phase2);
	BaseBodyTint = FLinearColor::White;
	return true;
}

void UShadowGodsCharacterArtComponent::SetKitEnraged(bool bEnraged)
{
	// The body and garments flush ember-red; a phase change swaps pieces (the beast's head turns).
	const FLinearColor Flush = bEnraged ? FLinearColor(1.25f, 0.5f, 0.42f) : FLinearColor::White;
	for (int32 Index = 0; Index < BodyMaterials.Num(); ++Index)
	{
		if (BodyMaterials[Index] && BodyBaseColors.IsValidIndex(Index))
		{
			BodyMaterials[Index]->SetVectorParameterValue(ColorParameter, BodyBaseColors[Index] * Flush);
		}
	}
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(GetOwner());
	for (const TPair<FString, FString>& Swap : KitPhase2)
	{
		const ShadowGodsGearKit::FGearPiece* Piece = ShadowGodsGearKit::FindPiece(bEnraged ? Swap.Value : Swap.Key);
		UStaticMesh* StaticMesh = (Piece && Art) ? Art->GetGearMesh(Piece->Kit, Piece->Name) : nullptr;
		if (!StaticMesh)
		{
			continue;
		}
		for (const TPair<FString, TObjectPtr<UStaticMeshComponent>>& Entry : KitPieces)
		{
			if (Entry.Value && Entry.Key.StartsWith(Swap.Key + TEXT(":")))
			{
				Entry.Value->SetStaticMesh(StaticMesh);
			}
		}
	}
}

UAnimMontage* UShadowGodsCharacterArtComponent::PlayAnimation(UAnimSequenceBase* Animation, float PlayRate, float StartAt, float BlendIn, int32 LoopCount)
{
	UAnimInstance* Instance = TargetMesh ? TargetMesh->GetAnimInstance() : nullptr;
	if (!Instance || !Animation)
	{
		return nullptr;
	}
	return Instance->PlaySlotAnimationAsDynamicMontage(Animation, SlotName, BlendIn, 0.2f, PlayRate, LoopCount, -1.f, StartAt);
}

void UShadowGodsCharacterArtComponent::UpdateGuard(float DeltaTime, bool bBlocking)
{
	AShadowGodsCharacterBase* Owner = Character.Get();
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(GetOwner());
	UAnimInstance* Instance = TargetMesh ? TargetMesh->GetAnimInstance() : nullptr;
	if (!Owner || !Art || !Instance)
	{
		return;
	}

	// The arms come up as an additive layer, so the legs keep walking under the guard.
	if (bBlocking && !bWasBlocking)
	{
		GuardMontage = PlayAnimation(Art->GetAnimation(TEXT("Guard/MM_Guard_Additive")), 1.f, 0.f, 0.1f, 1000);
	}
	else if (!bBlocking && bWasBlocking && GuardMontage)
	{
		Instance->Montage_Stop(0.18f, GuardMontage);
		GuardMontage = nullptr;
	}
	bWasBlocking = bBlocking;

	// The shield swings upright and square to the front, just ahead of the raised fist - whatever
	// angle the borrowed arm pose leaves the hand at.
	GuardBlend = FMath::FInterpConstantTo(GuardBlend, bBlocking ? 1.f : 0.f, DeltaTime, 7.f);
	if (!ShieldPiece || !TargetMesh)
	{
		return;
	}
	if (GuardBlend <= 0.f)
	{
		if (!ShieldPiece->GetRelativeTransform().Equals(ShieldRest))
		{
			ShieldPiece->SetRelativeTransform(ShieldRest);
		}
		return;
	}
	const FTransform RestWorld = ShieldRest * TargetMesh->GetSocketTransform(ShieldPiece->GetAttachSocketName());
	const FVector Forward = Owner->GetActorForwardVector();
	const FVector Left = -Owner->GetActorRightVector();
	// Builder frame: +X is the shield's face, +Z its top. Turned a little outward, like a real guard.
	const FVector Face = (Forward + Left * 0.18f).GetSafeNormal();
	const FQuat GuardRotation = FRotationMatrix::MakeFromXZ(Face, FVector::UpVector).ToQuat();
	const FVector GuardLocation = TargetMesh->GetSocketLocation(TEXT("hand_l")) + Forward * 14.f + FVector(0.f, 0.f, -12.f);
	const float Alpha = FMath::SmoothStep(0.f, 1.f, GuardBlend);
	ShieldPiece->SetWorldLocationAndRotation(FMath::Lerp(RestWorld.GetLocation(), GuardLocation, Alpha), FQuat::Slerp(RestWorld.GetRotation(), GuardRotation, Alpha));
}

void UShadowGodsCharacterArtComponent::HandleHitFeedback(AShadowGodsCharacterBase* Victim, EShadowGodsHitFeedback Kind, FVector From, AActor* Attacker)
{
	if (Kind == EShadowGodsHitFeedback::Hit || !TargetMesh || !GetWorld())
	{
		return;
	}
	const FVector Forward = Victim ? Victim->GetActorForwardVector() : FVector::ForwardVector;
	const FVector Impact = ShieldPiece ? ShieldPiece->Bounds.Origin + Forward * 6.f : TargetMesh->GetSocketLocation(TEXT("hand_r")) + Forward * 25.f;
	AShadowGodsImpactFlash::SpawnAt(GetWorld(), Impact, From - Impact, Kind);
	if (Kind == EShadowGodsHitFeedback::PerfectBlock)
	{
		ShieldFlashUntil = GetWorld()->GetTimeSeconds() + 0.15;
	}
}

void UShadowGodsCharacterArtComponent::StartRagdoll(const FVector& Velocity)
{
	bRagdoll = true;
	if (!TargetMesh || !TargetMesh->GetPhysicsAsset())
	{
		return; // no physics bodies: the held end of the death clip has to do
	}
	// Simulating detaches the mesh from the capsule; remember where it hangs for a revival.
	RagdollParent = TargetMesh->GetAttachParent();
	RagdollSocket = TargetMesh->GetAttachSocketName();
	RagdollRest = TargetMesh->GetRelativeTransform();
	RagdollProfile = TargetMesh->GetCollisionProfileName();

	// The engine's ragdoll profile ignores pawns; the camera mustn't snag on corpses either.
	TargetMesh->SetCollisionProfileName(TEXT("Ragdoll"));
	TargetMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	TargetMesh->SetAllBodiesSimulatePhysics(true);
	TargetMesh->SetSimulatePhysics(true);
	TargetMesh->bBlendPhysics = true;
	TargetMesh->WakeAllRigidBodies();
	TargetMesh->SetAllPhysicsLinearVelocity(Velocity.GetClampedToMaxSize(450.f));
	bRagdollSimulating = true;
}

void UShadowGodsCharacterArtComponent::StopRagdoll()
{
	if (bRagdollSimulating && TargetMesh)
	{
		TargetMesh->SetSimulatePhysics(false);
		TargetMesh->SetAllBodiesSimulatePhysics(false);
		TargetMesh->bBlendPhysics = false;
		TargetMesh->SetCollisionProfileName(RagdollProfile);
		TargetMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (USceneComponent* Parent = RagdollParent.Get())
		{
			TargetMesh->AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform, RagdollSocket);
		}
		TargetMesh->SetRelativeTransform(RagdollRest);
	}
	bRagdoll = false;
	bRagdollSimulating = false;
}

void UShadowGodsCharacterArtComponent::SetBodyTint(const FLinearColor& Tint)
{
	if (BodyMaterials.Num() > 0 && BodyMaterials[0])
	{
		BodyMaterials[0]->SetVectorParameterValue(ColorParameter, Tint);
	}
}

void UShadowGodsCharacterArtComponent::UpdateAttack(bool bWindingUp)
{
	AShadowGodsCharacterBase* Owner = Character.Get();
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(GetOwner());
	UAnimInstance* Instance = TargetMesh ? TargetMesh->GetAnimInstance() : nullptr;
	if (!Owner || !Art || !Instance)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();

	if (bWindingUp && !bWasWindingUp)
	{
		WindupStartedAt = Now;
		AttackMontage = nullptr;
	}
	if (bWindingUp && !AttackMontage)
	{
		float Duration = Owner->TelegraphDuration;
		if (Duration <= 0.f && Now - WindupStartedAt < 0.15)
		{
			return; // the duration replicates a moment after the tag
		}
		if (Duration <= 0.f)
		{
			Duration = 0.6f;
		}
		// Swings land at roughly these fractions of each clip.
		static const TCHAR* const Clips[] = { TEXT("Unarmed/Attack/MM_Attack_01"), TEXT("Unarmed/Attack/MM_Attack_02"), TEXT("Unarmed/Attack/MM_Attack_03") };
		static const float Impact[] = { 0.36f, 0.38f, 0.42f };
		const bool bHeavy = bCaster || Duration >= 1.0f;
		const int32 Clip = AttackCount++ % 3;
		UAnimSequenceBase* Animation = Art->GetAnimation(bHeavy ? TEXT("Unarmed/Attack/MM_ChargedAttack") : Clips[Clip]);
		if (!Animation)
		{
			return;
		}
		AttackImpactTime = Animation->GetPlayLength() * (bHeavy ? 0.55f : Impact[Clip]);
		const float Remaining = FMath::Max(0.05f, Duration - static_cast<float>(Now - WindupStartedAt));
		AttackMontage = PlayAnimation(Animation, FMath::Clamp(AttackImpactTime / Remaining, 0.2f, 3.5f));
	}
	if (!bWindingUp && bWasWindingUp && AttackMontage)
	{
		// The hit lands now: finish the swing briskly.
		Instance->Montage_SetPlayRate(AttackMontage, 1.25f);
	}
}

void UShadowGodsCharacterArtComponent::UpdateGlow(double Now)
{
	const AShadowGodsCharacterBase* Owner = Character.Get();
	if (!Owner)
	{
		return;
	}
	const bool bWindingUp = Owner->IsWindingUpAttack();
	const bool bBlocking = Owner->HasGameplayTag(ShadowGodsGameplayTags::State_Blocking);
	const bool bStaggered = Owner->HasGameplayTag(ShadowGodsGameplayTags::State_Staggered);

	const float Health = Owner->GetHealth();
	if (LastHealth >= 0.f && Health < LastHealth - 0.5f)
	{
		HitFlashUntil = Now + 0.12;
	}
	LastHealth = Health;

	const float Pulse = 0.7f + 0.3f * FMath::Sin(static_cast<float>(Now) * 18.f);
	const FLinearColor WeaponGlow = bWindingUp ? FLinearColor(7.f, 1.5f, 0.2f) * Pulse : FLinearColor::Black;
	for (UMaterialInstanceDynamic* Material : WeaponMaterials)
	{
		Material->SetVectorParameterValue(EmissiveParameter, WeaponGlow);
	}
	// The raised pose shows the guard; the shield only flares on a perfect block.
	const FLinearColor ShieldGlow = Now < ShieldFlashUntil ? FLinearColor(0.9f, 0.7f, 0.35f) : FLinearColor::Black;
	for (UMaterialInstanceDynamic* Material : ShieldMaterials)
	{
		Material->SetVectorParameterValue(EmissiveParameter, ShieldGlow);
	}
	FLinearColor BodyGlow = FLinearColor::Black;
	if (Now < HitFlashUntil)
	{
		BodyGlow = FLinearColor(2.5f, 2.5f, 2.5f);
	}
	else if (bStaggered)
	{
		BodyGlow = FLinearColor(1.2f, 1.f, 0.1f);
	}
	else if (bWindingUp)
	{
		BodyGlow = FLinearColor(0.3f, 0.06f, 0.f) * Pulse;
	}
	for (UMaterialInstanceDynamic* Material : BodyMaterials)
	{
		Material->SetVectorParameterValue(EmissiveParameter, BodyGlow);
	}
}

void UShadowGodsCharacterArtComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bDressed)
	{
		// A promotion (Sailor -> Captain) changes the class, and with it the whole outfit.
		const AShadowGodsCharacterBase* Dressed = Character.Get();
		const FName Wanted = Dressed ? Dressed->GetArtArchetype() : NAME_None;
		if (!Wanted.IsNone() && Wanted != DressedArchetype && !Dressed->IsDead())
		{
			Undress();
		}
	}
	if (!bDressed)
	{
		DressAttemptTime += DeltaTime;
		if (!TryDress())
		{
			return;
		}
	}

	AShadowGodsCharacterBase* Owner = Character.Get();
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(GetOwner());
	if (!Owner || !Art)
	{
		return; // a static figure: the anim blueprint idles on its own
	}
	const double Now = GetWorld()->GetTimeSeconds();
	UAnimInstance* Instance = TargetMesh ? TargetMesh->GetAnimInstance() : nullptr;

	const bool bDead = Owner->IsDead();
	if (bDead != bWasDead)
	{
		if (bDead)
		{
			// Drop the guard and the sprint cadence before falling.
			GuardMontage = nullptr;
			bWasBlocking = false;
			GuardBlend = 0.f;
			if (ShieldPiece)
			{
				ShieldPiece->SetRelativeTransform(ShieldRest);
			}
			if (TargetMesh)
			{
				TargetMesh->GlobalAnimRateScale = 1.f;
			}
			static const TCHAR* const Deaths[] = { TEXT("Death/MM_Death_Front_01"), TEXT("Death/MM_Death_Front_02"), TEXT("Death/MM_Death_Back_01"), TEXT("Death/MM_Death_Left_01"), TEXT("Death/MM_Death_Right_01") };
			UAnimSequenceBase* Clip = Art->GetAnimation(Deaths[GetTypeHash(Owner->GetName()) % UE_ARRAY_COUNT(Deaths)]);
			UAnimMontage* Montage = PlayAnimation(Clip, 1.f, 0.f, 0.08f);
			// Hold the last frame (in case there's no ragdoll). The playing instance copied the
			// montage's auto blend-out flag when it started, so it has to be cleared on the instance.
			if (FAnimMontageInstance* Playing = (Montage && Instance) ? Instance->GetActiveInstanceForMontage(Montage) : nullptr)
			{
				Playing->bEnableAutoBlendOut = false;
			}
			// The mannequin's death clips are short reactions: the body pitches over but the hips
			// stay at standing height (the template hands over to physics). A ragdoll takes over
			// halfway through and finishes the fall, carrying on the clip's motion.
			RagdollAt = Now + (Clip ? Clip->GetPlayLength() * 0.5f : 0.f);
			LastPelvis = TargetMesh ? TargetMesh->GetSocketLocation(TEXT("pelvis")) : FVector::ZeroVector;
		}
		else
		{
			StopRagdoll();
			if (Instance)
			{
				Instance->StopAllMontages(0.25f);
			}
		}
		bWasDead = bDead;
	}
	if (bDead)
	{
		if (!bRagdoll && TargetMesh)
		{
			const FVector Pelvis = TargetMesh->GetSocketLocation(TEXT("pelvis"));
			const FVector Velocity = DeltaTime > 0.f ? (Pelvis - LastPelvis) / DeltaTime : FVector::ZeroVector;
			LastPelvis = Pelvis;
			if (Now >= RagdollAt)
			{
				StartRagdoll(Velocity);
			}
		}
		UpdateGlow(Now);
		return;
	}

	if (Owner->IsEnraged() != bWasEnraged)
	{
		bWasEnraged = Owner->IsEnraged();
		if (bKitDressed)
		{
			SetKitEnraged(bWasEnraged);
		}
		else
		{
			SetBodyTint(bWasEnraged ? BaseBodyTint * FLinearColor(1.25f, 0.5f, 0.42f) : BaseBodyTint);
		}
	}

	UpdateGuard(DeltaTime, Owner->HasGameplayTag(ShadowGodsGameplayTags::State_Blocking));

	// Sprinting: play the run cycle faster so the feet keep up with the ground.
	if (TargetMesh)
	{
		const UCharacterMovementComponent* Movement = Owner->GetCharacterMovement();
		const bool bSprintRun = Owner->IsSprinting() && Movement && Movement->IsMovingOnGround();
		TargetMesh->GlobalAnimRateScale = bSprintRun ? FMath::Clamp(Owner->GetVelocity().Size2D() / 520.f, 1.f, 1.6f) : 1.f;
	}

	const bool bDodging = Owner->HasGameplayTag(ShadowGodsGameplayTags::State_Dodging);
	if (bDodging && !bWasDodging)
	{
		PlayAnimation(Art->GetAnimation(TEXT("Unarmed/Jump/MM_Dash")), 1.35f, 0.f, 0.06f);
	}
	bWasDodging = bDodging;

	const bool bWindingUp = Owner->IsWindingUpAttack();
	UpdateAttack(bWindingUp);
	bWasWindingUp = bWindingUp;

	UpdateGlow(Now);
}
