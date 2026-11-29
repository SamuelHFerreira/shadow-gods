#include "Net/ShadowGodsNPCActor.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Art/ShadowGodsCharacterArtComponent.h"
#include "Net/ShadowGodsNpcDialogueProvider.h"
#include "Core/ShadowGodsGameMode.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsMessages.h"
#include "Core/ShadowGodsPlayerController.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Items/ShadowGodsVendorComponent.h"
#include "Quests/ShadowGodsQuestSubsystem.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "ShadowGods.h"

namespace ShadowGodsNpc
{
	/** Clients within this distance of the NPC see its LLM-voiced lines in their message feed. */
	static constexpr float HearingDistance = 2000.f;
}

AShadowGodsNPCActor::AShadowGodsNPCActor()
{
	bReplicates = true;

	Collision = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Collision"));
	Collision->InitCapsuleSize(45.f, 95.f);
	Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Collision;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(Collision);
	BodyMesh->SetStaticMesh(CylinderMesh.Object);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -20.f));
	BodyMesh->SetRelativeScale3D(FVector(0.8f, 0.8f, 1.5f));
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	HeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadMesh"));
	HeadMesh->SetupAttachment(Collision);
	HeadMesh->SetStaticMesh(SphereMesh.Object);
	HeadMesh->SetRelativeLocation(FVector(0.f, 0.f, 77.f));
	HeadMesh->SetRelativeScale3D(FVector(0.45f));
	HeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (ShapeMaterial.Object)
	{
		BodyMesh->SetMaterial(0, ShapeMaterial.Object);
		HeadMesh->SetMaterial(0, ShapeMaterial.Object);
	}

	Vendor = CreateDefaultSubobject<UShadowGodsVendorComponent>(TEXT("Vendor"));
}

void AShadowGodsNPCActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AShadowGodsNPCActor, QuestNpcID);
	DOREPLIFETIME(AShadowGodsNPCActor, NpcRole);
	DOREPLIFETIME(AShadowGodsNPCActor, DisplayName);
	DOREPLIFETIME(AShadowGodsNPCActor, bAwaitingDialogue);
	DOREPLIFETIME(AShadowGodsNPCActor, ArtLook);
}

void AShadowGodsNPCActor::BeginPlay()
{
	Super::BeginPlay();

	if (GetNetMode() != NM_DedicatedServer && BodyMesh)
	{
		if (UMaterialInstanceDynamic* Material = BodyMesh->CreateDynamicMaterialInstance(0))
		{
			Material->SetVectorParameterValue(TEXT("Color"), BodyColor);
			HeadMesh->SetMaterial(0, Material);
		}

		// The art layer: dressed figures for the people; the shrine itself is part of the level art.
		const UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(this);
		if (Art && Art->IsAvailable())
		{
			bool bHidePlaceholder = NpcRole == EShadowGodsNpcRole::Shrine || NpcRole == EShadowGodsNpcRole::Fixture;
			if (!bHidePlaceholder)
			{
				const FName Look = !ArtLook.IsNone() ? ArtLook : (NpcRole == EShadowGodsNpcRole::Vendor ? FName(TEXT("Npc_Trader")) : FName(TEXT("Npc_Herald")));
				bHidePlaceholder = UShadowGodsCharacterArtComponent::AddToFigure(this, Collision, Collision->GetUnscaledCapsuleHalfHeight(), Look) != nullptr;
			}
			if (bHidePlaceholder)
			{
				BodyMesh->SetVisibility(false);
				HeadMesh->SetVisibility(false);
			}
		}
	}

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

FText AShadowGodsNPCActor::GetInteractPrompt_Implementation() const
{
	switch (NpcRole)
	{
	case EShadowGodsNpcRole::Shrine:
		return FText::FromString(FString::Printf(TEXT("Rest at %s"), *DisplayName));
	case EShadowGodsNpcRole::Vendor:
		return FText::FromString(FString::Printf(TEXT("Trade with %s"), *DisplayName));
	case EShadowGodsNpcRole::Ferry:
		return FText::FromString(FString::Printf(TEXT("Take the ferry (%s)"), *DisplayName));
	case EShadowGodsNpcRole::Fixture:
		return FText::FromString(FString::Printf(TEXT("Use %s"), *DisplayName));
	case EShadowGodsNpcRole::Storyteller:
	default:
		return FText::FromString(FString::Printf(TEXT("Talk to %s"), *DisplayName));
	}
}

void AShadowGodsNPCActor::OnInteract_Implementation(APawn* Interactor)
{
	if (!HasAuthority() || !Interactor)
	{
		return;
	}

	AShadowGodsPlayerState* PlayerState = Interactor->GetPlayerState<AShadowGodsPlayerState>();
	UWorld* World = GetWorld();
	if (!PlayerState || !World)
	{
		return;
	}

	TArray<FString> Lines;
	if (UShadowGodsQuestSubsystem* Quests = UShadowGodsQuestSubsystem::Get(this))
	{
		Quests->NotifyTalkedTo(PlayerState, QuestNpcID, DisplayName, Lines);
	}

	switch (NpcRole)
	{
	case EShadowGodsNpcRole::Shrine:
		if (AShadowGodsGameMode* GameMode = World->GetAuthGameMode<AShadowGodsGameMode>())
		{
			GameMode->RestAtShrine(PlayerState, RespawnPointID);
		}
		break;

	case EShadowGodsNpcRole::Vendor:
		if (AShadowGodsPlayerController* Controller = Cast<AShadowGodsPlayerController>(Interactor->GetController()))
		{
			Controller->ClientOpenShop(this);
		}
		break;

	case EShadowGodsNpcRole::Ferry:
	{
		// The airship ride: the screen goes dark, and comes back up at the other mooring.
		const UShadowGodsSliceWorldSubsystem* Slice = World->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
		FVector Destination;
		if (Slice && Slice->GetPointOfInterest(FerryDestinationID, Destination))
		{
			const FRotator Facing(0.f, FerryArrivalYaw, 0.f);
			if (APlayerController* Controller = Cast<APlayerController>(Interactor->GetController()))
			{
				Controller->ClientSetCameraFade(true, FColor::Black, FVector2D(1.f, 0.f), 1.6f, false, false);
				Controller->ClientSetRotation(Facing);
			}
			Interactor->TeleportTo(Destination + FVector(0.f, 0.f, 20.f), Facing, false, true);
			if (!FerryVoyageLine.IsEmpty())
			{
				ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::System, TEXT("Ferry"), FerryVoyageLine);
			}
		}
		break;
	}

	case EShadowGodsNpcRole::Storyteller:
	case EShadowGodsNpcRole::Fixture:
	default:
		break;
	}

	if (Lines.Num() == 0 && FallbackLines.Num() > 0)
	{
		Lines.Add(FallbackLines[NextFallbackLine % FallbackLines.Num()]);
		++NextFallbackLine;
	}

	for (const FString& Line : Lines)
	{
		ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Dialogue, DisplayName, Line);
	}

	RequestLlmLine(Interactor);
}

