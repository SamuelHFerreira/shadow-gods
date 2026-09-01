#include "Core/ShadowGodsGameMode.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsPlayerController.h"
#include "Characters/ShadowGodsPlayerCharacter.h"

AShadowGodsGameMode::AShadowGodsGameMode()
{
	PlayerStateClass = AShadowGodsPlayerState::StaticClass();
	GameStateClass = AShadowGodsGameState::StaticClass();
	PlayerControllerClass = AShadowGodsPlayerController::StaticClass();

	// Placeholder default - point this at a Blueprint child with a skeletal mesh + anim blueprint
	// once character art exists (see GDD non-goals: no 3D art/animation this phase). Compiles and
	// is testable as-is (capsule + no visible mesh).
	DefaultPawnClass = AShadowGodsPlayerCharacter::StaticClass();
}
