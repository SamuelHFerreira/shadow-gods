#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "Interfaces/IHttpRequest.h"
#include "ShadowGodsBalanceSubsystem.generated.h"

/**
 * Self-polling (via FTSTicker, not driven by GameMode - see the plan's note on avoiding a
 * ShadowGods <-> ShadowGodsControlPlaneClient circular module dependency) client for the Control
 * Plane's live game-balance parameters. Abilities/GameplayEffects read tuned values through
 * GetBalanceFloat rather than hardcoded constants, so the game owner can retune balance from the
 * admin panel without a recompile.
 */
UCLASS()
class SHADOWGODSCONTROLPLANECLIENT_API UShadowGodsBalanceSubsystem : public UGameInstanceSubsystem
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
	virtual void Deinitialize() override;

	/** Returns DefaultValue if Key isn't known yet (e.g. before the first successful poll, or the Control Plane is unreachable). */
	UFUNCTION(BlueprintPure, Category = "ShadowGods|ControlPlane")
	float GetBalanceFloat(FName Key, float DefaultValue) const;

private:
	bool Tick(float DeltaTime);
	void RequestBalanceRefresh();
	void HandleBalanceResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bSucceeded);

	FString ControlPlaneBaseUrl;
	FString ServerSharedSecret;
	FTSTicker::FDelegateHandle TickerHandle;
	int32 LastKnownVersion = -1;

	TMap<FName, float> CachedParams;
};
