#include "Abilities/ShadowGodsNativeAbilities.h"
#include "Abilities/ShadowGodsNativeEffects.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Items/ShadowGodsItemEffects.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Characters/ShadowGodsPlayerCharacter.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Engine/DataTable.h"
#include "ShadowGodsGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

// --- Warrior ---------------------------------------------------------------------------------

UGA_War_HeavySlash::UGA_War_HeavySlash()
{
	InputID = EShadowGodsAbilityInputID::LightAttack;
	DamageBase = 20.f;
	PoiseDamageBase = 22.f;
	WindupSeconds = 0.32f;
	RecoverySeconds = 0.38f;
	StaminaCost = 16.f;
}

UGA_War_ShieldBlock::UGA_War_ShieldBlock()
{
	InputID = EShadowGodsAbilityInputID::Block;
}

UGA_War_ShieldBash::UGA_War_ShieldBash()
{
	InputID = EShadowGodsAbilityInputID::Ability1;
	DamageBase = 6.f;
	PoiseDamageBase = 55.f;
	WindupSeconds = 0.25f;
	RecoverySeconds = 0.5f;
	StaminaCost = 22.f;
	CooldownSeconds = 5.f;
}

UGA_War_AuraOfFire::UGA_War_AuraOfFire()
{
	InputID = EShadowGodsAbilityInputID::Ability2;
	AuraEffectClass = UGE_Aura_Fire::StaticClass();
	DurationSeconds = 8.f;
	StaminaCost = 10.f;
	CooldownSeconds = 20.f;
}

UGA_War_BeastformShift::UGA_War_BeastformShift()
{
	InputID = EShadowGodsAbilityInputID::Ability3;
	BeastformEffectClass = UGE_Beastform_Buff::StaticClass();
	BeastformDurationSeconds = 12.f;
	CooldownSeconds = 40.f;
}

// --- Cleric ----------------------------------------------------------------------------------

UGA_Cle_SmiteEcho::UGA_Cle_SmiteEcho()
{
	InputID = EShadowGodsAbilityInputID::LightAttack;
	DamageBase = 17.f;
	PoiseDamageBase = 18.f;
	WindupSeconds = 0.34f;
	RecoverySeconds = 0.4f;
	StaminaCost = 15.f;
}

UGA_Cle_LayOnHands::UGA_Cle_LayOnHands()
{
	InputID = EShadowGodsAbilityInputID::Ability1;
	HealAmount = 40.f;
	ManaCost = 20.f;
	CooldownSeconds = 6.f;
	CastSeconds = 0.6f;
}

UGA_Cle_AuraOfWater::UGA_Cle_AuraOfWater()
{
	InputID = EShadowGodsAbilityInputID::Ability2;
	AuraEffectClass = UGE_Aura_Water::StaticClass();
	DurationSeconds = 10.f;
	ManaCost = 25.f;
	CooldownSeconds = 25.f;
}

UGA_Cle_Wings::UGA_Cle_Wings()
{
	InputID = EShadowGodsAbilityInputID::Ability3;
	FlightDurationSeconds = 8.f;
	ManaCost = 30.f;
	CooldownSeconds = 30.f;
}

UGA_Cle_DivineIntervention::UGA_Cle_DivineIntervention()
{
	InputID = EShadowGodsAbilityInputID::Ability4;
	WardDurationSeconds = 3.f;
	ManaCost = 30.f;
	CooldownSeconds = 30.f;
}

// --- Sorcerer / Rogue ------------------------------------------------------------------------

UGA_Sor_ArcaneBolt::UGA_Sor_ArcaneBolt()
{
	InputID = EShadowGodsAbilityInputID::LightAttack;
	DamageBase = 16.f;
	PoiseDamageBase = 10.f;
	CastSeconds = 0.45f;
	RecoverySeconds = 0.3f;
	StaminaCost = 15.f;
	Range = 2200.f;
	bReaimOnRelease = true;
}

UGA_Rog_TwinFang::UGA_Rog_TwinFang()
{
	InputID = EShadowGodsAbilityInputID::LightAttack;
	DamageBase = 13.f;
	PoiseDamageBase = 12.f;
	WindupSeconds = 0.18f;
	RecoverySeconds = 0.22f;
	StaminaCost = 10.f;
}

