#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ShadowGodsNpcDialogueProvider.generated.h"

DECLARE_DELEGATE_OneParam(FShadowGodsNpcDialogueDelegate, const FString& /*ResponseLine*/);

/**
 * Abstract interface the dedicated server uses to reach the Control Plane's NPC/LLM endpoints,
 * without this always-compiled ShadowGods module depending on the server-only
 * ShadowGodsControlPlaneClient module (see ShadowGods.uproject module types - that would be a
 * circular dependency, since ShadowGodsControlPlaneClient already depends on ShadowGods).
 * UShadowGodsControlPlaneNpcProvider (in ShadowGodsControlPlaneClient) is the only concrete
 * subclass, so it's the only one ever instantiated - on a Client build, where that module isn't
 * even compiled in, GetSubsystem<UShadowGodsNpcDialogueProvider>() simply returns nullptr, which
 * is correct since only the server ever initiates these calls.
 */
UCLASS(Abstract)
class SHADOWGODS_API UShadowGodsNpcDialogueProvider : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Fire-and-forget: OnComplete always fires with either a real line or a fallback line - dialogue latency/outages must never block gameplay. */
	virtual void RequestDialogue(const FString& NpcControlPlaneId, const FString& PlayerId, const FString& PlayerLine, const TArray<FString>& WorldContextTags, FShadowGodsNpcDialogueDelegate OnComplete) {}

	/** Registers an NPC the server spawned dynamically at runtime so it appears in the admin panel's NPCs tab. OnComplete receives the new Control Plane id (empty string on failure). */
	virtual void RegisterDynamicNpc(const FString& DisplayName, const FString& SystemPrompt, const TArray<FString>& LoreTags, TFunction<void(const FString& /*ControlPlaneId*/)> OnComplete) {}
};
