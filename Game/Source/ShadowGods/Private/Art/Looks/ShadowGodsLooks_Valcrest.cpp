#include "Art/ShadowGodsCharacterLook.h"

// Valcrest's looks: Emberfall Vale's enemies and people, and Galeport's on the Greyspire.
// See ShadowGodsCharacterLook.h.

SHADOWGODS_REGISTER_LOOKS(Valcrest)
{
	using namespace ShadowGodsCharacterArt;
	using ShadowGodsLooks::Register;

	// --- Emberfall Vale: enemies ---------------------------------------------------------------------

	Register(TEXT("Enemy_Undead_Wight"), [](FLook& Look)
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
	});

	Register(TEXT("Enemy_Beastkin_Alpha"), [](FLook& Look)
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
	});

	Register(TEXT("Enemy_Cultist_Warlock"), [](FLook& Look)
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
	});

	Register(TEXT("Enemy_Barrow_Warden"), [](FLook& Look)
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
	});

	// --- Emberfall Vale: people ----------------------------------------------------------------------

	Register(TEXT("Npc_Herald"), [](FLook& Look)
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
	});

	Register(TEXT("Npc_Trader"), [](FLook& Look)
	{
		Look.Body = TEXT("Leather_Worn");
		Look.BodyTint = FLinearColor(0.85f, 0.75f, 0.6f);
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.6f, 0.46f, 0.32f);
		Look.Head = EHead::Hood;
		Look.Cloth = TEXT("Cloth_Rough:Umber");
		Look.Robe = TEXT("Cloth_Rough:Umber");
	});

	// --- Galeport: enemies ---------------------------------------------------------------------------

	Register(TEXT("Enemy_SkyPirate"), [](FLook& Look)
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
	});

	Register(TEXT("Enemy_PirateGunner"), [](FLook& Look)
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
	});

	Register(TEXT("Enemy_Smuggler"), [](FLook& Look)
	{
		Look.Body = TEXT("Leather_Worn:Dark");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.35f, 0.33f, 0.3f);
		Look.Main = EMain::Dagger;
		Look.Head = EHead::Hood;
		Look.Cloth = TEXT("Cloth_Rough:Umber");
		Look.Cloak = TEXT("Cloth_Rough:Umber");
		Look.CloakLength = 80.f;
	});

	Register(TEXT("Enemy_AetherWraith"), [](FLook& Look)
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
	});

	Register(TEXT("Enemy_Duelist"), [](FLook& Look)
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
	});

	Register(TEXT("Enemy_PirateLord"), [](FLook& Look)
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
	});

	// --- Galeport: people ----------------------------------------------------------------------------

	Register(TEXT("Npc_Mayor"), [](FLook& Look)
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
	});

	Register(TEXT("Npc_Harbormaster"), [](FLook& Look)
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
	});

	Register(TEXT("Npc_Commodore"), [](FLook& Look)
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
	});

	Register(TEXT("Npc_Alchemist"), [](FLook& Look)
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
	});

	Register(TEXT("Npc_Shipwright"), [](FLook& Look)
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
	});

	Register(TEXT("Npc_Shipbroker"), [](FLook& Look)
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
	});

	Register(TEXT("Npc_Dockhand"), [](FLook& Look)
	{
		Look.Body = TEXT("Cloth_Rough:Umber");
		Look.Limbs = TEXT("Leather_Worn");
		Look.Head = EHead::Bandana;
		Look.HatCloth = TEXT("Cloth_Rough:Navy");
		Look.Chest = TEXT("Leather_Worn");
	});

	Register(TEXT("Npc_Chandler"), [](FLook& Look)
	{
		Look.bFemale = true;
		Look.Body = TEXT("Leather_Worn");
		Look.BodyTint = FLinearColor(0.9f, 0.8f, 0.65f);
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.45f, 0.5f, 0.6f);
		Look.Head = EHead::Cap;
		Look.HatCloth = TEXT("Cloth_Rough:Umber");
		Look.Robe = TEXT("Cloth_Rough:Umber");
	});

	Register(TEXT("Npc_Lamplighter"), [](FLook& Look)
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
	});

	Register(TEXT("Npc_Cartographer"), [](FLook& Look)
	{
		Look.bFemale = true;
		Look.Body = TEXT("Cloth_Rough:Moss");
		Look.Limbs = TEXT("Leather_Worn");
		Look.Head = EHead::Goggles;
		Look.Robe = TEXT("Cloth_Rough:Moss");
		Look.Cloak = TEXT("Cloth_Rough:Umber");
		Look.CloakLength = 95.f;
	});

	Register(TEXT("Npc_Innkeeper"), [](FLook& Look)
	{
		Look.bFemale = true;
		Look.Body = TEXT("Cloth_Rough:Crimson");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.9f, 0.85f, 0.8f);
		Look.Robe = TEXT("Cloth_Rough:Pale");
		Look.Head = EHead::Bandana;
		Look.HatCloth = TEXT("Cloth_Rough:Pale");
	});

	Register(TEXT("Npc_Tollwarden"), [](FLook& Look)
	{
		Look.Body = TEXT("Cloth_Rough:Navy");
		Look.Limbs = TEXT("Leather_Worn:Dark");
		Look.Main = EMain::Spear;
		Look.Head = EHead::Cap;
		Look.HatCloth = TEXT("Cloth_Rough:Navy");
		Look.Pauldron = TEXT("Metal_DarkSteel:Gold");
		Look.PauldronScale = 0.7f;
		Look.Robe = TEXT("Cloth_Rough:Navy");
	});

	// The ferry keepers: Hob at Millhaven's mast and Wren on Galeport's Grand Pier.
	auto Ferry = [](FLook& Look)
	{
		Look.Body = TEXT("Leather_Worn");
		Look.Limbs = TEXT("Cloth_Rough");
		Look.LimbTint = FLinearColor(0.5f, 0.5f, 0.55f);
		Look.Head = EHead::Goggles;
		Look.Cloak = TEXT("Cloth_Rough:Umber");
		Look.CloakLength = 100.f;
	};
	Register(TEXT("Npc_Ferryman"), Ferry);
	Register(TEXT("Npc_Ferrywoman"), [&Ferry](FLook& Look)
	{
		Ferry(Look);
		Look.bFemale = true;
	});
}