UGA_Rog_ShadowStep::UGA_Rog_ShadowStep()
{
	InputID = EShadowGodsAbilityInputID::Ability1;
	TeleportDistance = 400.f;
	StaminaCost = 20.f;
	CooldownSeconds = 4.f;
}

// --- Sailor / Captain ------------------------------------------------------------------------
// A duellist between the Rogue and the Warrior: a fast cutlass for the opening, the pistol to
// punish at range, the hook to close in, the flask for crowds; a Captain adds the broadside.

UGA_Sai_CutlassSlash::UGA_Sai_CutlassSlash()
{
	InputID = EShadowGodsAbilityInputID::LightAttack;
	DamageBase = 14.f;
	PoiseDamageBase = 14.f;
	WindupSeconds = 0.22f;
	RecoverySeconds = 0.28f;
	StaminaCost = 11.f;
}

UGA_Sai_PistolShot::UGA_Sai_PistolShot()
{
	InputID = EShadowGodsAbilityInputID::Ability1;
	DamageBase = 22.f;
	PoiseDamageBase = 18.f;
	CastSeconds = 0.3f;
	RecoverySeconds = 0.35f;
	CooldownSeconds = 2.5f;
	StaminaCost = 12.f;
	Range = 1800.f;
	bReaimOnRelease = true;
}

UGA_Sai_BoardingHook::UGA_Sai_BoardingHook()
{
	InputID = EShadowGodsAbilityInputID::Ability2;
	DamageBase = 12.f;
	PoiseDamageBase = 38.f;
	WindupSeconds = 0.3f;
	RecoverySeconds = 0.45f;
	LungeDistance = 550.f;
	AutoTargetDistance = 850.f;
	StaminaCost = 18.f;
	CooldownSeconds = 6.f;
}

UGA_Sai_PowderFlask::UGA_Sai_PowderFlask()
{
	InputID = EShadowGodsAbilityInputID::Ability3;
	DamageBase = 26.f;
	PoiseDamageBase = 32.f;
	Range = 900.f;
	BlastRadius = 300.f;
	StaminaCost = 20.f;
	CooldownSeconds = 10.f;
}

UGA_Cap_Broadside::UGA_Cap_Broadside()
{
	InputID = EShadowGodsAbilityInputID::Ability4;
	DamageBase = 30.f;
	PoiseDamageBase = 45.f;
	Range = 330.f;
	Radius = 260.f;
	MaxTargets = 5;
	WindupSeconds = 0.45f;
	RecoverySeconds = 0.6f;
	AutoTargetDistance = 700.f;
	StaminaCost = 25.f;
	CooldownSeconds = 12.f;
}

// --- Enemies ---------------------------------------------------------------------------------
// Enemy strikes lock their direction at wind-up start (bTrackTargetDuringWindup = false), so a
// player who reads the telegraph can dodge through or step out of the swing.

UGA_Enemy_WightSlam::UGA_Enemy_WightSlam()
{
	DamageBase = 18.f;
	PoiseDamageBase = 35.f;
	Range = 110.f;
	Radius = 110.f;
	WindupSeconds = 0.9f;
	RecoverySeconds = 1.1f;
	StaminaCost = 0.f;
	AutoTargetDistance = 600.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 0.f;
	AIMaxRange = 200.f;
}

UGA_Enemy_BeastkinClaw::UGA_Enemy_BeastkinClaw()
{
	DamageBase = 13.f;
	PoiseDamageBase = 18.f;
	WindupSeconds = 0.55f;
	RecoverySeconds = 0.65f;
	StaminaCost = 0.f;
	AutoTargetDistance = 600.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 0.f;
	AIMaxRange = 190.f;
	AIWeight = 3.f;
}

UGA_Enemy_BeastkinPounce::UGA_Enemy_BeastkinPounce()
{
	DamageBase = 22.f;
	PoiseDamageBase = 40.f;
	Range = 110.f;
	LungeDistance = 300.f;
	WindupSeconds = 0.75f;
	RecoverySeconds = 1.1f;
	CooldownSeconds = 6.f;
	StaminaCost = 0.f;
	AutoTargetDistance = 800.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 280.f;
	AIMaxRange = 600.f;
}

