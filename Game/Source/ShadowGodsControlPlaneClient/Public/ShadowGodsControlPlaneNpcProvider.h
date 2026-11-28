#pragma once

#include "CoreMinimal.h"
#include "Net/ShadowGodsNpcDialogueProvider.h"
#include "ShadowGodsControlPlaneNpcProvider.generated.h"

/**
 * Concrete UShadowGodsNpcDialogueProvider backed by real HTTP calls to the Node.js Control Plane.
 * Reads its base URL and shared secret from environment variables
 * (SHADOWGODS_CONTROL_PLANE_URL, SHADOWGODS_SERVER_SHARED_SECRET) rather than hardcoding them -
 * see Game/Docs/control-plane-integration.md for how to set these when launching the dedicated
 * server. Falls back to http://localhost:8787 for local same-machine testing.
 * SHADOWGODS_NPC_DIALOGUE_TIMEOUT_SECONDS (default 6) lengthens the dialogue request timeout for
 * the agent-bridge test mode, where a test agent rather than the LLM API composes each line.
 */
UCLASS()
class SHADOWGODSCONTROLPLANECLIENT_API UShadowGodsControlPlaneNpcProvider : public UShadowGodsNpcDialogueProvider
{
	GENERATED_BODY()

public:
	/**
	 * Only the dedicated server talks to the Control Plane (it holds the shared secret). The
	 * ServerOnly module type does not keep this out of Game-target builds, so gate here as well.
	 * GIsEditor keeps standalone/PIE testing working.
	 */
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void RequestDialogue(const FString& NpcControlPlaneId, const FString& PlayerId, const FString& PlayerLine, const TArray<FString>& WorldContextTags, FShadowGodsNpcDialogueDelegate OnComplete) override;
	virtual void RegisterDynamicNpc(const FString& DisplayName, const FString& SystemPrompt, const TArray<FString>& LoreTags, TFunction<void(const FString&)> OnComplete) override;

private:
	FString ControlPlaneBaseUrl;
	FString ServerSharedSecret;
	float DialogueTimeoutSeconds = 6.f;

	/** Identifies this server process to the Control Plane when registering dynamic NPCs. */
	FString ServerSessionId;
};
