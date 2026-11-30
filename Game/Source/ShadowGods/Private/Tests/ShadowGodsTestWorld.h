#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "AI/NavigationSystemBase.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"

/**
 * A throwaway game world with its own GameInstance (so GameInstance subsystems such as the data
 * and progression subsystems exist) for automation tests. Worlds named "ShadowGodsUnitTest*"
 * skip the runtime vertical-slice build; pass bBuildSlice to get the full Emberfall Vale.
 * bWithNavigation gives the world its navigation system first, as a game world has, so the sites
 * register their navigable bounds with it (test worlds otherwise have none).
 */
struct FShadowGodsTestWorld
{
	UGameInstance* GameInstance = nullptr;
	UWorld* World = nullptr;

	explicit FShadowGodsTestWorld(bool bBuildSlice = false, bool bWithNavigation = false)
	{
		GameInstance = NewObject<UGameInstance>(GEngine);
		GameInstance->AddToRoot();
		GameInstance->InitializeStandalone(bBuildSlice ? FName(TEXT("ShadowGodsSliceTest")) : FName(TEXT("ShadowGodsUnitTest")));
		World = GameInstance->GetWorld();
		if (bWithNavigation)
		{
			FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode);
		}

		// The project's real game mode (GlobalDefaultGameMode), so BeginPlay dispatches to actors
		// and a GameState (difficulty, world-state tags) exists - as in a real session.
		const FURL URL;
		World->SetGameMode(URL);
		World->InitializeActorsForPlay(URL);
		World->BeginPlay();
	}

	~FShadowGodsTestWorld()
	{
		if (World)
		{
			World->BeginTearingDown();
			for (FActorIterator It(World); It; ++It)
			{
				It->Destroy();
			}
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		if (GameInstance)
		{
			GameInstance->Shutdown();
			GameInstance->RemoveFromRoot();
		}
	}

	template <typename T>
	T* Spawn(const FVector& Location = FVector::ZeroVector, const FRotator& Rotation = FRotator::ZeroRotator)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return World->SpawnActor<T>(T::StaticClass(), Location, Rotation, Params);
	}
};

#endif
