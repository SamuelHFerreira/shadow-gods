#include "World/ShadowGodsWorldVariantComponent.h"
#include "Core/ShadowGodsGameState.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

UShadowGodsWorldVariantComponent::UShadowGodsWorldVariantComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UShadowGodsWorldVariantComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UShadowGodsWorldVariantComponent, RequiredWorldEvents, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(UShadowGodsWorldVariantComponent, BlockedByWorldEvents, COND_InitialOnly);
}

bool UShadowGodsWorldVariantComponent::IsActiveUnder(const TArray<FName>& Required, const TArray<FName>& Blocked, const FGameplayTagContainer& WorldStateTags)
{
	auto Happened = [&WorldStateTags](FName Event)
	{
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(Event, false);
		return Tag.IsValid() && WorldStateTags.HasTagExact(Tag);
	};
	for (const FName& Event : Required)
	{
		if (!Happened(Event))
		{
			return false;
		}
	}
	for (const FName& Event : Blocked)
	{
		if (Happened(Event))
		{
			return false;
		}
	}
	return true;
}

void UShadowGodsWorldVariantComponent::BeginPlay()
{
	Super::BeginPlay();
	TryBind();
	Refresh();
}

void UShadowGodsWorldVariantComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AShadowGodsGameState* GameState = BoundGameState.Get())
	{
		GameState->OnWorldStateTagsChanged.Remove(TagsChangedHandle);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BindTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void UShadowGodsWorldVariantComponent::TryBind()
{
	UWorld* World = GetWorld();
	if (!World || BoundGameState.IsValid())
	{
		return;
	}
	if (AShadowGodsGameState* GameState = World->GetGameState<AShadowGodsGameState>())
	{
		BoundGameState = GameState;
		TagsChangedHandle = GameState->OnWorldStateTagsChanged.AddUObject(this, &UShadowGodsWorldVariantComponent::HandleWorldStateTagsChanged);
		World->GetTimerManager().ClearTimer(BindTimer);
		Refresh();
	}
	else if (!BindTimer.IsValid())
	{
		World->GetTimerManager().SetTimer(BindTimer, FTimerDelegate::CreateUObject(this, &UShadowGodsWorldVariantComponent::TryBind), 0.5f, true);
	}
}

void UShadowGodsWorldVariantComponent::Refresh()
{
	const AShadowGodsGameState* GameState = BoundGameState.Get();
	HandleWorldStateTagsChanged(GameState ? GameState->WorldStateTags : FGameplayTagContainer());
}

void UShadowGodsWorldVariantComponent::HandleWorldStateTagsChanged(const FGameplayTagContainer& WorldStateTags)
{
	Apply(IsActiveUnder(RequiredWorldEvents, BlockedByWorldEvents, WorldStateTags));
}

void UShadowGodsWorldVariantComponent::Apply(bool bInActive)
{
	AActor* Owner = GetOwner();
	if (!Owner || (bApplied && bInActive == bActive))
	{
		return;
	}
	bApplied = true;
	bActive = bInActive;
	Owner->SetActorHiddenInGame(!bActive);
	Owner->SetActorEnableCollision(bActive);
	// A hidden character sleeps; one that shows wakes unless its whole site sleeps (no player there).
	if (UShadowGodsSliceWorldSubsystem* Sites = UShadowGodsSliceWorldSubsystem::Get(this))
	{
		Sites->RefreshActorSleep(*Owner);
	}
}
