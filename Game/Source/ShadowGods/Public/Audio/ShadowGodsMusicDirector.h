#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Core/ShadowGodsMessages.h"
#include "World/ShadowGodsSliceLayout.h"
#include "ShadowGodsMusicDirector.generated.h"

class UAudioComponent;
class AShadowGodsEnemyCharacterBase;

/**
 * The local player's music and ambience (client-side). Music follows the fight - exploration,
 * combat while an engaged enemy is near (held a few seconds after it ends), the boss theme while
 * a boss is engaged - with crossfades; it falls silent at death under the death stinger and
 * returns at the shrine. The ambience bed follows the area (open land, Millhaven, Thornhollow
 * Wood, the barrow). Short stingers mark quests, level-ups and a boss's fall, and interface
 * sounds answer HUD messages and menu keys; music ducks under stingers.
 *
 * -SGAudioCapture=<seconds> records the game's whole audio output to
 * Saved/AudioCaptures/<-SGAudioCaptureName, default "capture">.wav, for checking the mix offline.
 */
UCLASS()
class SHADOWGODS_API UShadowGodsMusicDirector : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UShadowGodsMusicDirector* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** A HUD message reached the local player (AShadowGodsPlayerController::AddLocalMessage). */
	void OnMessage(EShadowGodsMessageKind Kind, const FString& Speaker, const FString& Text);

	/** An interface sound (menu keys). */
	void PlayInterface(FName Sound);

private:
	enum class EMood : uint8 { None, Explore, Combat, Boss, Silent };

	void SetMood(EMood NewMood);
	void SetAmbience(ShadowGodsSliceLayout::EArea NewArea);
	void Stinger(FName Sound);
	void ScanThreats(double Now, const FVector& Center);
	void TickCapture(double RealNow);

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Music;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Ambience;

	bool bStarted = false;
	EMood Mood = EMood::None;
	ShadowGodsSliceLayout::EArea Area = ShadowGodsSliceLayout::EArea::Open;
	bool bHasArea = false;
	double LastCombatTime = -100.0;
	double LastBossTime = -100.0;
	double NextScanTime = 0.0;
	double DuckUntil = 0.0;
	float Duck = 1.f;
	bool bLocalDead = false;
	TArray<TWeakObjectPtr<AShadowGodsEnemyCharacterBase>> EngagedBosses;

	float CaptureSeconds = 0.f;
	double CaptureStartAt = -1.0;
	double CaptureStopAt = -1.0;
};
