#include "Abilities/GA_Sprint.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "ShadowGodsGameplayTags.h"

UGA_Sprint::UGA_Sprint()
{
	InputID = EShadowGodsAbilityInputID::Sprint;
	SetAssetTags(FGameplayTagContainer(ShadowGodsGameplayTags::Ability_Sprint));
	// The base class makes every ability cancel a sprint; this one must not cancel itself.
	CancelAbilitiesWithTag.RemoveTag(ShadowGodsGameplayTags::Ability_Sprint);

	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Sprinting);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Dodging);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Blocking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Casting);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Sprinting);
}

bool UGA_Sprint::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	return ASC && ASC->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetStaminaAttribute()) >= MinStaminaToStart;
}

void UGA_Sprint::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
	}
	// Otherwise stays active until the input is released or the stamina runs out.
}

void UGA_Sprint::InputReleased(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
	Super::InputReleased(Handle, ActorInfo, ActivationInfo);
	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}
