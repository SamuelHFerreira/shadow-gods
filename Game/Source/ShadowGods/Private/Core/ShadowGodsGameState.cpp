#include "Core/ShadowGodsGameState.h"
#include "Net/UnrealNetwork.h"

void AShadowGodsGameState::SetWorldStateTag(FGameplayTag Tag, bool bActive)
{
	if (!HasAuthority())
	{
		return;
	}

	if (bActive)
	{
		WorldStateTags.AddTag(Tag);
	}
	else
	{
		WorldStateTags.RemoveTag(Tag);
	}
}

void AShadowGodsGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AShadowGodsGameState, WorldStateTags);
	DOREPLIFETIME(AShadowGodsGameState, EclipseTimerSeconds);
	DOREPLIFETIME(AShadowGodsGameState, Difficulty);
}
