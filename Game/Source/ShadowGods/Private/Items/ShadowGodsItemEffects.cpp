#include "Items/ShadowGodsItemEffects.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Abilities/ShadowGodsNativeEffects.h"
#include "AbilitySystemComponent.h"
#include "ShadowGods.h"
#include "ShadowGodsGameplayTags.h"

namespace ShadowGodsItemEffects
{
	using UAttrs = UShadowGodsCoreAttributeSet;

	namespace Private
	{
		struct FVital
		{
			FName Name;
			FGameplayAttribute Attribute;
			FGameplayAttribute MaxAttribute;
		};

		const TArray<FVital>& GetVitals()
		{
			static const TArray<FVital> Vitals = {
				{ TEXT("Health"), UAttrs::GetHealthAttribute(), UAttrs::GetMaxHealthAttribute() },
				{ TEXT("Stamina"), UAttrs::GetStaminaAttribute(), UAttrs::GetMaxStaminaAttribute() },
				{ TEXT("Mana"), UAttrs::GetManaAttribute(), UAttrs::GetMaxManaAttribute() },
				{ TEXT("Poise"), UAttrs::GetPoiseAttribute(), UAttrs::GetMaxPoiseAttribute() },
			};
			return Vitals;
		}

		/** Seconds between a heal-over-time's ticks. */
		constexpr float HealOverTimePeriod = 1.f;

		FActiveGameplayEffectHandle ApplyStatEffect(UAbilitySystemComponent& ASC, TSubclassOf<UGameplayEffect> EffectClass, const TMap<FName, float>& Values, float DurationSeconds)
		{
			const FGameplayEffectSpecHandle Spec = ASC.MakeOutgoingSpec(EffectClass, 1, ASC.MakeEffectContext());
			if (!Spec.IsValid())
			{
				return FActiveGameplayEffectHandle();
			}
			// Every stat's magnitude is set (0 when unnamed): an unset SetByCaller is an error.
			for (const FStat& Stat : GetStats())
			{
				Spec.Data->SetSetByCallerMagnitude(Stat.DataTag, Values.FindRef(Stat.Name));
			}
			if (DurationSeconds > 0.f)
			{
				Spec.Data->SetDuration(DurationSeconds, true);
			}
			return ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		}

		void Heal(UAbilitySystemComponent& ASC, float Amount)
		{
			const FGameplayEffectSpecHandle Spec = ASC.MakeOutgoingSpec(UGE_ShadowGodsHeal::StaticClass(), 1, ASC.MakeEffectContext());
			if (Spec.IsValid() && Amount > 0.f)
			{
				Spec.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Heal_Base, Amount);
				ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
			}
		}

