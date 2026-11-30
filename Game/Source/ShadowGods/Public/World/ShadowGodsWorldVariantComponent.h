#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "ShadowGodsWorldVariantComponent.generated.h"

/**
 * Shows its actor only while the world's events allow it (a roster or encounter row's
 * RequiredWorldEvents and BlockedByWorldEvents, see FST_NpcSpawn): otherwise the actor is hidden,
 * has no collision (so nobody can talk to it or hit it) and, for a character, sleeps (no ticks).
 * The server spawns every variant row; each machine applies the rule itself whenever
 * AShadowGodsGameState::OnWorldStateTagsChanged fires (the server when it sets a tag, clients when
 * the change arrives), so the look and the collision agree everywhere.
 */
UCLASS(ClassGroup = (ShadowGods))
class SHADOWGODS_API UShadowGodsWorldVariantComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShadowGodsWorldVariantComponent();

	/** Every one of these world events must have happened. */
	UPROPERTY(EditAnywhere, Replicated, Category = "ShadowGods|Variant")
	TArray<FName> RequiredWorldEvents;

	/** None of these may have happened. */
	UPROPERTY(EditAnywhere, Replicated, Category = "ShadowGods|Variant")
	TArray<FName> BlockedByWorldEvents;

	/** Whether the variant shows under WorldStateTags. Unknown event names never match. */
	static bool IsActiveUnder(const TArray<FName>& Required, const TArray<FName>& Blocked, const FGameplayTagContainer& WorldStateTags);

	/** Whether the actor shows now. */
	bool IsActive() const { return bActive; }

	/** Re-reads the world's events and shows or hides the actor. */
	void Refresh();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	void HandleWorldStateTagsChanged(const FGameplayTagContainer& WorldStateTags);
	void Apply(bool bInActive);
	/** Binds to the game state's delegate (a client may get its actors before the game state). */
	void TryBind();

	bool bActive = true;
	bool bApplied = false;
	FDelegateHandle TagsChangedHandle;
	TWeakObjectPtr<class AShadowGodsGameState> BoundGameState;
	FTimerHandle BindTimer;
};
