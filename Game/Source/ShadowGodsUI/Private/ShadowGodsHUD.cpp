#include "ShadowGodsHUD.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "Abilities/ShadowGodsNativeAbilities.h"
#include "Characters/ShadowGodsInteractable.h"
#include "Characters/ShadowGodsPlayerCharacter.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsPlayerController.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Items/ShadowGodsVendorComponent.h"
#include "Items/ShadowGodsVessels.h"
#include "Net/ShadowGodsNPCActor.h"
#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "Quests/ShadowGodsQuestSubsystem.h"
#include "Testing/ShadowGodsAutoPlayComponent.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "World/ShadowGodsVoyageSubsystem.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Engine/Canvas.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace ShadowGodsHUDStyle
{
	static const FLinearColor Text(0.95f, 0.92f, 0.85f);
	static const FLinearColor Muted(0.65f, 0.62f, 0.58f);
	static const FLinearColor Gold(1.f, 0.82f, 0.35f);
	static const FLinearColor Health(0.75f, 0.12f, 0.1f);
	static const FLinearColor Stamina(0.25f, 0.7f, 0.25f);
	static const FLinearColor Poise(0.85f, 0.75f, 0.2f);
	static const FLinearColor Mana(0.25f, 0.4f, 0.9f);
	static const FLinearColor Danger(1.f, 0.3f, 0.15f);
	static const FLinearColor Quest(0.95f, 0.8f, 0.45f);
	static const FLinearColor Dialogue(0.85f, 0.9f, 1.f);
	static const FLinearColor Reward(0.6f, 0.95f, 0.5f);

	static constexpr double MessageLifetimeSeconds = 12.0;
	static constexpr double ControlsHintSeconds = 40.0;
}

float AShadowGodsHUD::GetUIScale() const
{
	// The engine's medium font is small; scale it up so 720p stays readable.
	return Canvas ? FMath::Clamp(Canvas->ClipY / 800.f, 0.85f, 2.5f) : 1.f;
}

void AShadowGodsHUD::DrawPanel(float X, float Y, float Width, float Height, float Opacity)
{
	DrawRect(FLinearColor(0.02f, 0.02f, 0.03f, Opacity), X, Y, Width, Height);
}

void AShadowGodsHUD::DrawTextLine(const FString& Text, float X, float Y, const FLinearColor& Color, float Scale, bool bCentered)
{
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	const float FinalScale = Scale * GetUIScale();
	if (bCentered)
	{
		float Width = 0.f;
		float Height = 0.f;
		GetTextSize(Text, Width, Height, Font, FinalScale);
		X -= Width * 0.5f;
	}
	// Drop shadow keeps text legible over bright terrain.
	DrawText(Text, FLinearColor(0.f, 0.f, 0.f, 0.8f), X + 2.f, Y + 2.f, Font, FinalScale);
	DrawText(Text, Color, X, Y, Font, FinalScale);
}

void AShadowGodsHUD::DrawBar(float X, float Y, float Width, float Height, float Fraction, const FLinearColor& Color, const FString& Label)
{
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.65f), X - 2.f, Y - 2.f, Width + 4.f, Height + 4.f);
	DrawRect(Color * 0.3f, X, Y, Width, Height);
	DrawRect(Color, X, Y, Width * FMath::Clamp(Fraction, 0.f, 1.f), Height);
	if (!Label.IsEmpty())
	{
		DrawTextLine(Label, X + 6.f, Y + Height * 0.5f - 9.f * GetUIScale(), ShadowGodsHUDStyle::Text, 0.75f);
	}
}

void AShadowGodsHUD::DrawHUD()
{
	Super::DrawHUD();

	AShadowGodsPlayerController* Controller = Cast<AShadowGodsPlayerController>(PlayerOwner);
	if (!Controller || !Canvas)
	{
		return;
	}
	if (FirstDrawTime < 0.0)
	{
		FirstDrawTime = FPlatformTime::Seconds();
	}

	const AShadowGodsPlayerState* PlayerState = Controller->GetPlayerState<AShadowGodsPlayerState>();
	const AShadowGodsPlayerCharacter* Character = Cast<AShadowGodsPlayerCharacter>(Controller->GetPawn());

	if (Controller->GetOpenMenu() == EShadowGodsMenu::Start || !PlayerState || !PlayerState->bCharacterInitialized)
	{
		DrawStartMenu(*Controller);
		return;
	}

	if (Character)
	{
		TrackDamage(*Character);
		DrawDamageFeedback();
		DrawEnemyInfo(*Character);
		DrawVitals(*Character, *PlayerState);
		DrawClockPanel();
		DrawQuestTracker(*Character, *PlayerState);
		DrawInteractionPrompt(*Character);
	}
	DrawMessages(*Controller);
	DrawControls();

	if (const UShadowGodsAutoPlayComponent* AutoPlay = Controller->FindComponentByClass<UShadowGodsAutoPlayComponent>())
	{
		DrawTextLine(AutoPlay->GetStatusLine(), Canvas->ClipX * 0.5f, 8.f, ShadowGodsHUDStyle::Muted, 0.8f, true);
	}

	switch (Controller->GetOpenMenu())
	{
	case EShadowGodsMenu::Talents:
		DrawTalentMenu(*Controller, *PlayerState);
		break;
	case EShadowGodsMenu::Shop:
		DrawShopMenu(*Controller, *PlayerState);
		break;
	case EShadowGodsMenu::Voyage:
		DrawVoyageMenu(*Controller, *PlayerState);
		break;
	case EShadowGodsMenu::Pause:
	{
		const float S = GetUIScale();
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
		DrawTextLine(TEXT("PAUSED"), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.35f, ShadowGodsHUDStyle::Gold, 2.f, true);
		DrawTextLine(TEXT("[1] Resume     [2] Quit to desktop"), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.35f + 90.f * S, ShadowGodsHUDStyle::Text, 1.f, true);
		break;
	}
	default:
		break;
	}

	if (Character && Character->IsDead())
	{
		DrawDeathScreen();
	}
	else if (PlayerState->bCompletedVerticalSlice)
	{
		DrawCompletionScreen(*PlayerState);
	}
}