		/** The use's numbers, checked against what its UseEffect may name. */
		bool ParseUse(const FST_ItemDefinition& Item, TMap<FName, float>& OutValues, FString& OutError)
		{
			TArray<FName> Allowed;
			switch (Item.UseEffect)
			{
			case EShadowGodsUseEffect::Heal:
			case EShadowGodsUseEffect::HealOverTime:
				Allowed = { TEXT("Health") };
				break;
			case EShadowGodsUseEffect::Restore:
				Allowed = GetVitalNames();
				break;
			case EShadowGodsUseEffect::Buff:
				Allowed = GetStatNames();
				break;
			default:
				break;
			}
			return ParseStats(Item.UseStats, Allowed, OutValues, &OutError);
		}
	}

	const TArray<FStat>& GetStats()
	{
		static const TArray<FStat> Stats = {
			{ TEXT("MaxHealth"), UAttrs::GetMaxHealthAttribute(), ShadowGodsGameplayTags::Data_Stat_MaxHealth },
			{ TEXT("MaxStamina"), UAttrs::GetMaxStaminaAttribute(), ShadowGodsGameplayTags::Data_Stat_MaxStamina },
			{ TEXT("MaxPoise"), UAttrs::GetMaxPoiseAttribute(), ShadowGodsGameplayTags::Data_Stat_MaxPoise },
			{ TEXT("MaxMana"), UAttrs::GetMaxManaAttribute(), ShadowGodsGameplayTags::Data_Stat_MaxMana },
			{ TEXT("AttackPower"), UAttrs::GetAttackPowerAttribute(), ShadowGodsGameplayTags::Data_Stat_AttackPower },
			{ TEXT("Defense"), UAttrs::GetDefenseAttribute(), ShadowGodsGameplayTags::Data_Stat_Defense },
			{ TEXT("MoveSpeedMultiplier"), UAttrs::GetMoveSpeedMultiplierAttribute(), ShadowGodsGameplayTags::Data_Stat_MoveSpeedMultiplier },
		};
		return Stats;
	}

	TArray<FName> GetStatNames()
	{
		TArray<FName> Names;
		for (const FStat& Stat : GetStats())
		{
			Names.Add(Stat.Name);
		}
		return Names;
	}

	TArray<FName> GetVitalNames()
	{
		TArray<FName> Names;
		for (const Private::FVital& Vital : Private::GetVitals())
		{
			Names.Add(Vital.Name);
		}
		return Names;
	}

	bool ParseStats(const FString& Text, const TArray<FName>& AllowedNames, TMap<FName, float>& OutValues, FString* OutError)
	{
		OutValues.Reset();
		auto Fail = [&OutValues, OutError](const FString& Reason)
		{
			OutValues.Reset();
			if (OutError)
			{
				*OutError = Reason;
			}
			return false;
		};

		TArray<FString> Pairs;
		Text.ParseIntoArray(Pairs, TEXT(";"), true);
		for (const FString& RawPair : Pairs)
		{
			const FString Pair = RawPair.TrimStartAndEnd();
			if (Pair.IsEmpty())
			{
				continue;
			}
			FString Key, Value;
			if (!Pair.Split(TEXT("="), &Key, &Value))
			{
				return Fail(FString::Printf(TEXT("'%s' is not Name=Value"), *Pair));
			}
			Key.TrimStartAndEndInline();
			Value.TrimStartAndEndInline();
			// FName comparison ignores case; the names must still be spelled as the attributes are.
			const FName* Allowed = AllowedNames.FindByPredicate([&Key](const FName& Name) { return Name.ToString().Equals(Key, ESearchCase::CaseSensitive); });
			if (!Allowed)
			{
				TArray<FString> Names;
				for (const FName& Name : AllowedNames)
				{
					Names.Add(Name.ToString());
				}
				return Fail(FString::Printf(TEXT("'%s' is not one of: %s"), *Key, Names.Num() > 0 ? *FString::Join(Names, TEXT(", ")) : TEXT("(nothing: this use takes no stats)")));
			}
			if (Value.IsEmpty() || !Value.IsNumeric())
			{
				return Fail(FString::Printf(TEXT("'%s' is not a number (%s)"), *Value, *Key));
			}
			if (OutValues.Contains(*Allowed))
			{
				return Fail(FString::Printf(TEXT("%s is given twice"), *Key));
			}
			OutValues.Add(*Allowed, FCString::Atof(*Value));
		}
		return true;
	}

	bool ValidateItem(const FST_ItemDefinition& Item, FString& OutError)
	{
		TMap<FName, float> Values;
		FString Error;
		if (!ParseStats(Item.EquipStats, GetStatNames(), Values, &Error))
		{
			OutError = FString::Printf(TEXT("EquipStats: %s"), *Error);
			return false;
		}
		if (Values.Num() > 0 && Item.EquipSlot == EShadowGodsEquipSlot::None)
		{
			OutError = TEXT("EquipStats on an item that is never worn (EquipSlot None)");
			return false;
		}

		const bool bHasUseColumns = !Item.UseStats.IsEmpty() || Item.UseDurationSeconds != 0.f;
		if (Item.UseEffect == EShadowGodsUseEffect::None)
		{
			if (bHasUseColumns)
			{
				OutError = TEXT("UseStats / UseDurationSeconds without a UseEffect");
				return false;
			}
			return true;
		}
		if (Item.ItemType != EShadowGodsItemType::Consumable)
		{
			OutError = TEXT("a UseEffect on an item that is not a Consumable");
			return false;
		}
		if (!Private::ParseUse(Item, Values, Error))
		{
			OutError = FString::Printf(TEXT("UseStats: %s"), *Error);
			return false;
		}

		const bool bTimed = Item.UseEffect == EShadowGodsUseEffect::Buff || Item.UseEffect == EShadowGodsUseEffect::HealOverTime;
		if (bTimed != (Item.UseDurationSeconds > 0.f))
		{
			OutError = bTimed ? TEXT("a Buff or HealOverTime needs a positive UseDurationSeconds") : TEXT("UseDurationSeconds on an instant use");
			return false;
		}
		if (Item.UseEffect == EShadowGodsUseEffect::Heal)
		{
			// No UseStats: the difficulty's potion strength.
			return true;
		}
		if (Values.Num() == 0)
		{
			OutError = TEXT("UseStats names nothing to restore or raise");
			return false;
		}
		if (Item.UseEffect != EShadowGodsUseEffect::Buff)
		{
			for (const TPair<FName, float>& Value : Values)
			{
				if (Value.Value <= 0.f || Value.Value > 1.f)
				{
					OutError = FString::Printf(TEXT("UseStats %s=%g is not a fraction of the maximum in (0, 1]"), *Value.Key.ToString(), Value.Value);
					return false;
				}
			}
		}
		return true;
	}

	FActiveGameplayEffectHandle ApplyEquipStats(UAbilitySystemComponent& ASC, const FST_ItemDefinition& Item)
	{
		if (Item.EquipStats.IsEmpty())
		{
			return FActiveGameplayEffectHandle();
		}
		TMap<FName, float> Values;
		FString Error;
		if (!ParseStats(Item.EquipStats, GetStatNames(), Values, &Error))
		{
			UE_LOG(LogShadowGods, Warning, TEXT("Item %s: EquipStats '%s' not applied: %s."), *Item.ItemID.ToString(), *Item.EquipStats, *Error);
			return FActiveGameplayEffectHandle();
		}
		return Values.Num() > 0 ? Private::ApplyStatEffect(ASC, UGE_Item_Stats::StaticClass(), Values, -1.f) : FActiveGameplayEffectHandle();
	}

	bool ApplyUseEffect(UAbilitySystemComponent& ASC, const FST_ItemDefinition& Item, float PotionHealFraction)
	{
		FString Error;
		if (!ValidateItem(Item, Error) || Item.UseEffect == EShadowGodsUseEffect::None)
		{
			UE_LOG(LogShadowGods, Warning, TEXT("Item %s can't be used: %s."), *Item.ItemID.ToString(), Error.IsEmpty() ? TEXT("no UseEffect") : *Error);
			return false;
		}
		TMap<FName, float> Values;
		Private::ParseUse(Item, Values, Error);
		const float MaxHealth = ASC.GetNumericAttribute(UAttrs::GetMaxHealthAttribute());

		switch (Item.UseEffect)
		{
		case EShadowGodsUseEffect::Heal:
			Private::Heal(ASC, MaxHealth * (Values.Contains(TEXT("Health")) ? Values[TEXT("Health")] : PotionHealFraction));
			return true;

		case EShadowGodsUseEffect::Restore:
			for (const Private::FVital& Vital : Private::GetVitals())
			{
				const float* Fraction = Values.Find(Vital.Name);
				if (!Fraction)
				{
					continue;
				}
				const float Max = ASC.GetNumericAttribute(Vital.MaxAttribute);
				if (Vital.Attribute == UAttrs::GetHealthAttribute())
				{
					Private::Heal(ASC, Max * *Fraction);
				}
				else
				{
					const float Current = ASC.GetNumericAttribute(Vital.Attribute);
					ASC.SetNumericAttributeBase(Vital.Attribute, FMath::Min(Max, Current + Max * *Fraction));
				}
			}
			return true;

		case EShadowGodsUseEffect::Buff:
			return Private::ApplyStatEffect(ASC, UGE_Consumable_Buff::StaticClass(), Values, Item.UseDurationSeconds).IsValid();

		case EShadowGodsUseEffect::HealOverTime:
		{
			// One tick a second; the last lands as the effect ends, so the whole amount is restored.
			const int32 Ticks = FMath::Max(1, FMath::RoundToInt(Item.UseDurationSeconds / Private::HealOverTimePeriod));
			const FGameplayEffectSpecHandle Spec = ASC.MakeOutgoingSpec(UGE_HealOverTime::StaticClass(), 1, ASC.MakeEffectContext());
			if (!Spec.IsValid())
			{
				return false;
			}
			Spec.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Heal_Base, MaxHealth * Values[TEXT("Health")] / Ticks);
			Spec.Data->SetDuration(Ticks * Private::HealOverTimePeriod, true);
			return ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()).IsValid();
		}

		default:
			return false;
		}
	}
}
