#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Core/ShadowGodsGameState.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "Characters/ShadowGodsPlayerCharacter.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "AbilitySystemComponent.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Abilities/ShadowGodsNativeAbilities.h"
#include "Abilities/GA_Sprint.h"
#include "Core/ShadowGodsMessages.h"
#include "ShadowGods.h"

void UShadowGodsProgressionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	const UShadowGodsDataSubsystem* Data = Collection.InitializeDependency<UShadowGodsDataSubsystem>();
	if (Data)
	{
		RaceTable = Data->GetRaces();
		ClassTable = Data->GetClasses();
		TalentTable = Data->GetTalents();
		UnlockConditionTable = Data->GetUnlockConditions();
	}

	if (!RaceTable || !ClassTable || !TalentTable || !UnlockConditionTable)
	{
		UE_LOG(LogShadowGods, Error, TEXT("UShadowGodsProgressionSubsystem: one or more DataTables failed to load - check Content/Data/*.csv."));
	}
}

const FST_RaceDefinition* UShadowGodsProgressionSubsystem::FindRace(FName RaceID) const
{
	return RaceTable ? RaceTable->FindRow<FST_RaceDefinition>(RaceID, TEXT("FindRace")) : nullptr;
}

const FST_ClassDefinition* UShadowGodsProgressionSubsystem::FindClass(FName ClassID) const
{
	return ClassTable ? ClassTable->FindRow<FST_ClassDefinition>(ClassID, TEXT("FindClass")) : nullptr;
}

const FST_TalentDefinition* UShadowGodsProgressionSubsystem::FindTalent(FName TalentID) const
{
	return TalentTable ? TalentTable->FindRow<FST_TalentDefinition>(TalentID, TEXT("FindTalent")) : nullptr;
}

const FST_UnlockCondition* UShadowGodsProgressionSubsystem::FindUnlockCondition(FName UnlockConditionID) const
{
	return UnlockConditionTable ? UnlockConditionTable->FindRow<FST_UnlockCondition>(UnlockConditionID, TEXT("FindUnlockCondition")) : nullptr;
}

