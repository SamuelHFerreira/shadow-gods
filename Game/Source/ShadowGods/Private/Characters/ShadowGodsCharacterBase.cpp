#include "Characters/ShadowGodsCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "ShadowGodsGameplayTags.h"
#include "Data/ShadowGodsCoreTypes.h"

AShadowGodsCharacterBase::AShadowGodsCharacterBase()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);

	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	CoreAttributes = CreateDefaultSubobject<UShadowGodsCoreAttributeSet>(TEXT("CoreAttributes"));
}

UAbilitySystemComponent* AShadowGodsCharacterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

bool AShadowGodsCharacterBase::IsDead() const
{
	return AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(ShadowGodsGameplayTags::State_Dead);
}

void AShadowGodsCharacterBase::BeginPlay()
{
	Super::BeginPlay();
	InitializeAbilityActorInfo();
}

void AShadowGodsCharacterBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	InitializeAbilityActorInfo();
}

void AShadowGodsCharacterBase::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	InitializeAbilityActorInfo();
}

void AShadowGodsCharacterBase::InitializeAbilityActorInfo()
{
	if (!AbilitySystemComponent)
	{
		return;
	}

	// ASC lives on this pawn (owner == avatar), so InitAbilityActorInfo is safe to call from both
	// BeginPlay (covers AI-controlled enemies and remote-client cosmetic setup) and
	// PossessedBy/OnRep_PlayerState (covers the locally-controlled player as soon as possession
	// happens, without waiting a frame for BeginPlay's tag/attribute replication to settle).
	AbilitySystemComponent->InitAbilityActorInfo(this, this);

	if (HasAuthority() && !bAbilitiesInitialized)
	{
		bAbilitiesInitialized = true;
		GrantDodgeAbility();
	}
}

void AShadowGodsCharacterBase::GrantDodgeAbility()
{
	if (DodgeAbilityClass && AbilitySystemComponent)
	{
		const FGameplayAbilitySpec Spec(DodgeAbilityClass, 1, static_cast<int32>(EShadowGodsAbilityInputID::Dodge), this);
		AbilitySystemComponent->GiveAbility(Spec);
	}
}
