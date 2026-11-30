#include "Art/ShadowGodsCharacterLook.h"

// The playable classes' looks (DT_Classes ClassID), shared by every continent. Promoted classes
// register here too. See ShadowGodsCharacterLook.h.

SHADOWGODS_REGISTER_LOOKS(Classes)
{
	using namespace ShadowGodsCharacterArt;
	using ShadowGodsLooks::Register;

	Register(TEXT("Class_Warrior"), [](FLook& Look)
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
	});

	Register(TEXT("Class_Cleric"), [](FLook& Look)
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
	});

	Register(TEXT("Class_Sorcerer"), [](FLook& Look)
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
	});

	Register(TEXT("Class_Rogue"), [](FLook& Look)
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
	});

	Register(TEXT("Class_Sailor"), [](FLook& Look)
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
	});

	Register(TEXT("Class_Captain"), [](FLook& Look)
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
	});
}
