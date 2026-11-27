#include "Abilities/GA_MeleeStrike.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/EngineTypes.h"

UGA_MeleeStrike::UGA_MeleeStrike()
{
	// Declared in the header but never defined (link error). Melee strikes are bound to the
	// light-attack input by default; talent Blueprints (e.g. Heavy Slash) can override this.
	InputID = EShadowGodsAbilityInputID::LightAttack;
}

void UGA_MeleeStrike::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (Avatar)
	{
		const FVector TraceCenter = Avatar->GetActorLocation() + Avatar->GetActorForwardVector() * Range;

		TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
		ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_Pawn));

		TArray<AActor*> IgnoreActors;
		IgnoreActors.Add(Avatar);

		TArray<AActor*> OverlappedActors;
		UKismetSystemLibrary::SphereOverlapActors(Avatar, TraceCenter, Radius, ObjectTypes, nullptr, IgnoreActors, OverlappedActors);

		int32 HitCount = 0;
		for (AActor* Target : OverlappedActors)
		{
			if (HitCount >= MaxTargets)
			{
				break;
			}
			ApplyDamageToTarget(Target, DamageBase, PoiseDamageBase);
			++HitCount;
		}
	}

	K2_EndAbility();
}