UGA_Enemy_ForbiddenBolt::UGA_Enemy_ForbiddenBolt()
{
	DamageBase = 16.f;
	PoiseDamageBase = 15.f;
	CastSeconds = 1.1f;
	RecoverySeconds = 0.8f;
	CooldownSeconds = 1.f;
	StaminaCost = 0.f;
	Range = 2200.f;
	bReaimOnRelease = false;
	AIMinRange = 250.f;
	AIMaxRange = 1800.f;
}

UGA_Enemy_CultistShove::UGA_Enemy_CultistShove()
{
	DamageBase = 6.f;
	PoiseDamageBase = 25.f;
	WindupSeconds = 0.5f;
	RecoverySeconds = 0.6f;
	CooldownSeconds = 3.f;
	StaminaCost = 0.f;
	AutoTargetDistance = 400.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 0.f;
	AIMaxRange = 170.f;
}

UGA_Enemy_WardenCleave::UGA_Enemy_WardenCleave()
{
	DamageBase = 26.f;
	PoiseDamageBase = 45.f;
	Range = 120.f;
	Radius = 160.f;
	MaxTargets = 3;
	WindupSeconds = 1.05f;
	RecoverySeconds = 1.1f;
	StaminaCost = 0.f;
	AutoTargetDistance = 700.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 0.f;
	AIMaxRange = 230.f;
	AIWeight = 2.f;
}

UGA_Enemy_WardenThrust::UGA_Enemy_WardenThrust()
{
	DamageBase = 18.f;
	PoiseDamageBase = 25.f;
	Range = 130.f;
	Radius = 70.f;
	LungeDistance = 150.f;
	WindupSeconds = 0.65f;
	RecoverySeconds = 0.8f;
	CooldownSeconds = 3.5f;
	StaminaCost = 0.f;
	AutoTargetDistance = 700.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 150.f;
	AIMaxRange = 380.f;
}

// Galeport's foes (GDD/continents/continent-01-valcrest.md, "Galeport").

UGA_Enemy_PirateCutlass::UGA_Enemy_PirateCutlass()
{
	DamageBase = 14.f;
	PoiseDamageBase = 20.f;
	WindupSeconds = 0.6f;
	RecoverySeconds = 0.8f;
	StaminaCost = 0.f;
	AutoTargetDistance = 600.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 0.f;
	AIMaxRange = 190.f;
}

UGA_Enemy_PirateFlintlock::UGA_Enemy_PirateFlintlock()
{
	DamageBase = 15.f;
	PoiseDamageBase = 14.f;
	CastSeconds = 1.f;
	RecoverySeconds = 1.f;
	CooldownSeconds = 1.5f;
	StaminaCost = 0.f;
	Range = 1800.f;
	bReaimOnRelease = false;
	AIMinRange = 250.f;
	AIMaxRange = 1500.f;
}

UGA_Enemy_SmugglerStab::UGA_Enemy_SmugglerStab()
{
	DamageBase = 10.f;
	PoiseDamageBase = 12.f;
	WindupSeconds = 0.45f;
	RecoverySeconds = 0.6f;
	StaminaCost = 0.f;
	AutoTargetDistance = 600.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 0.f;
	AIMaxRange = 170.f;
	AIWeight = 2.f;
}

UGA_Enemy_AetherLance::UGA_Enemy_AetherLance()
{
	DamageBase = 14.f;
	PoiseDamageBase = 12.f;
	CastSeconds = 1.1f;
	RecoverySeconds = 0.9f;
	CooldownSeconds = 1.2f;
	StaminaCost = 0.f;
	Range = 2000.f;
	bReaimOnRelease = false;
	AIMinRange = 250.f;
	AIMaxRange = 1700.f;
}

UGA_Enemy_AetherTouch::UGA_Enemy_AetherTouch()
{
	DamageBase = 6.f;
	PoiseDamageBase = 20.f;
	WindupSeconds = 0.6f;
	RecoverySeconds = 0.9f;
	StaminaCost = 0.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 0.f;
	AIMaxRange = 170.f;
}

