#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ShadowGodsNpcDialogueProvider.generated.h"

DECLARE_DELEGATE_OneParam(FShadowGodsNpcDialogueDelegate, const FString& /*ResponseLine*/);

/** What a dialogue request tells the Control Plane about the player (the world-context tags), and the limits the Control Plane puts on it. */
namespace ShadowGodsNpcDialogue
{
	/**
	 * What POST /api/npcs/:id/dialogue accepts (ControlPlane/src/schemas/dialogue.ts). A request over
	 * either limit is rejected with a 400, which the player sees as the NPC's canned line. The
	 * Control Plane's tests (test/dialogue.test.ts) read these two numbers from this file, so change
	 * them together with the schema.
	 */
	constexpr int32 MaxWorldContextTags = 20;
	constexpr int32 MaxWorldContextTagLength = 120;

	/**
	 * The tags that tell an NPC what the player has done, most relevant first: the newest completed
	 * quest and the newest world event, then the next newest of each, and so on back through time,
	 * so a long history of one kind never crowds out the other. (A tag container keeps its tags in
	 * the order they were added, so the newest are at the back.)
	 */
	SHADOWGODS_API TArray<FString> BuildWorldContextTags(const FGameplayTagContainer& CompletedQuests, const FGameplayTagContainer& WorldEvents);

	/**
	 * Cuts Tags down to what the Control Plane accepts: drops any empty or over-long tag, then keeps
	 * the first MaxWorldContextTags (callers list the most relevant first). Returns how many it dropped.
	 */
	SHADOWGODS_API int32 FitWorldContextTags(TArray<FString>& Tags);

	/**
	 * The JSON body of POST /api/npcs/:id/dialogue: exactly the keys playerId, playerLine and
	 * worldContextTags (the schema is strict), with the tags cut by FitWorldContextTags so they are always
	 * inside the Control Plane's limits. Logs when it cuts. playerId (1-200 characters) and playerLine
	 * (1-2000) are sent as given. A provider builds its request with this.
	 */
	SHADOWGODS_API FString MakeDialogueRequestBody(const FString& PlayerId, const FString& PlayerLine, const TArray<FString>& WorldContextTags);
}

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
	/**
	 * Fire-and-forget: OnComplete always fires with either a real line or a fallback line - dialogue latency/outages must never block gameplay.
	 * WorldContextTags lists what the player has done, most relevant first (ShadowGodsNpcDialogue::BuildWorldContextTags);
	 * an implementation builds its request with ShadowGodsNpcDialogue::MakeDialogueRequestBody, which sends as many as the
	 * Control Plane takes, from the front.
	 */
	virtual void RequestDialogue(const FString& NpcControlPlaneId, const FString& PlayerId, const FString& PlayerLine, const TArray<FString>& WorldContextTags, FShadowGodsNpcDialogueDelegate OnComplete) {}

	/** Registers an NPC the server spawned dynamically at runtime so it appears in the admin panel's NPCs tab. OnComplete receives the new Control Plane id (empty string on failure). */
	virtual void RegisterDynamicNpc(const FString& DisplayName, const FString& SystemPrompt, const TArray<FString>& LoreTags, TFunction<void(const FString& /*ControlPlaneId*/)> OnComplete) {}
};
