#include "Art/ShadowGodsCharacterLook.h"
#include "ShadowGods.h"

namespace ShadowGodsLooks
{
	namespace Private
	{
		struct FPendingFile
		{
			const TCHAR* Source;
			void (*RegisterLooks)();
		};

		struct FEntry
		{
			ShadowGodsCharacterArt::FLook Look;
			FString Source;
		};

		struct FRegistry
		{
			TArray<FPendingFile> Pending;
			TMap<FName, FEntry> Looks;
			TArray<FName> Order;
			TMap<FName, TArray<FString>> Duplicates;
			const TCHAR* CurrentSource = nullptr;
		};

		/** Function-local, so looks files can queue themselves during static initialisation in any order. */
		FRegistry& Get()
		{
			static FRegistry Registry;
			return Registry;
		}

		/** Runs the queued looks files (once each), on first use rather than during static initialisation. */
		FRegistry& GetRegistered()
		{
			FRegistry& Registry = Get();
			while (Registry.Pending.Num() > 0)
			{
				const FPendingFile File = Registry.Pending[0];
				Registry.Pending.RemoveAt(0);
				Registry.CurrentSource = File.Source;
				File.RegisterLooks();
				Registry.CurrentSource = nullptr;
			}
			return Registry;
		}
	}

	FAutoRegister::FAutoRegister(const TCHAR* Source, void (*RegisterLooks)())
	{
		Private::Get().Pending.Add({ Source, RegisterLooks });
	}

	void Register(FName Archetype, const ShadowGodsCharacterArt::FLook& Look)
	{
		Private::FRegistry& Registry = Private::Get();
		const FString Source = Registry.CurrentSource ? FString(Registry.CurrentSource) : FString(TEXT("(code)"));
		if (const Private::FEntry* Existing = Registry.Looks.Find(Archetype))
		{
			TArray<FString>& Sources = Registry.Duplicates.FindOrAdd(Archetype);
			if (Sources.Num() == 0)
			{
				Sources.Add(Existing->Source);
			}
			Sources.Add(Source);
			UE_LOG(LogShadowGods, Error, TEXT("Looks: %s is registered by both %s and %s; keeping the first."), *Archetype.ToString(), *Existing->Source, *Source);
			return;
		}
		Registry.Looks.Add(Archetype, Private::FEntry{ Look, Source });
		Registry.Order.Add(Archetype);
	}

	void Register(FName Archetype, TFunctionRef<void(ShadowGodsCharacterArt::FLook&)> Build)
	{
		ShadowGodsCharacterArt::FLook Look;
		Build(Look);
		Register(Archetype, Look);
	}

	const ShadowGodsCharacterArt::FLook* Find(FName Archetype)
	{
		const Private::FEntry* Entry = Private::GetRegistered().Looks.Find(Archetype);
		return Entry ? &Entry->Look : nullptr;
	}

	ShadowGodsCharacterArt::FLook Resolve(FName Archetype, FName Race)
	{
		const ShadowGodsCharacterArt::FLook* Registered = Find(Archetype);
		ShadowGodsCharacterArt::FLook Look = Registered ? *Registered : ShadowGodsCharacterArt::FLook();

		// Playable races change the body's proportions; their outfits come with the archetype.
		const FString RaceId = Race.ToString();
		if (RaceId == TEXT("Race_Dwarf"))
		{
			Look.Scale *= FVector(1.12f, 1.12f, 0.82f);
		}
		else if (RaceId == TEXT("Race_Halfling"))
		{
			Look.Scale *= 0.74f;
		}
		else if (RaceId == TEXT("Race_Elf"))
		{
			Look.Scale *= FVector(0.97f, 0.97f, 1.05f);
		}
		return Look;
	}

	FName GetKitArchetype(FName Archetype)
	{
		const ShadowGodsCharacterArt::FLook* Look = Find(Archetype);
		return Look && !Look->KitLook.IsNone() ? Look->KitLook : Archetype;
	}

	TArray<FName> GetRegisteredArchetypes()
	{
		return Private::GetRegistered().Order;
	}

	FString GetSource(FName Archetype)
	{
		const Private::FEntry* Entry = Private::GetRegistered().Looks.Find(Archetype);
		return Entry ? Entry->Source : FString();
	}

	TArray<FString> GetDuplicateRegistrations()
	{
		TArray<FString> Result;
		for (const TPair<FName, TArray<FString>>& Duplicate : Private::GetRegistered().Duplicates)
		{
			Result.Add(FString::Printf(TEXT("%s (%s)"), *Duplicate.Key.ToString(), *FString::Join(Duplicate.Value, TEXT(", "))));
		}
		return Result;
	}
}