UGA_Enemy_DuelistLunge::UGA_Enemy_DuelistLunge()
{
	DamageBase = 16.f;
	PoiseDamageBase = 26.f;
	Range = 110.f;
	LungeDistance = 320.f;
	WindupSeconds = 0.65f;
	RecoverySeconds = 1.f;
	CooldownSeconds = 5.f;
	StaminaCost = 0.f;
	AutoTargetDistance = 800.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 260.f;
	AIMaxRange = 560.f;
}

UGA_Enemy_DuelistRiposte::UGA_Enemy_DuelistRiposte()
{
	DamageBase = 11.f;
	PoiseDamageBase = 14.f;
	WindupSeconds = 0.45f;
	RecoverySeconds = 0.55f;
	StaminaCost = 0.f;
	AutoTargetDistance = 600.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 0.f;
	AIMaxRange = 180.f;
	AIWeight = 3.f;
}

UGA_Enemy_PirateLordSweep::UGA_Enemy_PirateLordSweep()
{
	DamageBase = 20.f;
	PoiseDamageBase = 40.f;
	Range = 150.f;
	Radius = 170.f;
	MaxTargets = 3;
	WindupSeconds = 0.85f;
	RecoverySeconds = 1.1f;
	StaminaCost = 0.f;
	AutoTargetDistance = 700.f;
	bTrackTargetDuringWindup = false;
	AIMinRange = 0.f;
	AIMaxRange = 240.f;
	AIWeight = 2.f;
}

UGA_Enemy_PirateLordBlunderbuss::UGA_Enemy_PirateLordBlunderbuss()
{
	DamageBase = 22.f;
	PoiseDamageBase = 35.f;
	CastSeconds = 1.3f;
	RecoverySeconds = 1.2f;
	CooldownSeconds = 6.f;
	StaminaCost = 0.f;
	Range = 1400.f;
	BoltRadius = 60.f;
	bReaimOnRelease = false;
	AIMinRange = 350.f;
	AIMaxRange = 1300.f;
}

// --- Shared ----------------------------------------------------------------------------------

const FName UGA_DrinkPotion::PotionItemID(TEXT("Item_HealingPotion"));

UGA_DrinkPotion::UGA_DrinkPotion()
{
	InputID = EShadowGodsAbilityInputID::UseItem;
	ConsumedItemID = PotionItemID;
	SetAssetTags(FGameplayTagContainer(ShadowGodsGameplayTags::Ability_Interruptible));
	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Casting);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Casting);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Dodging);
}

static UShadowGodsInventoryComponent* GetAvatarInventory(const FGameplayAbilityActorInfo* ActorInfo)
{
	const APawn* Pawn = ActorInfo ? Cast<APawn>(ActorInfo->AvatarActor.Get()) : nullptr;
	const AShadowGodsPlayerState* PlayerState = Pawn ? Pawn->GetPlayerState<AShadowGodsPlayerState>() : nullptr;
	return PlayerState ? PlayerState->InventoryComponent.Get() : nullptr;
}

bool UGA_DrinkPotion::CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	const UShadowGodsInventoryComponent* Inventory = GetAvatarInventory(ActorInfo);
	return Inventory && Inventory->HasItem(ConsumedItemID) && Super::CheckCost(Handle, ActorInfo, OptionalRelevantTags);
}

void UGA_DrinkPotion::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (UAbilityTask_WaitDelay* Drink = UAbilityTask_WaitDelay::WaitDelay(this, PotionDrinkSeconds))
	{
		Drink->OnFinish.AddDynamic(this, &UGA_DrinkPotion::OnDrinkFinished);
		Drink->ReadyForActivation();
	}
	else
	{
		OnDrinkFinished();
	}
}