void UShadowGodsProgressionSubsystem::InitializeCharacter(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName RaceID, FName ClassID)
{
	if (!PlayerState || !Pawn || !PlayerState->HasAuthority())
	{
		return;
	}

	UAbilitySystemComponent* ASC = Pawn->GetAbilitySystemComponent();
	if (!ASC)
	{
		return;
	}

	const FST_RaceDefinition* Race = FindRace(RaceID);
	const FST_ClassDefinition* Class = FindClass(ClassID);
	if (!Race || !Class)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("InitializeCharacter: unknown RaceID '%s' or ClassID '%s'"), *RaceID.ToString(), *ClassID.ToString());
		return;
	}
	if (!Class->PromotedFromClassID.IsNone())
	{
		// A promoted class (Captain) is earned through its quest chain, never picked at creation.
		UE_LOG(LogShadowGods, Warning, TEXT("InitializeCharacter: '%s' is a promotion of '%s', not a starting class"), *ClassID.ToString(), *Class->PromotedFromClassID.ToString());
		return;
	}

	PlayerState->RaceID = RaceID;
	PlayerState->ClassID = ClassID;

	const FGameplayEffectContextHandle ContextHandle = ASC->MakeEffectContext();

	if (Race->StatModifierEffect)
	{
		const FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(Race->StatModifierEffect, 1, ContextHandle);
		if (SpecHandle.IsValid())
		{
			ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
		}
	}

	if (Class->StartingAttributesEffect)
	{
		const FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(Class->StartingAttributesEffect, 1, ContextHandle);
		if (SpecHandle.IsValid())
		{
			ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
		}
	}

	if (Race->CapsuleScale > 0.f)
	{
		Pawn->SetActorScale3D(FVector(Race->CapsuleScale));
	}

	if (Race->BaseMoveSpeedMultiplier > 0.f)
	{
		ASC->SetNumericAttributeBase(UShadowGodsCoreAttributeSet::GetMoveSpeedMultiplierAttribute(), Race->BaseMoveSpeedMultiplier);
	}

	for (const FName& TalentID : Race->InnateTalentIDs)
	{
		GrantTalent(PlayerState, Pawn, TalentID);
	}
	for (const FName& TalentID : Class->StartingTalentIDs)
	{
		GrantTalent(PlayerState, Pawn, TalentID);
	}

	if (UShadowGodsInventoryComponent* Inventory = PlayerState->InventoryComponent)
	{
		for (const FName& ItemID : Class->StartingItemIDs)
		{
			Inventory->AddItem(ItemID, 1);
		}
	}

	// Every player can drink potions; it is not a talent.
	ASC->GiveAbility(FGameplayAbilitySpec(UGA_DrinkPotion::StaticClass(), 1, static_cast<int32>(EShadowGodsAbilityInputID::UseItem), Pawn));
	ASC->GiveAbility(FGameplayAbilitySpec(UGA_DrinkTonic::StaticClass(), 1, static_cast<int32>(EShadowGodsAbilityInputID::UseTonic), Pawn));
	ASC->GiveAbility(FGameplayAbilitySpec(UGA_UseConsumable::StaticClass(), 1, static_cast<int32>(EShadowGodsAbilityInputID::UseConsumable), Pawn));
	ASC->GiveAbility(FGameplayAbilitySpec(UGA_Sprint::StaticClass(), 1, static_cast<int32>(EShadowGodsAbilityInputID::Sprint), Pawn));

	// Everyone can raise a guard; a class whose starting talents bring their own (the Warrior's
	// Shield Block) keeps that one. How well it blocks depends on the off-hand (GetGuardTier).
	bool bHasGuard = false;
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		bHasGuard |= Spec.InputID == static_cast<int32>(EShadowGodsAbilityInputID::Block);
	}
	if (!bHasGuard)
	{
		ASC->GiveAbility(FGameplayAbilitySpec(UGA_GuardStance::StaticClass(), 1, static_cast<int32>(EShadowGodsAbilityInputID::Block), Pawn));
	}

	bool bHasLightAttack = false;
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		bHasLightAttack |= Spec.InputID == static_cast<int32>(EShadowGodsAbilityInputID::LightAttack);
	}
	if (!bHasLightAttack)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("InitializeCharacter: class '%s' has no LightAttack ability after its starting talents - check DT_Talents.csv GrantedAbilityClass."), *ClassID.ToString());
	}

	// Equip the starting kit now (also re-run on every later inventory change).
	if (AShadowGodsPlayerCharacter* PlayerPawn = Cast<AShadowGodsPlayerCharacter>(Pawn))
	{
		PlayerPawn->RefreshEquipment();
	}

	Pawn->RestoreVitals();
	PlayerState->bCharacterInitialized = true;
	if (const UWorld* World = PlayerState->GetWorld())
	{
		PlayerState->CharacterCreatedAtSeconds = World->GetTimeSeconds();
	}
}

FString UShadowGodsProgressionSubsystem::GetPurchaseBlocker(const AShadowGodsPlayerState* PlayerState, FName TalentID) const
{
	if (!PlayerState)
	{
		return TEXT("No player.");
	}
	if (PlayerState->HasUnlockedTalent(TalentID))
	{
		return TEXT("Already learned.");
	}

	const FST_TalentDefinition* Talent = FindTalent(TalentID);
	if (!Talent)
	{
		return TEXT("Unknown talent.");
	}

	// Talents must come from one of the player's class trees, except the shared Shadow Path tree
	// which every class can take (GDD/data-dictionary.md, "Tree_ShadowPath").
	static const FName SharedTalentTreeID(TEXT("Tree_ShadowPath"));
	if (Talent->TalentTreeID != SharedTalentTreeID)
	{
		const FST_ClassDefinition* Class = FindClass(PlayerState->ClassID);
		if (!Class || !Class->AvailableTalentTreeIDs.Contains(Talent->TalentTreeID))
		{
			return TEXT("Not in your class's talent tree.");
		}
	}

	for (const FName& PrereqID : Talent->PrerequisiteTalentIDs)
	{
		if (!PlayerState->HasUnlockedTalent(PrereqID))
		{
			const FST_TalentDefinition* Prereq = FindTalent(PrereqID);
			return FString::Printf(TEXT("Requires %s."), Prereq ? *Prereq->DisplayName.ToString() : *PrereqID.ToString());
		}
	}

	if (!EvaluateUnlockCondition(PlayerState, Talent->UnlockConditionID))
	{
		const FST_UnlockCondition* Condition = FindUnlockCondition(Talent->UnlockConditionID);
		return Condition ? Condition->UnlockHintText.ToString() : TEXT("Locked.");
	}

	if (PlayerState->TalentPoints < Talent->PointCost)
	{
		return FString::Printf(TEXT("Needs %d talent point(s)."), Talent->PointCost);
	}

	return FString();
}

