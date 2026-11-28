#pragma once

#include "CoreMinimal.h"
#include "ShadowGodsMessages.generated.h"

class APlayerState;

/** What a HUD message is, so the HUD can style it (dialogue, quest updates, rewards, warnings). */
UENUM(BlueprintType)
enum class EShadowGodsMessageKind : uint8
{
	System,
	Dialogue,
	Quest,
	Reward,
	Warning
};

/** One line in the local player's message feed (client-side only, see AShadowGodsPlayerController). */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FShadowGodsMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Message")
	EShadowGodsMessageKind Kind = EShadowGodsMessageKind::System;

	UPROPERTY(BlueprintReadOnly, Category = "Message")
	FString Speaker;

	UPROPERTY(BlueprintReadOnly, Category = "Message")
	FString Text;

	/** Local real time the message arrived (FPlatformTime::Seconds). */
	double ReceivedAt = 0.0;
};

namespace ShadowGodsMessages
{
	/** Server-side: sends a message to the player owning PlayerState (no-op without a controller). */
	SHADOWGODS_API void Send(const APlayerState* PlayerState, EShadowGodsMessageKind Kind, const FString& Speaker, const FString& Text);
}