void AShadowGodsHUD::TrackDamage(const AShadowGodsPlayerCharacter& Character)
{
	// Health is replicated, so diffing it here gives hit feedback on clients too (the server-side
	// damage delegates don't reach them).
	const double Now = FPlatformTime::Seconds();
	for (TActorIterator<AShadowGodsCharacterBase> It(GetWorld()); It; ++It)
	{
		AShadowGodsCharacterBase* Other = *It;
		if (FVector::Dist(Other->GetActorLocation(), Character.GetActorLocation()) > 3000.f)
		{
			continue;
		}
		const float Health = Other->GetHealth();
		float& Last = LastKnownHealth.FindOrAdd(Other, Health);
		if (Health < Last - 0.5f)
		{
			const bool bIsPlayer = Other == &Character;
			FFloatingNumber& Number = FloatingNumbers.AddDefaulted_GetRef();
			Number.Actor = Other;
			Number.Amount = Last - Health;
			Number.SpawnTime = Now;
			Number.bHurtsPlayer = bIsPlayer;
			if (bIsPlayer)
			{
				PlayerHurtTime = Now;
			}
		}
		Last = Health;
	}
	FloatingNumbers.RemoveAll([Now](const FFloatingNumber& Number) { return !Number.Actor.IsValid() || Now - Number.SpawnTime > 1.0; });
}

void AShadowGodsHUD::DrawDamageFeedback()
{
	const double Now = FPlatformTime::Seconds();
	const float S = GetUIScale();

	// Red flash at the screen edges when hurt.
	const float Hurt = 1.f - static_cast<float>(Now - PlayerHurtTime) / 0.4f;
	if (Hurt > 0.f)
	{
		const FLinearColor Flash(0.6f, 0.f, 0.f, 0.35f * Hurt);
		const float Edge = 60.f * S;
		DrawRect(Flash, 0.f, 0.f, Canvas->ClipX, Edge);
		DrawRect(Flash, 0.f, Canvas->ClipY - Edge, Canvas->ClipX, Edge);
		DrawRect(Flash, 0.f, Edge, Edge, Canvas->ClipY - 2.f * Edge);
		DrawRect(Flash, Canvas->ClipX - Edge, Edge, Edge, Canvas->ClipY - 2.f * Edge);
	}

	for (const FFloatingNumber& Number : FloatingNumbers)
	{
		const AActor* Actor = Number.Actor.Get();
		if (!Actor || Number.bHurtsPlayer)
		{
			continue;
		}
		const float Age = static_cast<float>(Now - Number.SpawnTime);
		const FVector ScreenPosition = Project(Actor->GetActorLocation() + FVector(0.f, 0.f, 170.f + Age * 120.f), true);
		if (ScreenPosition.Z > 0.f)
		{
			FLinearColor Color = ShadowGodsHUDStyle::Gold;
			Color.A = 1.f - Age;
			DrawTextLine(FString::Printf(TEXT("%.0f"), Number.Amount), ScreenPosition.X, ScreenPosition.Y, Color, 1.2f, true);
		}
	}
}