bool UShadowGodsProgressionSubsystem::RequestPurchaseTalent(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName TalentID)
{
	if (!PlayerState || !Pawn || !PlayerState->HasAuthority())
	{
		return false;
	}

	const FString Blocker = GetPurchaseBlocker(PlayerState, TalentID);
	if (!Blocker.IsEmpty())
	{
		ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Warning, TEXT("Talent"), Blocker);
		return false;
	}

	const FST_TalentDefinition* Talent = FindTalent(TalentID);
	PlayerState->TalentPoints -= Talent->PointCost;
	GrantTalent(PlayerState, Pawn, TalentID);
	ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Reward, TEXT("Talent learned"), Talent->DisplayName.ToString());
	return true;
}

bool UShadowGodsProgressionSubsystem::GrantTalentFree(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName TalentID)
{
	const FST_TalentDefinition* Talent = FindTalent(TalentID);
	if (!PlayerState || !Pawn || !Talent || !PlayerState->HasAuthority() || PlayerState->HasUnlockedTalent(TalentID)
		|| !EvaluateUnlockCondition(PlayerState, Talent->UnlockConditionID))
	{
		return false;
	}

	GrantTalent(PlayerState, Pawn, TalentID);
	return true;
}

int32 UShadowGodsProgressionSubsystem::GetExperienceForLevel(int32 Level)
{
	// 100, 300, 600, 1000, ... - each level costs 100 more than the last.
	const int32 Steps = FMath::Max(0, Level - 1);
	return 50 * Steps * (Steps + 1);
}

void UShadowGodsProgressionSubsystem::AddExperience(AShadowGodsPlayerState* PlayerState, int32 Amount)
{
	if (!PlayerState || !PlayerState->HasAuthority() || Amount <= 0)
	{
		return;
	}

	const UWorld* World = PlayerState->GetWorld();
	const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
	const float Multiplier = GameState ? GameState->GetDifficultySettings().ExperienceMultiplier : 1.f;
	const int32 Gained = FMath::Max(1, FMath::RoundToInt(Amount * Multiplier));
	PlayerState->Experience += Gained;

	AShadowGodsCharacterBase* Pawn = PlayerState->GetPawn<AShadowGodsCharacterBase>();
	while (PlayerState->CharacterLevel < MaxCharacterLevel && PlayerState->Experience >= GetExperienceForLevel(PlayerState->CharacterLevel + 1))
	{
		++PlayerState->CharacterLevel;
		++PlayerState->TalentPoints;
		ApplyLevelUpBonus(Pawn);
		ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Reward, TEXT("Level up"),
			FString::Printf(TEXT("Level %d - +1 talent point (press T)"), PlayerState->CharacterLevel));
	}
}

void UShadowGodsProgressionSubsystem::ApplyLevelUpBonus(AShadowGodsCharacterBase* Pawn) const
{
	UAbilitySystemComponent* ASC = Pawn ? Pawn->GetAbilitySystemComponent() : nullptr;
	if (!ASC)
	{
		return;
	}

	auto AddBase = [ASC](const FGameplayAttribute& Attribute, float Amount)
	{
		ASC->SetNumericAttributeBase(Attribute, ASC->GetNumericAttributeBase(Attribute) + Amount);
	};
	AddBase(UShadowGodsCoreAttributeSet::GetMaxHealthAttribute(), 8.f);
	AddBase(UShadowGodsCoreAttributeSet::GetMaxStaminaAttribute(), 4.f);
	AddBase(UShadowGodsCoreAttributeSet::GetAttackPowerAttribute(), 1.f);
	Pawn->RestoreVitals();
}

bool UShadowGodsProgressionSubsystem::PromoteClass(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName NewClassID)
{
	const FST_ClassDefinition* NewClass = FindClass(NewClassID);
	UAbilitySystemComponent* ASC = Pawn ? Pawn->GetAbilitySystemComponent() : nullptr;
	if (!PlayerState || !ASC || !NewClass || !PlayerState->HasAuthority() || NewClass->PromotedFromClassID.IsNone() || NewClass->PromotedFromClassID != PlayerState->ClassID)
	{
		return false;
	}

	PlayerState->ClassID = NewClassID;
	if (NewClass->StartingAttributesEffect)
	{
		const FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(NewClass->StartingAttributesEffect, 1, ASC->MakeEffectContext());
		if (SpecHandle.IsValid())
		{
			ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
		}
	}
	for (const FName& TalentID : NewClass->StartingTalentIDs)
	{
		if (!PlayerState->HasUnlockedTalent(TalentID))
		{
			GrantTalent(PlayerState, Pawn, TalentID);
		}
	}
	if (UShadowGodsInventoryComponent* Inventory = PlayerState->InventoryComponent)
	{
		for (const FName& ItemID : NewClass->StartingItemIDs)
		{
			Inventory->AddItem(ItemID, 1);
		}
	}
	if (AShadowGodsPlayerCharacter* PlayerPawn = Cast<AShadowGodsPlayerCharacter>(Pawn))
	{
		PlayerPawn->RefreshEquipment();
	}
	Pawn->RestoreVitals();
	ShadowGodsMessages::Send(PlayerState, EShadowGodsMessageKind::Reward, TEXT("Promoted"), FString::Printf(TEXT("You are now a %s"), *NewClass->DisplayName.ToString()));
	UE_LOG(LogShadowGods, Display, TEXT("Player '%s' promoted to %s."), *PlayerState->GetPlayerName(), *NewClassID.ToString());
	return true;
}