void AShadowGodsNPCActor::RequestLlmLine(APawn* Interactor)
{
	if (NpcControlPlaneId.IsEmpty() || bAwaitingDialogue)
	{
		return;
	}

	UShadowGodsNpcDialogueProvider* Provider = GetGameInstance() ? GetGameInstance()->GetSubsystem<UShadowGodsNpcDialogueProvider>() : nullptr;
	if (!Provider)
	{
		// Standalone/client builds have no Control Plane client - the authored lines above already played.
		return;
	}

	const APlayerState* InteractorState = Interactor->GetPlayerState();
	const FString PlayerId = InteractorState ? InteractorState->GetUniqueId().ToString() : Interactor->GetName();

	// What the player has done so far, so the LLM-voiced NPC can react to it.
	TArray<FString> WorldContextTags;
	if (const AShadowGodsPlayerState* PlayerState = Cast<AShadowGodsPlayerState>(InteractorState))
	{
		for (const FGameplayTag& Tag : PlayerState->CompletedQuestTags)
		{
			WorldContextTags.Add(Tag.ToString());
		}
	}
	if (const AShadowGodsGameState* GameState = GetWorld() ? GetWorld()->GetGameState<AShadowGodsGameState>() : nullptr)
	{
		for (const FGameplayTag& Tag : GameState->WorldStateTags)
		{
			WorldContextTags.Add(Tag.ToString());
		}
	}

	// No chat-input UI exists yet (see GDD non-goals) - a fixed opening line still proves the full
	// interact -> server -> Control Plane -> LLM -> response pipeline end-to-end.
	// The provider always completes (with a fallback line on any failure), which clears the flag.
	bAwaitingDialogue = true;
	Provider->RequestDialogue(NpcControlPlaneId, PlayerId, TEXT("Hello."), WorldContextTags,
		FShadowGodsNpcDialogueDelegate::CreateWeakLambda(this, [this](const FString& Line)
		{
			HandleDialogueLine(Line);
		}));
}

void AShadowGodsNPCActor::HandleDialogueLine(const FString& Line)
{
	UE_LOG(LogShadowGods, Log, TEXT("NPC '%s' (%s) replied (%d chars)."), *NpcControlPlaneId, *GetName(), Line.Len());
	bAwaitingDialogue = false;
	MulticastDialogueLine(Line);
}

void AShadowGodsNPCActor::MulticastDialogueLine_Implementation(const FString& Line)
{
	OnDialogueLineReceived(Line);

	// Show the line to local players close enough to hear it.
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AShadowGodsPlayerController* Controller = Cast<AShadowGodsPlayerController>(It->Get());
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (Controller && Controller->IsLocalController() && Pawn
			&& FVector::Dist(Pawn->GetActorLocation(), GetActorLocation()) <= ShadowGodsNpc::HearingDistance)
		{
			Controller->AddLocalMessage(EShadowGodsMessageKind::Dialogue, DisplayName, Line);
		}
	}
}
