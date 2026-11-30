#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/ShadowGodsTestWorld.h"
#include "Core/ShadowGodsPlayerController.h"
#include "Engine/DebugCameraHUD.h"
#include "GameFramework/HUD.h"

// Which HUD a client ends up with when the server names one (AShadowGodsPlayerController::ClientSetHUD_Implementation).
// A dedicated server doesn't load the client-only ShadowGodsUI module, so the only HUD class it can name is the
// stock AHUD - which draws none of the game's bars and menus.

namespace ShadowGodsHudTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsHudFromServerTest, "ShadowGods.UI.HudWhenTheServerNamesTheStockOne", ShadowGodsHudTests::Flags)
bool FShadowGodsHudFromServerTest::RunTest(const FString& Parameters)
{
	UClass* ModuleHUDClass = AShadowGodsPlayerController::LoadHUDClass();
	if (!ModuleHUDClass)
	{
		AddInfo(TEXT("The ShadowGodsUI module isn't loaded in this process (a dedicated server), so there is no HUD to swap in."));
		return true;
	}

	FShadowGodsTestWorld TestWorld;
	AShadowGodsPlayerController* Controller = TestWorld.Spawn<AShadowGodsPlayerController>();
	if (!TestNotNull(TEXT("A player controller"), Controller))
	{
		return false;
	}

	auto HudIs = [Controller](const UClass* Expected)
	{
		return Controller->GetHUD() && Controller->GetHUD()->GetClass() == Expected;
	};

	// What a dedicated server sends: the stock HUD.
	Controller->ClientSetHUD(AHUD::StaticClass());
	TestTrue(TEXT("The stock HUD from the server becomes the game's HUD"), HudIs(ModuleHUDClass));

	// ...or, in the worst case, no class at all.
	Controller->ClientSetHUD(nullptr);
	TestTrue(TEXT("No HUD class from the server becomes the game's HUD"), HudIs(ModuleHUDClass));

	// A HUD the server did name on purpose is left alone.
	Controller->ClientSetHUD(ADebugCameraHUD::StaticClass());
	TestTrue(TEXT("A HUD the server named is kept"), HudIs(ADebugCameraHUD::StaticClass()));

	// A server that has the module (a listen server, a standalone game) names the game's HUD itself.
	Controller->ClientSetHUD(ModuleHUDClass);
	TestTrue(TEXT("The game's own HUD from the server is kept"), HudIs(ModuleHUDClass));
	return true;
}

#endif
