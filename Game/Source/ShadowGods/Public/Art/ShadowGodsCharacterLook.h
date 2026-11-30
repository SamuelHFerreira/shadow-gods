#pragma once

#include "CoreMinimal.h"

/**
 * Character looks for UShadowGodsCharacterArtComponent: what a class, an enemy or an NPC wears.
 *
 * A look is registered per archetype (a ClassID, an EnemyID or an NPC's ArtLook such as
 * "Npc_Herald") from the looks file of the content it belongs to, Private/Art/Looks/
 * ShadowGodsLooks_<Continent>.cpp, so adding a continent's people never edits a shared file:
 *
 *     SHADOWGODS_REGISTER_LOOKS(Ashveil)
 *     {
 *         using namespace ShadowGodsCharacterArt;
 *         ShadowGodsLooks::Register(TEXT("Npc_Railmaster"), [](FLook& Look)
 *         {
 *             Look.Body = TEXT("Leather_Worn:Dark");
 *             Look.Head = EHead::Cap;
 *             Look.Scale = FVector(1.12f, 1.12f, 0.82f); // a dwarf
 *             Look.KitLook = TEXT("Npc_Harbormaster");  // dressed in that gear-kit look
 *         });
 *     }
 *
 * The figure is dressed from the generated gear kit (ShadowGodsGearKit) when the kit has a look for
 * KitLook (else the archetype itself) and all its meshes exist; otherwise from the procedural
 * fields below. An archetype nobody registered gets the default FLook.
 */
namespace ShadowGodsCharacterArt
{
	/** Main-hand weapon of the procedural look. */
	enum class EMain : uint8 { None, Sword, Mace, Staff, Dagger, GreatBlade, Claws, Spear, Cutlass, Pistol, Flask };
	/** Off-hand item of the procedural look. */
	enum class EOff : uint8 { None, KiteShield, Buckler, Dagger, Claws, Pistol };
	/** Headgear of the procedural look. */
	enum class EHead : uint8 { None, GreatHelm, Coif, Hood, Horns, HornedHelm, RustHelm, Bandana, Tricorn, TopHat, Cap, Goggles };

	/**
	 * Surfaces are art-subsystem surface names, optionally with a named tint after a colon
	 * ("Cloth_Rough:Navy").
	 */
	struct FLook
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
		/** The gear-kit look to dress in (ShadowGodsGearKit::FindLook); None = the archetype's own. */
		FName KitLook = NAME_None;
	};
}

namespace ShadowGodsLooks
{
	/**
	 * Registers Archetype's look, built from a default FLook. Call it from a looks file's
	 * SHADOWGODS_REGISTER_LOOKS block. Registering an archetype twice is an error: the first look
	 * stays, and ShadowGods.Art.LookRegistryResolves reports the duplicate.
	 */
	SHADOWGODS_API void Register(FName Archetype, TFunctionRef<void(ShadowGodsCharacterArt::FLook&)> Build);
	SHADOWGODS_API void Register(FName Archetype, const ShadowGodsCharacterArt::FLook& Look);

	/** Archetype's registered look, or null. */
	SHADOWGODS_API const ShadowGodsCharacterArt::FLook* Find(FName Archetype);

	/** The look to dress Archetype in: its registered look (the default FLook if none) scaled for Race. */
	SHADOWGODS_API ShadowGodsCharacterArt::FLook Resolve(FName Archetype, FName Race);

	/** The gear-kit look Archetype dresses in: its look's KitLook, else the archetype itself. */
	SHADOWGODS_API FName GetKitArchetype(FName Archetype);

	/** Every registered archetype, in registration order. */
	SHADOWGODS_API TArray<FName> GetRegisteredArchetypes();

	/** The looks file that registered Archetype ("Valcrest"), or empty. */
	SHADOWGODS_API FString GetSource(FName Archetype);

	/** Archetypes registered more than once ("Archetype (Valcrest, Ashveil)"). */
	SHADOWGODS_API TArray<FString> GetDuplicateRegistrations();

	/** Queues a looks file's registration; it runs the first time a look is asked for. */
	struct SHADOWGODS_API FAutoRegister
	{
		FAutoRegister(const TCHAR* Source, void (*RegisterLooks)());
	};
}

/**
 * Opens a looks file's registration block (see ShadowGodsCharacterLook.h). Source names the file's
 * content ("Valcrest", "Ashveil") and must be unique.
 */
#define SHADOWGODS_REGISTER_LOOKS(Source) \
	static void ShadowGodsRegisterLooks_##Source(); \
	static ShadowGodsLooks::FAutoRegister GShadowGodsLooksAutoRegister_##Source(TEXT(#Source), &ShadowGodsRegisterLooks_##Source); \
	static void ShadowGodsRegisterLooks_##Source()