TArray<FName> UShadowGodsProgressionSubsystem::GetStartingClassIDs() const
{
	TArray<FName> Classes;
	if (ClassTable)
	{
		for (const TPair<FName, uint8*>& Row : ClassTable->GetRowMap())
		{
			if (reinterpret_cast<const FST_ClassDefinition*>(Row.Value)->PromotedFromClassID.IsNone())
			{
				Classes.Add(Row.Key);
			}
		}
	}
	return Classes;
}

TArray<FName> UShadowGodsProgressionSubsystem::GetAllTalentIDs() const
{
	return TalentTable ? TalentTable->GetRowNames() : TArray<FName>();
}

bool UShadowGodsProgressionSubsystem::EvaluateUnlockCondition(const AShadowGodsPlayerState* PlayerState, FName UnlockConditionID) const
{
	if (UnlockConditionID.IsNone())
	{
		return true;
	}

	const FST_UnlockCondition* Condition = FindUnlockCondition(UnlockConditionID);
	if (!Condition)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("EvaluateUnlockCondition: unknown UnlockConditionID '%s'."), *UnlockConditionID.ToString());
	}
	if (!Condition || !PlayerState)
	{
		return false;
	}

	switch (Condition->Type)
	{
	case EShadowGodsUnlockConditionType::None:
		return true;

	case EShadowGodsUnlockConditionType::QuestComplete:
		return PlayerState->HasCompletedQuest(FGameplayTag::RequestGameplayTag(Condition->TargetID, false));

	case EShadowGodsUnlockConditionType::WorldEventComplete:
	{
		const UWorld* World = PlayerState->GetWorld();
		const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
		return GameState && GameState->WorldStateTags.HasTagExact(FGameplayTag::RequestGameplayTag(Condition->TargetID, false));
	}

	case EShadowGodsUnlockConditionType::LevelReached:
		return PlayerState->CharacterLevel >= Condition->RequiredLevel;

	case EShadowGodsUnlockConditionType::ItemPossessed:
		return PlayerState->InventoryComponent && PlayerState->InventoryComponent->HasItem(Condition->TargetID);

	case EShadowGodsUnlockConditionType::VendorPurchase:
		// Vendor purchases grant items directly through UShadowGodsVendorComponent rather than
		// being polled here as a talent-unlock condition.
		return false;

	default:
		return false;
	}
}

void UShadowGodsProgressionSubsystem::GrantTalent(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName TalentID)
{
	const FST_TalentDefinition* Talent = FindTalent(TalentID);
	UAbilitySystemComponent* ASC = Pawn ? Pawn->GetAbilitySystemComponent() : nullptr;
	if (!Talent || !ASC || !PlayerState)
	{
		return;
	}

	if (Talent->GrantedAbilityClass)
	{
		EShadowGodsAbilityInputID InputID = Talent->DefaultInputID;
		if (InputID == EShadowGodsAbilityInputID::None)
		{
			InputID = PlayerState->ClaimNextFreeAbilitySlot();
		}

		const FGameplayAbilitySpec Spec(Talent->GrantedAbilityClass, 1, static_cast<int32>(InputID), Pawn);
		ASC->GiveAbility(Spec);
	}

	if (Talent->GrantedPassiveEffect)
	{
		const FGameplayEffectContextHandle ContextHandle = ASC->MakeEffectContext();
		const FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(Talent->GrantedPassiveEffect, 1, ContextHandle);
		if (SpecHandle.IsValid())
		{
			ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
		}
	}

	PlayerState->UnlockedTalentIDs.AddUnique(TalentID);
}