void UGA_DrinkPotion::OnDrinkFinished()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	UShadowGodsInventoryComponent* Inventory = GetAvatarInventory(CurrentActorInfo);
	if (ASC && Inventory && ASC->IsOwnerActorAuthoritative() && Inventory->RemoveItem(ConsumedItemID, 1))
	{
		const UWorld* World = GetWorld();
		const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
		const float HealFraction = HealthFraction >= 0.f ? HealthFraction : (GameState ? GameState->GetDifficultySettings().PotionHealFraction : 0.4f);
		const float MaxHealth = ASC->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetMaxHealthAttribute());

		if (HealFraction > 0.f)
		{
			const FGameplayEffectContextHandle ContextHandle = ASC->MakeEffectContext();
			const FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(UGE_ShadowGodsHeal::StaticClass(), 1, ContextHandle);
			if (SpecHandle.IsValid())
			{
				SpecHandle.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Heal_Base, MaxHealth * HealFraction);
				ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
			}
		}
		if (StaminaFraction > 0.f)
		{
			const float MaxStamina = ASC->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetMaxStaminaAttribute());
			const float Stamina = ASC->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetStaminaAttribute());
			ASC->SetNumericAttributeBase(UShadowGodsCoreAttributeSet::GetStaminaAttribute(), FMath::Min(MaxStamina, Stamina + MaxStamina * StaminaFraction));
		}
	}

	EndAbilityFromServer();
}

const FName UGA_DrinkTonic::TonicItemID(TEXT("Item_StaminaTonic"));

UGA_DrinkTonic::UGA_DrinkTonic()
{
	InputID = EShadowGodsAbilityInputID::UseTonic;
	ConsumedItemID = TonicItemID;
	HealthFraction = 0.f;
	StaminaFraction = 1.f;
	PotionDrinkSeconds = 0.4f;
}

namespace ShadowGodsConsumables
{
	/** The DT_Items row of a consumable the slot can use (it has a UseEffect), or null. */
	static const FST_ItemDefinition* FindUsable(const UObject* WorldContext, FName ItemID)
	{
		const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(WorldContext);
		const UDataTable* Items = Data ? Data->GetItems() : nullptr;
		const FST_ItemDefinition* Item = (Items && !ItemID.IsNone()) ? Items->FindRow<FST_ItemDefinition>(ItemID, TEXT("UseConsumable"), false) : nullptr;
		return Item && Item->UseEffect != EShadowGodsUseEffect::None ? Item : nullptr;
	}

	static FName GetSelected(const FGameplayAbilityActorInfo* ActorInfo)
	{
		const AShadowGodsPlayerCharacter* Character = ActorInfo ? Cast<AShadowGodsPlayerCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
		return Character ? Character->GetSelectedConsumableID() : NAME_None;
	}
}

UGA_UseConsumable::UGA_UseConsumable()
{
	InputID = EShadowGodsAbilityInputID::UseConsumable;
	SetAssetTags(FGameplayTagContainer(ShadowGodsGameplayTags::Ability_Interruptible));
	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Casting);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Casting);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Dodging);
}

bool UGA_UseConsumable::CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	const FName ItemID = ShadowGodsConsumables::GetSelected(ActorInfo);
	const UShadowGodsInventoryComponent* Inventory = GetAvatarInventory(ActorInfo);
	const AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	return Inventory && Inventory->HasItem(ItemID) && ShadowGodsConsumables::FindUsable(Avatar, ItemID) && Super::CheckCost(Handle, ActorInfo, OptionalRelevantTags);
}

void UGA_UseConsumable::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	UsingItemID = ShadowGodsConsumables::GetSelected(ActorInfo);
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (UAbilityTask_WaitDelay* Use = UAbilityTask_WaitDelay::WaitDelay(this, UseSeconds))
	{
		Use->OnFinish.AddDynamic(this, &UGA_UseConsumable::OnUseFinished);
		Use->ReadyForActivation();
	}
	else
	{
		OnUseFinished();
	}
}

void UGA_UseConsumable::OnUseFinished()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	UShadowGodsInventoryComponent* Inventory = GetAvatarInventory(CurrentActorInfo);
	const FST_ItemDefinition* Item = ShadowGodsConsumables::FindUsable(GetAvatarActorFromActorInfo(), UsingItemID);
	if (ASC && Inventory && Item && ASC->IsOwnerActorAuthoritative() && Inventory->RemoveItem(UsingItemID, 1))
	{
		const UWorld* World = GetWorld();
		const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
		const float PotionHealFraction = GameState ? GameState->GetDifficultySettings().PotionHealFraction : 0.4f;
		ShadowGodsItemEffects::ApplyUseEffect(*ASC, *Item, PotionHealFraction);
	}

	EndAbilityFromServer();
}
