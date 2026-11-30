#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ShadowGodsHUD.generated.h"

class AShadowGodsCharacterBase;
class AShadowGodsPlayerCharacter;
class AShadowGodsPlayerController;
class AShadowGodsPlayerState;
class UFont;

/**
 * Canvas-drawn HUD for the vertical slice (no UMG assets needed): vitals, level/gold/potions,
 * the clock (day, time, phase of the day and weather), the tracked quest with a direction to its objective, a boss bar, enemy health bars and attack
 * telegraph warnings, the interaction prompt, the message feed, the death and completion screens,
 * and the start / talent / shop / voyage menus owned by AShadowGodsPlayerController.
 */
UCLASS()
class SHADOWGODSUI_API AShadowGodsHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawVitals(const AShadowGodsPlayerCharacter& Character, const AShadowGodsPlayerState& PlayerState);
	void DrawQuestTracker(const AShadowGodsPlayerCharacter& Character, const AShadowGodsPlayerState& PlayerState);
	/** Top right: "Day N · HH:MM", the sun or moon on its arc across the sky, the phase of the day and the weather. */
	void DrawClockPanel();
	void DrawEnemyInfo(const AShadowGodsPlayerCharacter& Character);
	void DrawInteractionPrompt(const AShadowGodsPlayerCharacter& Character);
	void DrawMessages(const AShadowGodsPlayerController& Controller);
	void DrawControls();
	void DrawDeathScreen();
	void DrawCompletionScreen(const AShadowGodsPlayerState& PlayerState);
	void DrawStartMenu(const AShadowGodsPlayerController& Controller);
	void DrawTalentMenu(const AShadowGodsPlayerController& Controller, const AShadowGodsPlayerState& PlayerState);
	void DrawShopMenu(const AShadowGodsPlayerController& Controller, const AShadowGodsPlayerState& PlayerState);
	void DrawVoyageMenu(const AShadowGodsPlayerController& Controller, const AShadowGodsPlayerState& PlayerState);

	void DrawBar(float X, float Y, float Width, float Height, float Fraction, const FLinearColor& Color, const FString& Label);
	void DrawPanel(float X, float Y, float Width, float Height, float Opacity = 0.6f);
	void DrawTextLine(const FString& Text, float X, float Y, const FLinearColor& Color, float Scale = 1.f, bool bCentered = false);
	float GetUIScale() const;

	void TrackDamage(const AShadowGodsPlayerCharacter& Character);
	void DrawDamageFeedback();

	struct FFloatingNumber
	{
		TWeakObjectPtr<AActor> Actor;
		float Amount = 0.f;
		double SpawnTime = 0.0;
		bool bHurtsPlayer = false;
	};
	TArray<FFloatingNumber> FloatingNumbers;
	TMap<TWeakObjectPtr<AShadowGodsCharacterBase>, float> LastKnownHealth;
	double PlayerHurtTime = -100.0;

	double FirstDrawTime = -1.0;

	/** Where the clock panel ends; the quest tracker starts below it. */
	float ClockPanelBottom = 0.f;
};