void AShadowGodsHUD::DrawVitals(const AShadowGodsPlayerCharacter& Character, const AShadowGodsPlayerState& PlayerState)
{
	const float S = GetUIScale();
	const float X = 30.f * S;
	float Y = 30.f * S;
	const float Height = 22.f * S;

	auto Fraction = [](float Value, float Max) { return Max > 0.f ? Value / Max : 0.f; };

	DrawBar(X, Y, 360.f * S, Height, Fraction(Character.GetHealth(), Character.GetMaxHealth()), ShadowGodsHUDStyle::Health,
		FString::Printf(TEXT("HP %.0f / %.0f"), Character.GetHealth(), Character.GetMaxHealth()));
	Y += Height + 8.f * S;
	DrawBar(X, Y, 300.f * S, Height * 0.75f, Fraction(Character.GetStamina(), Character.GetMaxStamina()), ShadowGodsHUDStyle::Stamina,
		FString::Printf(TEXT("Stamina %.0f"), Character.GetStamina()));
	Y += Height * 0.75f + 8.f * S;
	DrawBar(X, Y, 220.f * S, Height * 0.5f, Fraction(Character.GetPoise(), Character.GetMaxPoise()), ShadowGodsHUDStyle::Poise, FString());
	Y += Height * 0.5f + 8.f * S;
	if (Character.GetMaxMana() > 0.f)
	{
		DrawBar(X, Y, 260.f * S, Height * 0.75f, Fraction(Character.GetMana(), Character.GetMaxMana()), ShadowGodsHUDStyle::Mana,
			FString::Printf(TEXT("Mana %.0f"), Character.GetMana()));
		Y += Height * 0.75f + 8.f * S;
	}

	const int32 Potions = PlayerState.InventoryComponent ? PlayerState.InventoryComponent->GetItemQuantity(UGA_DrinkPotion::PotionItemID) : 0;
	const int32 Tonics = PlayerState.InventoryComponent ? PlayerState.InventoryComponent->GetItemQuantity(UGA_DrinkTonic::TonicItemID) : 0;
	// At the level cap there is no next level to count towards.
	const FString Experience = PlayerState.CharacterLevel >= UShadowGodsProgressionSubsystem::MaxCharacterLevel
		? FString::Printf(TEXT("XP %d (max)"), PlayerState.Experience)
		: FString::Printf(TEXT("XP %d / %d"), PlayerState.Experience, UShadowGodsProgressionSubsystem::GetExperienceForLevel(PlayerState.CharacterLevel + 1));
	FString Line = FString::Printf(TEXT("Level %d   %s   Gold %d   Potions %d [F]"), PlayerState.CharacterLevel, *Experience, PlayerState.Currency, Potions);
	if (Tonics > 0)
	{
		Line += FString::Printf(TEXT("   Tonics %d [G]"), Tonics);
	}
	DrawTextLine(Line, X, Y, ShadowGodsHUDStyle::Gold, 0.85f);
	Y += 24.f * S;

	// The consumable slot, while a consumable is held: "Vent Salts x2 [C]   1/3 [V]".
	const TArray<FName> SlotConsumables = Character.GetSlotConsumables();
	const FName Selected = Character.GetSelectedConsumableID();
	if (SlotConsumables.Num() > 0 && !Selected.IsNone() && PlayerState.InventoryComponent)
	{
		FString Slot = FString::Printf(TEXT("%s x%d [C]"), *ShadowGodsItems::GetDisplayName(this, Selected), PlayerState.InventoryComponent->GetItemQuantity(Selected));
		if (SlotConsumables.Num() > 1)
		{
			Slot += FString::Printf(TEXT("   %d/%d [V]"), SlotConsumables.IndexOfByKey(Selected) + 1, SlotConsumables.Num());
		}
		DrawTextLine(Slot, X, Y, ShadowGodsHUDStyle::Reward, 0.85f);
		Y += 24.f * S;
	}

	if (const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(this); Data && Data->GetItems() && Character.GetEquippedItemIDs().Num() > 0)
	{
		TArray<FString> Names;
		for (const FName& ItemID : Character.GetEquippedItemIDs())
		{
			const FST_ItemDefinition* Item = Data->GetItems()->FindRow<FST_ItemDefinition>(ItemID, TEXT("HUD"), false);
			Names.Add(Item ? Item->DisplayName.ToString() : ItemID.ToString());
		}
		DrawTextLine(FString::Printf(TEXT("Gear: %s"), *FString::Join(Names, TEXT(", "))), X, Y, ShadowGodsHUDStyle::Muted, 0.75f);
		Y += 22.f * S;
	}
	if (PlayerState.TalentPoints > 0)
	{
		DrawTextLine(FString::Printf(TEXT("%d talent point(s) to spend - press T"), PlayerState.TalentPoints), X, Y, ShadowGodsHUDStyle::Reward, 0.85f);
		Y += 24.f * S;
	}

	if (Character.HasGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Staggered"), false)))
	{
		DrawTextLine(TEXT("STAGGERED"), X, Y, ShadowGodsHUDStyle::Poise, 1.f);
	}

	if (const AShadowGodsGameState* GameState = GetWorld()->GetGameState<AShadowGodsGameState>())
	{
		DrawTextLine(FString::Printf(TEXT("%s   Deaths %d"), *ShadowGodsDifficulty::ToString(GameState->Difficulty), PlayerState.Deaths), X, Canvas->ClipY - 40.f * S, ShadowGodsHUDStyle::Muted, 0.75f);
	}
}

void AShadowGodsHUD::DrawQuestTracker(const AShadowGodsPlayerCharacter& Character, const AShadowGodsPlayerState& PlayerState)
{
	const UShadowGodsQuestSubsystem* Quests = UShadowGodsQuestSubsystem::Get(this);
	const UShadowGodsSliceWorldSubsystem* Slice = GetWorld()->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
	if (!Quests)
	{
		return;
	}

	const float S = GetUIScale();
	const float Width = 470.f * S;
	const float X = Canvas->ClipX - Width - 30.f * S;
	float Y = FMath::Max(30.f * S, ClockPanelBottom + 20.f * S);

	TArray<const FShadowGodsQuestProgress*> Active;
	for (const FName& QuestID : Quests->GetQuestOrder())
	{
		const FShadowGodsQuestProgress* Entry = PlayerState.FindQuestProgress(QuestID);
		if (Entry && Entry->State == EShadowGodsQuestState::Active)
		{
			Active.Add(Entry);
		}
	}
	if (Active.Num() == 0)
	{
		return;
	}

	DrawPanel(X - 12.f * S, Y - 10.f * S, Width + 24.f * S, (34.f + 62.f * Active.Num()) * S);
	DrawTextLine(TEXT("QUESTS"), X, Y, ShadowGodsHUDStyle::Muted, 0.8f);
	Y += 26.f * S;

	const FShadowGodsQuestProgress* Tracked = Quests->GetTrackedQuest(&PlayerState, true);
	for (const FShadowGodsQuestProgress* Entry : Active)
	{
		const FST_QuestDefinition* Quest = Quests->FindQuest(Entry->QuestID);
		if (!Quest)
		{
			continue;
		}

		const bool bTracked = Entry == Tracked;
		FString Title = Quest->DisplayName.ToString();
		if (Quest->bOptional)
		{
			Title += TEXT(" (side)");
		}
		if (Quest->ObjectiveCount > 1)
		{
			Title += FString::Printf(TEXT("  %d/%d"), Entry->Progress, Quest->ObjectiveCount);
		}
		DrawTextLine(Title, X, Y, bTracked ? ShadowGodsHUDStyle::Quest : ShadowGodsHUDStyle::Text, 0.9f);
		Y += 24.f * S;

		FString Detail = Quest->ObjectiveText.ToString();
		FVector Location;
		if (Slice && Slice->GetPointOfInterest(Quest->ObjectiveLocationID, Location))
		{
			const FVector ToObjective = Location - Character.GetActorLocation();
			const float Meters = ToObjective.Size2D() / 100.f;
			const float CameraYaw = PlayerOwner ? PlayerOwner->GetControlRotation().Yaw : Character.GetActorRotation().Yaw;
			const float Relative = FRotator::NormalizeAxis(ToObjective.Rotation().Yaw - CameraYaw);
			const TCHAR* Direction = FMath::Abs(Relative) < 30.f ? TEXT("ahead") : FMath::Abs(Relative) > 150.f ? TEXT("behind you") : Relative > 0.f ? TEXT("to your right") : TEXT("to your left");
			Detail = FString::Printf(TEXT("%.0f m %s - %s"), Meters, Direction, *Detail);
		}
		if (Detail.Len() > 70)
		{
			Detail = Detail.Left(67) + TEXT("...");
		}
		DrawTextLine(Detail, X + 10.f * S, Y, ShadowGodsHUDStyle::Muted, 0.7f);
		Y += 38.f * S;
	}
}

void AShadowGodsHUD::DrawClockPanel()
{
	ClockPanelBottom = 0.f;
	const AShadowGodsGameState* GameState = GetWorld()->GetGameState<AShadowGodsGameState>();
	if (!GameState)
	{
		return;
	}
	const float S = GetUIScale();
	const float Hour = GameState->GetTimeOfDayHours();
	const bool bNight = GameState->IsNight();

	// Right-aligned with the quest panel below it.
	const float Width = 250.f * S;
	const float Height = 58.f * S;
	const float Right = Canvas->ClipX - 18.f * S;
	const float X = Right - Width;
	const float Y = 20.f * S;
	DrawPanel(X, Y, Width, Height);
	ClockPanelBottom = Y + Height;

	// The sky as an arc from the eastern horizon (left) to the western (right): the sun crosses it
	// from sunrise to sunset, the moon from sunset to sunrise.
	const float Radius = 21.f * S;
	const float CX = X + 14.f * S + Radius;
	const float CY = Y + Height - 13.f * S;
	const FLinearColor ArcColor(ShadowGodsHUDStyle::Muted.R, ShadowGodsHUDStyle::Muted.G, ShadowGodsHUDStyle::Muted.B, 0.55f);
	DrawLine(CX - Radius - 6.f * S, CY, CX + Radius + 6.f * S, CY, ArcColor, 1.f);
	constexpr int32 Segments = 16;
	for (int32 Index = 0; Index < Segments; Index += 2)
	{
		const float A0 = PI * Index / Segments;
		const float A1 = PI * (Index + 1) / Segments;
		DrawLine(CX - Radius * FMath::Cos(A0), CY - Radius * FMath::Sin(A0), CX - Radius * FMath::Cos(A1), CY - Radius * FMath::Sin(A1), ArcColor, 1.f);
	}
	const float SinceRise = bNight
		? FMath::Fmod(Hour - ShadowGodsWorldClock::SunsetHour + 24.f, 24.f) / (24.f - (ShadowGodsWorldClock::SunsetHour - ShadowGodsWorldClock::SunriseHour))
		: (Hour - ShadowGodsWorldClock::SunriseHour) / (ShadowGodsWorldClock::SunsetHour - ShadowGodsWorldClock::SunriseHour);
	const float Angle = PI * FMath::Clamp(SinceRise, 0.f, 1.f);
	const FVector2D Body(CX - Radius * FMath::Cos(Angle), CY - Radius * FMath::Sin(Angle));
	if (bNight)
	{
		// A crescent: a pale disc with the panel's dark bitten out of it.
		Canvas->K2_DrawPolygon(nullptr, Body, FVector2D(6.f * S), 20, FLinearColor(0.8f, 0.86f, 1.f));
		Canvas->K2_DrawPolygon(nullptr, Body + FVector2D(2.8f * S, -1.6f * S), FVector2D(5.f * S), 20, FLinearColor(0.035f, 0.035f, 0.05f));
	}
	else
	{
		for (int32 Ray = 0; Ray < 8; ++Ray)
		{
			const float RayAngle = Ray * PI / 4.f;
			const FVector2D Direction(FMath::Cos(RayAngle), FMath::Sin(RayAngle));
			const FVector2D From = Body + Direction * 7.5f * S;
			const FVector2D To = Body + Direction * 10.f * S;
			DrawLine(From.X, From.Y, To.X, To.Y, ShadowGodsHUDStyle::Gold, 1.5f);
		}
		Canvas->K2_DrawPolygon(nullptr, Body, FVector2D(5.5f * S), 20, ShadowGodsHUDStyle::Gold);
	}

	const float TextX = CX + Radius + 16.f * S;
	DrawTextLine(ShadowGodsWorldClock::FormatClock(GameState->GetDayNumber(), Hour), TextX, Y + 8.f * S, ShadowGodsHUDStyle::Text, 0.95f);
	DrawTextLine(FString::Printf(TEXT("%s \u00B7 %s"), *GameState->GetDayPhaseDisplayName().ToString(), *GameState->GetWeatherDisplayName().ToString()),
		TextX, Y + 33.f * S, ShadowGodsHUDStyle::Muted, 0.72f);
}

void AShadowGodsHUD::DrawEnemyInfo(const AShadowGodsPlayerCharacter& Character)
{
	const float S = GetUIScale();
	const AShadowGodsEnemyCharacterBase* Boss = nullptr;

	for (TActorIterator<AShadowGodsEnemyCharacterBase> It(GetWorld()); It; ++It)
	{
		const AShadowGodsEnemyCharacterBase* Enemy = *It;
		if (Enemy->IsDead() || Enemy->IsYielded())
		{
			continue;
		}
		const float Distance = FVector::Dist(Enemy->GetActorLocation(), Character.GetActorLocation());
		if (Distance > 2500.f)
		{
			continue;
		}

		const bool bEngaged = Enemy->HasGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("Combat.AggroState.Engaged"), false));
		if (Enemy->bIsBoss && bEngaged && (!Boss || Distance < FVector::Dist(Boss->GetActorLocation(), Character.GetActorLocation())))
		{
			Boss = Enemy;
		}

		// Small bar and telegraph warning over each nearby enemy.
		const FVector ScreenPosition = Project(Enemy->GetActorLocation() + FVector(0.f, 0.f, 150.f * Enemy->GetActorScale3D().Z), true);
		if (ScreenPosition.Z <= 0.f || Distance > 1800.f)
		{
			continue;
		}
		if (!Enemy->bIsBoss && (bEngaged || Enemy->GetHealthFraction() < 1.f))
		{
			DrawBar(ScreenPosition.X - 50.f * S, ScreenPosition.Y, 100.f * S, 8.f * S, Enemy->GetHealthFraction(), ShadowGodsHUDStyle::Health, FString());
		}
		if (Enemy->IsWindingUpAttack())
		{
			DrawTextLine(TEXT("!"), ScreenPosition.X, ScreenPosition.Y - 40.f * S, ShadowGodsHUDStyle::Danger, 2.f, true);
		}
		if (Character.GetLockOnTarget() == Enemy)
		{
			DrawTextLine(TEXT("[ ]"), ScreenPosition.X, ScreenPosition.Y + 14.f * S, ShadowGodsHUDStyle::Text, 1.f, true);
		}
	}

	if (Boss)
	{
		const float Width = 700.f * S;
		const float X = (Canvas->ClipX - Width) * 0.5f;
		const float Y = Canvas->ClipY - 140.f * S;
		DrawTextLine(Boss->EnemyDisplayName.ToString(), X, Y - 30.f * S, ShadowGodsHUDStyle::Text, 1.f);
		DrawBar(X, Y, Width, 16.f * S, Boss->GetHealthFraction(), ShadowGodsHUDStyle::Health, FString());
		if (Boss->YieldHealthFraction > 0.f)
		{
			// A gold notch where the boss will yield.
			DrawRect(ShadowGodsHUDStyle::Gold, X + Width * Boss->YieldHealthFraction - 1.5f * S, Y - 4.f * S, 3.f * S, 24.f * S);
		}
	}
}

