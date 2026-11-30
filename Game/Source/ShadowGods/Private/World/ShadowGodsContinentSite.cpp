#include "World/ShadowGodsContinentSite.h"

namespace ShadowGodsSiteRegistry
{
	TArray<FShadowGodsSiteRegistrar::FEntry>& GetEntries()
	{
		static TArray<FShadowGodsSiteRegistrar::FEntry> Entries;
		return Entries;
	}
}

FShadowGodsSiteRegistrar::FShadowGodsSiteRegistrar(FName ContinentID, FShadowGodsSiteFactory Factory)
{
	TArray<FEntry>& Entries = ShadowGodsSiteRegistry::GetEntries();
	check(!Entries.ContainsByPredicate([ContinentID](const FEntry& Entry) { return Entry.ContinentID == ContinentID; }));
	Entries.Add({ ContinentID, MoveTemp(Factory) });
}

TArray<FShadowGodsSiteRegistrar::FEntry> FShadowGodsSiteRegistrar::GetSites()
{
	// Static initialisation runs in no set order across files: sort, so every machine agrees.
	TArray<FEntry> Sites = ShadowGodsSiteRegistry::GetEntries();
	Sites.Sort([](const FEntry& A, const FEntry& B)
	{
		const bool bAHome = A.ContinentID == ShadowGodsSites::Valcrest;
		const bool bBHome = B.ContinentID == ShadowGodsSites::Valcrest;
		if (bAHome != bBHome)
		{
			return bAHome;
		}
		return A.ContinentID.LexicalLess(B.ContinentID);
	});
	return Sites;
}

const TArray<TUniquePtr<IShadowGodsContinentSite>>& FShadowGodsSiteRegistrar::GetPrototypes()
{
	static const TArray<TUniquePtr<IShadowGodsContinentSite>> Prototypes = []
	{
		TArray<TUniquePtr<IShadowGodsContinentSite>> Sites;
		for (const FEntry& Entry : GetSites())
		{
			Sites.Add(Entry.Factory());
		}
		return Sites;
	}();
	return Prototypes;
}

const IShadowGodsContinentSite* FShadowGodsSiteRegistrar::FindPrototype(FName ContinentID)
{
	for (const TUniquePtr<IShadowGodsContinentSite>& Site : GetPrototypes())
	{
		if (Site->GetContinentID() == ContinentID)
		{
			return Site.Get();
		}
	}
	return nullptr;
}

FName IShadowGodsContinentSite::GetAmbienceAt(const FVector& Location) const
{
	return TEXT("Amb_Wind");
}

void IShadowGodsContinentSite::SpawnGameplay(FShadowGodsSiteContext& Context)
{
}
