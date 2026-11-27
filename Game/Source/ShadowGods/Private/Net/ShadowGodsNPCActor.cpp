#include "Net/ShadowGodsNPCActor.h"
#include "Net/ShadowGodsNpcDialogueProvider.h"
#include "GameFramework/PlayerState.h"
#include "Engine/GameInstance.h"
#include "ShadowGods.h"

AShadowGodsNPCActor::AShadowGodsNPCActor()
{
	bReplicates = true;
}

void AShadowGodsNPCActor::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority() || !bIsDynamicallySpawned || !NpcControlPlaneId.IsEmpty())
	{
		return;
	}

	UShadowGodsNpcDialogueProvider* Provider = GetGameInstance() ? GetGameInstance()->GetSubsystem<UShadowGodsNpcDialogueProvider>() : nullptr;
	if (!Provider)
	{
		return;
	}

	TWeakObjectPtr<AShadowGodsNPCActor> WeakThis(this);
	Provider->RegisterDynamicNpc(DisplayName, SystemPrompt, LoreTags, [WeakThis](const FString& ControlPlaneId)
	{
		if (AShadowGodsNPCActor* StrongThis = WeakThis.Get())
		{
			StrongThis->NpcControlPlaneId = ControlPlaneId;
		}
	});
}

void AShadowGodsNPCActor::OnInteract_Implementation(APawn* Interactor)
{
	if (!HasAuthority() || NpcControlPlaneId.IsEmpty() || !Interactor)
	{
		return;
	}

	UShadowGodsNpcDialogueProvider* Provider = GetGameInstance() ? GetGameInstance()->GetSubsystem<UShadowGodsNpcDialogueProvider>() : nullptr;
	if (!Provider)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("AShadowGodsNPCActor::OnInteract: no dialogue provider available (client build, or Control Plane unreachable)."));
		return;
	}

	const APlayerState* InteractorState = Interactor->GetPlayerState();
	const FString PlayerId = InteractorState ? InteractorState->GetUniqueId().ToString() : Interactor->GetName();

	// No chat-input UI exists yet (see GDD non-goals) - a fixed opening line still proves the full
	// interact -> server -> Control Plane -> LLM -> response pipeline end-to-end.
	Provider->RequestDialogue(NpcControlPlaneId, PlayerId, TEXT("Hello."), TArray<FString>(),
		FShadowGodsNpcDialogueDelegate::CreateWeakLambda(this, [this](const FString& Line)
		{
			HandleDialogueLine(Line);
		}));
}

void AShadowGodsNPCActor::HandleDialogueLine(const FString& Line)
{
	UE_LOG(LogShadowGods, Log, TEXT("NPC '%s' (%s) replied (%d chars)."), *NpcControlPlaneId, *GetName(), Line.Len());
	MulticastDialogueLine(Line);
}

void AShadowGodsNPCActor::MulticastDialogueLine_Implementation(const FString& Line)
{
	OnDialogueLineReceived(Line);
}
