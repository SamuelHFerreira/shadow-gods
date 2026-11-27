#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Core/ShadowGodsGameState.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "AbilitySystemComponent.h"
#include "ShadowGods.h"

void UShadowGodsProgressionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	RaceTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Races.DT_Races"));
	ClassTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Classes.DT_Classes"));
	TalentTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Talents.DT_Talents"));
	UnlockConditionTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_UnlockConditions.DT_UnlockConditions"));

	if (!RaceTable || !ClassTable || !TalentTable || !UnlockConditionTable)
	{
		UE_LOG(LogShadowGods, Warning, TEXT("UShadowGodsProgressionSubsystem: one or more DataTables failed to load from /Game/Data/ - import Game/Content/Data/*.csv first (see Game/Docs/data-import-guide.md)."));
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
}

bool UShadowGodsProgressionSubsystem::RequestPurchaseTalent(AShadowGodsPlayerState* PlayerState, AShadowGodsCharacterBase* Pawn, FName TalentID)
{
	if (!PlayerState || !Pawn || !PlayerState->HasAuthority() || PlayerState->HasUnlockedTalent(TalentID))
	{
		return false;
	}

	const FST_TalentDefinition* Talent = FindTalent(TalentID);
	if (!Talent || PlayerState->TalentPoints < Talent->PointCost)
	{
		return false;
	}

	// Talents must come from one of the player's class trees, except the shared Shadow Path tree
	// which every class can take (GDD/data-dictionary.md, "Tree_ShadowPath").
	static const FName SharedTalentTreeID(TEXT("Tree_ShadowPath"));
	if (Talent->TalentTreeID != SharedTalentTreeID)
	{
		const FST_ClassDefinition* Class = FindClass(PlayerState->ClassID);
		if (!Class || !Class->AvailableTalentTreeIDs.Contains(Talent->TalentTreeID))
		{
			return false;
		}
	}

	for (const FName& PrereqID : Talent->PrerequisiteTalentIDs)
	{
		if (!PlayerState->HasUnlockedTalent(PrereqID))
		{
			return false;
		}
	}

	if (!EvaluateUnlockCondition(PlayerState, Talent->UnlockConditionID))
	{
		return false;
	}

	PlayerState->TalentPoints -= Talent->PointCost;
	GrantTalent(PlayerState, Pawn, TalentID);
	return true;
}

bool UShadowGodsProgressionSubsystem::EvaluateUnlockCondition(const AShadowGodsPlayerState* PlayerState, FName UnlockConditionID) const
{
	if (UnlockConditionID.IsNone())
	{
		return true;
	}

	const FST_UnlockCondition* Condition = FindUnlockCondition(UnlockConditionID);
	if (!Condition || !PlayerState)
	{
		return false;
	}

	switch (Condition->Type)
	{
	case EShadowGodsUnlockConditionType::None:
		return true;

	case EShadowGodsUnlockConditionType::QuestComplete:
		return PlayerState->HasCompletedQuest(FGameplayTag::RequestGameplayTag(Condition->TargetID));

	case EShadowGodsUnlockConditionType::WorldEventComplete:
	{
		const UWorld* World = PlayerState->GetWorld();
		const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
		return GameState && GameState->WorldStateTags.HasTagExact(FGameplayTag::RequestGameplayTag(Condition->TargetID));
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