void AShadowGodsHUD::DrawInteractionPrompt(const AShadowGodsPlayerCharacter& Character)
{
	AActor* Focused = Character.GetFocusedInteractable();
	if (!Focused || Character.IsDead())
	{
		return;
	}
	const FText Prompt = IShadowGodsInteractable::Execute_GetInteractPrompt(Focused);
	DrawTextLine(FString::Printf(TEXT("[E] %s"), *Prompt.ToString()), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.62f, ShadowGodsHUDStyle::Text, 1.f, true);
}

void AShadowGodsHUD::DrawMessages(const AShadowGodsPlayerController& Controller)
{
	const float S = GetUIScale();
	const double Now = FPlatformTime::Seconds();
	const TArray<FShadowGodsMessage>& Messages = Controller.GetMessages();

	TArray<const FShadowGodsMessage*> Visible;
	for (int32 Index = Messages.Num() - 1; Index >= 0 && Visible.Num() < 7; --Index)
	{
		if (Now - Messages[Index].ReceivedAt < ShadowGodsHUDStyle::MessageLifetimeSeconds)
		{
			Visible.Insert(&Messages[Index], 0);
		}
	}
	if (Visible.Num() == 0)
	{
		return;
	}

	const float X = 30.f * S;
	const float LineHeight = 24.f * S;
	float Y = Canvas->ClipY - 80.f * S - LineHeight * Visible.Num() * 1.5f;
	for (const FShadowGodsMessage* Message : Visible)
	{
		FLinearColor Color = ShadowGodsHUDStyle::Text;
		switch (Message->Kind)
		{
		case EShadowGodsMessageKind::Dialogue: Color = ShadowGodsHUDStyle::Dialogue; break;
		case EShadowGodsMessageKind::Quest: Color = ShadowGodsHUDStyle::Quest; break;
		case EShadowGodsMessageKind::Reward: Color = ShadowGodsHUDStyle::Reward; break;
		case EShadowGodsMessageKind::Warning: Color = ShadowGodsHUDStyle::Danger; break;
		default: break;
		}
		const float Age = static_cast<float>(Now - Message->ReceivedAt);
		Color.A = FMath::Clamp((static_cast<float>(ShadowGodsHUDStyle::MessageLifetimeSeconds) - Age) / 2.f, 0.f, 1.f);

		// Long dialogue lines wrap at roughly 95 characters.
		FString Text = Message->Speaker.IsEmpty() ? Message->Text : FString::Printf(TEXT("%s: %s"), *Message->Speaker, *Message->Text);
		while (!Text.IsEmpty())
		{
			FString Line = Text;
			if (Text.Len() > 95)
			{
				int32 Split = Text.Left(95).Find(TEXT(" "), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
				Split = Split > 40 ? Split : 95;
				Line = Text.Left(Split);
				Text = Text.Mid(Split).TrimStart();
			}
			else
			{
				Text.Reset();
			}
			DrawTextLine(Line, X, Y, Color, 0.75f);
			Y += LineHeight;
		}
	}
}

void AShadowGodsHUD::DrawControls()
{
	if (FPlatformTime::Seconds() - FirstDrawTime > ShadowGodsHUDStyle::ControlsHintSeconds)
	{
		return;
	}
	const float S = GetUIScale();
	DrawTextLine(TEXT("WASD move  Mouse look  LMB attack  RMB block  Shift dodge (hold: sprint)  Q/R/1/2 abilities  MMB lock-on"),
		Canvas->ClipX * 0.5f, Canvas->ClipY - 58.f * S, ShadowGodsHUDStyle::Muted, 0.7f, true);
	DrawTextLine(TEXT("F potion  G tonic  C use item  V next item  E interact  T talents"),
		Canvas->ClipX * 0.5f, Canvas->ClipY - 36.f * S, ShadowGodsHUDStyle::Muted, 0.7f, true);
}

void AShadowGodsHUD::DrawDeathScreen()
{
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawTextLine(TEXT("YOU DIED"), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.42f, FLinearColor(0.7f, 0.05f, 0.05f), 3.f, true);
	DrawTextLine(TEXT("You will wake at the shrine. The enemies you fought have recovered."), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.52f, ShadowGodsHUDStyle::Text, 0.9f, true);
}

void AShadowGodsHUD::DrawCompletionScreen(const AShadowGodsPlayerState& PlayerState)
{
	const float S = GetUIScale();
	const float Width = 760.f * S;
	const float X = (Canvas->ClipX - Width) * 0.5f;
	const float Y = Canvas->ClipY * 0.22f;
	DrawPanel(X, Y, Width, 230.f * S, 0.75f);
	DrawTextLine(TEXT("VERTICAL SLICE COMPLETE"), Canvas->ClipX * 0.5f, Y + 20.f * S, ShadowGodsHUDStyle::Gold, 1.8f, true);
	DrawTextLine(TEXT("You have earned an audience with King Eric."), Canvas->ClipX * 0.5f, Y + 80.f * S, ShadowGodsHUDStyle::Text, 0.9f, true);
	const int32 Minutes = FMath::FloorToInt(PlayerState.CompletionTimeSeconds / 60.f);
	const int32 Seconds = FMath::FloorToInt(PlayerState.CompletionTimeSeconds) % 60;
	DrawTextLine(FString::Printf(TEXT("Time %d:%02d   Deaths %d   Level %d   Enemies slain %d"), Minutes, Seconds, PlayerState.Deaths, PlayerState.CharacterLevel, PlayerState.EnemiesKilled),
		Canvas->ClipX * 0.5f, Y + 120.f * S, ShadowGodsHUDStyle::Quest, 0.9f, true);
	DrawTextLine(TEXT("Keep exploring: Duskwatch Tower still holds the cult's secrets."), Canvas->ClipX * 0.5f, Y + 170.f * S, ShadowGodsHUDStyle::Muted, 0.75f, true);
}

void AShadowGodsHUD::DrawStartMenu(const AShadowGodsPlayerController& Controller)
{
	const float S = GetUIScale();
	DrawRect(FLinearColor(0.03f, 0.02f, 0.02f, 0.92f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	const float CX = Canvas->ClipX * 0.5f;
	float Y = Canvas->ClipY * 0.18f;
	DrawTextLine(TEXT("SHADOW GODS"), CX, Y, ShadowGodsHUDStyle::Gold, 2.6f, true);
	Y += 90.f * S;
	DrawTextLine(TEXT("Emberfall Vale - vertical slice"), CX, Y, ShadowGodsHUDStyle::Muted, 1.f, true);
	Y += 80.f * S;

	if (Controller.GetOpenMenu() != EShadowGodsMenu::Start)
	{
		DrawTextLine(TEXT("Preparing your character..."), CX, Y, ShadowGodsHUDStyle::Text, 1.f, true);
		return;
	}

	auto DrawOptions = [this, CX, S, &Y](const FString& Title, const TArray<FString>& Options)
	{
		DrawTextLine(Title, CX, Y, ShadowGodsHUDStyle::Quest, 1.2f, true);
		Y += 50.f * S;
		for (int32 Index = 0; Index < Options.Num(); ++Index)
		{
			DrawTextLine(FString::Printf(TEXT("[%d]  %s"), Index + 1, *Options[Index]), CX, Y, ShadowGodsHUDStyle::Text, 1.f, true);
			Y += 38.f * S;
		}
	};

	switch (Controller.GetStartMenuStep())
	{
	case 0:
		DrawOptions(TEXT("Choose a difficulty"), {
			TEXT("Easy - slower, clearer enemy attacks; one attacker at a time; 5 potions"),
			TEXT("Normal - the intended challenge"),
			TEXT("Hard - faster, deadlier enemies; 2 potions") });
		break;
	case 1:
		DrawOptions(TEXT("Choose a class"), {
			TEXT("Warrior - sturdy, shield block, heavy strikes (recommended)"),
			TEXT("Cleric - mace and healing magic"),
			TEXT("Sorcerer - ranged arcane bolts, fragile"),
			TEXT("Rogue - fast daggers, shadow step"),
			TEXT("Sailor - cutlass and alchemical pistol; can rise to Captain in Galeport") });
		break;
	default:
		DrawOptions(TEXT("Choose a race"), {
			TEXT("Human - balanced"),
			TEXT("Dwarf - more poise and defense, slower"),
			TEXT("Halfling - faster, less health"),
			TEXT("Elf - more mana, less poise") });
		break;
	}
	Y += 20.f * S;
	DrawTextLine(TEXT("Press a number key.  Esc goes back."), CX, Y, ShadowGodsHUDStyle::Muted, 0.8f, true);

	// Controls and the one rule that matters, before the first fight.
	Y = Canvas->ClipY - 150.f * S;
	DrawTextLine(TEXT("WASD move - Mouse look - Left mouse attack - Right mouse block - Shift dodge - F potion"), CX, Y, ShadowGodsHUDStyle::Text, 0.8f, true);
	DrawTextLine(TEXT("E talk / trade / rest - Middle mouse lock on - Q R 1 2 abilities - T talents"), CX, Y + 30.f * S, ShadowGodsHUDStyle::Text, 0.8f, true);
	DrawTextLine(TEXT("A red  !  over an enemy means an attack is coming: dodge, block or step back - then strike."), CX, Y + 70.f * S, ShadowGodsHUDStyle::Danger, 0.8f, true);
}

void AShadowGodsHUD::DrawTalentMenu(const AShadowGodsPlayerController& Controller, const AShadowGodsPlayerState& PlayerState)
{
	const UShadowGodsProgressionSubsystem* Progression = GetGameInstance() ? GetGameInstance()->GetSubsystem<UShadowGodsProgressionSubsystem>() : nullptr;
	if (!Progression)
	{
		return;
	}

	const float S = GetUIScale();
	const TArray<FName> Options = Controller.GetTalentMenuOptions();
	const float Width = 900.f * S;
	const float X = (Canvas->ClipX - Width) * 0.5f;
	float Y = Canvas->ClipY * 0.15f;
	DrawPanel(X, Y, Width, (110.f + 34.f * FMath::Min(Options.Num(), 9)) * S, 0.85f);
	Y += 16.f * S;
	DrawTextLine(FString::Printf(TEXT("TALENTS - %d point(s) available"), PlayerState.TalentPoints), X + 20.f * S, Y, ShadowGodsHUDStyle::Gold, 1.1f);
	Y += 46.f * S;

	for (int32 Index = 0; Index < Options.Num() && Index < 9; ++Index)
	{
		const FST_TalentDefinition* Talent = Progression->FindTalent(Options[Index]);
		if (!Talent)
		{
			continue;
		}
		const bool bOwned = PlayerState.HasUnlockedTalent(Options[Index]);
		const FString Blocker = bOwned ? FString(TEXT("learned")) : Progression->GetPurchaseBlocker(&PlayerState, Options[Index]);
		const FLinearColor Color = bOwned ? ShadowGodsHUDStyle::Muted : Blocker.IsEmpty() ? ShadowGodsHUDStyle::Reward : ShadowGodsHUDStyle::Text;
		DrawTextLine(FString::Printf(TEXT("[%d] %s (%d pt) - %s"), Index + 1, *Talent->DisplayName.ToString(), Talent->PointCost,
			Blocker.IsEmpty() ? *Talent->Description.ToString() : *Blocker), X + 20.f * S, Y, Color, 0.8f);
		Y += 34.f * S;
	}
	DrawTextLine(TEXT("Number key: learn.  T or Esc: close."), X + 20.f * S, Y + 6.f * S, ShadowGodsHUDStyle::Muted, 0.75f);
}

void AShadowGodsHUD::DrawShopMenu(const AShadowGodsPlayerController& Controller, const AShadowGodsPlayerState& PlayerState)
{
	const AShadowGodsNPCActor* Vendor = Controller.GetShopVendor();
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(this);
	if (!Vendor || !Vendor->GetVendor())
	{
		return;
	}

	const UShadowGodsVendorComponent& Shop = *Vendor->GetVendor();
	const TArray<const FST_ShopEntry*> Stock = Shop.GetStock();
	const int32 Shown = FMath::Min(Stock.Num(), 9);
	// Ships get a second line: her size and crew, and the broker's word on her.
	int32 ShipLines = 0;
	for (int32 Index = 0; Index < Shown; ++Index)
	{
		ShipLines += ShadowGodsVessels::Find(Stock[Index]->ItemID) ? 1 : 0;
	}
	const float S = GetUIScale();
	const float Width = (ShipLines > 0 ? 1040.f : 640.f) * S;
	const float X = (Canvas->ClipX - Width) * 0.5f;
	float Y = Canvas->ClipY * 0.15f;
	DrawPanel(X, Y, Width, (110.f + 34.f * Shown + 26.f * ShipLines) * S, 0.85f);
	Y += 16.f * S;
	DrawTextLine(FString::Printf(TEXT("%s - you have %d gold"), *Vendor->DisplayName, PlayerState.Currency), X + 20.f * S, Y, ShadowGodsHUDStyle::Gold, 1.1f);
	Y += 46.f * S;

	for (int32 Index = 0; Index < Shown; ++Index)
	{
		const FST_ShopEntry& Entry = *Stock[Index];
		const FShadowGodsVesselInfo* Vessel = ShadowGodsVessels::Find(Entry.ItemID);
		const int32 Price = Shop.GetPrice(Entry, &PlayerState);
		const FString Blocker = Shop.GetPurchaseBlocker(&PlayerState, Entry.ItemID);
		const int32 Owned = PlayerState.InventoryComponent ? PlayerState.InventoryComponent->GetItemQuantity(Entry.ItemID) : 0;
		FString Line = FString::Printf(TEXT("[%d] %s - %d gold"), Index + 1, *ShadowGodsItems::GetDisplayName(this, Entry.ItemID), Price);
		if (Price < Entry.Price)
		{
			Line += FString::Printf(TEXT(" (Captain's price; list %d)"), Entry.Price);
		}
		if (Vessel)
		{
			// One of each ship; a restricted class says who may buy her.
			const FST_ItemDefinition* Item = (Data && Data->GetItems()) ? Data->GetItems()->FindRow<FST_ItemDefinition>(Entry.ItemID, TEXT("Shop"), false) : nullptr;
			if (Owned > 0)
			{
				Line += TEXT("   - yours");
			}
			else if (Item && Item->RestrictedToClassIDs.Num() > 0 && !Item->RestrictedToClassIDs.Contains(PlayerState.ClassID))
			{
				Line += TEXT("   - Captains only");
			}
		}
		else
		{
			Line += FString::Printf(TEXT("   (owned %d)"), Owned);
		}
		DrawTextLine(Line, X + 20.f * S, Y, Blocker.IsEmpty() ? ShadowGodsHUDStyle::Text : ShadowGodsHUDStyle::Muted, 0.85f);
		Y += 34.f * S;
		if (Vessel)
		{
			DrawTextLine(FString::Printf(TEXT("%.4g m, crew %s. %s"), Vessel->LengthMeters, Vessel->Crew, Vessel->RoleLine), X + 56.f * S, Y - 6.f * S, ShadowGodsHUDStyle::Muted, 0.65f);
			Y += 26.f * S;
		}
	}
	DrawTextLine(TEXT("Number key: buy one.  Esc: close."), X + 20.f * S, Y + 6.f * S, ShadowGodsHUDStyle::Muted, 0.75f);
}

void AShadowGodsHUD::DrawVoyageMenu(const AShadowGodsPlayerController& Controller, const AShadowGodsPlayerState& PlayerState)
{
	const AShadowGodsNPCActor* Keeper = Controller.GetVoyageKeeper();
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(this);
	if (!Keeper)
	{
		return;
	}

	const TArray<FShadowGodsVoyageOption> Options = UShadowGodsVoyageSubsystem::GetOptions(&PlayerState, Keeper, Data ? Data->GetItems() : nullptr);
	const int32 Shown = FMath::Min(Options.Num(), 9);
	const float S = GetUIScale();
	const float Width = 760.f * S;
	const float X = (Canvas->ClipX - Width) * 0.5f;
	float Y = Canvas->ClipY * 0.15f;
	DrawPanel(X, Y, Width, (110.f + 34.f * FMath::Max(Shown, 1)) * S, 0.85f);
	Y += 16.f * S;
	const FShadowGodsMooring* Here = UShadowGodsVoyageSubsystem::FindMooring(Keeper->MooringID);
	DrawTextLine(FString::Printf(TEXT("%s - %s"), *Keeper->DisplayName, Here ? *Here->Name : TEXT("a mooring")), X + 20.f * S, Y, ShadowGodsHUDStyle::Gold, 1.1f);
	Y += 46.f * S;

	if (Shown == 0)
	{
		DrawTextLine(TEXT("Nowhere you have charted yet: walk to a mooring, or talk to its keeper, to sail there."), X + 20.f * S, Y, ShadowGodsHUDStyle::Muted, 0.85f);
		Y += 34.f * S;
	}
	for (int32 Index = 0; Index < Shown; ++Index)
	{
		DrawTextLine(FString::Printf(TEXT("[%d] %s"), Index + 1, *Options[Index].Label), X + 20.f * S, Y, ShadowGodsHUDStyle::Text, 0.85f);
		Y += 34.f * S;
	}
	DrawTextLine(TEXT("Number key: go.  Esc: stay."), X + 20.f * S, Y + 6.f * S, ShadowGodsHUDStyle::Muted, 0.75f);
}
