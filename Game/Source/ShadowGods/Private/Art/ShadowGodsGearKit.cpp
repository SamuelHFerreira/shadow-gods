#include "Art/ShadowGodsGearKit.h"

namespace ShadowGodsGearKit
{
#include "ShadowGodsGearKitTable.inl"

	TArray<FString> SplitList(const TCHAR* List)
	{
		TArray<FString> Out;
		if (List)
		{
			FString(List).ParseIntoArray(Out, TEXT(","), true);
		}
		return Out;
	}

	TArray<TPair<FString, FString>> SplitPairs(const TCHAR* List)
	{
		TArray<TPair<FString, FString>> Out;
		for (const FString& Item : SplitList(List))
		{
			FString Key, Value;
			if (Item.Split(TEXT("="), &Key, &Value))
			{
				Out.Emplace(Key, Value);
			}
		}
		return Out;
	}

	const FGearLook* FindLook(FName Archetype)
	{
		const FString Id = Archetype.ToString();
		for (const FGearLook& Look : GearLooks)
		{
			if (Id == Look.Archetype)
			{
				return &Look;
			}
		}
		return nullptr;
	}

	const FGearPiece* FindPiece(const FString& Name)
	{
		for (const FGearPiece& Piece : GearPieces)
		{
			if (Name == Piece.Name)
			{
				return &Piece;
			}
		}
		return nullptr;
	}

	TArrayView<const FGearAttach> Attaches(const FGearPiece& Piece, bool bQuinn)
	{
		const FGearRange& Range = bQuinn ? Piece.Quinn : Piece.Manny;
		if (Range.Count <= 0 || Range.First < 0 || Range.First + Range.Count > UE_ARRAY_COUNT(GearAttaches))
		{
			return {};
		}
		return TArrayView<const FGearAttach>(&GearAttaches[Range.First], Range.Count);
	}

	const FGearRaceHead* FindRaceHead(FName Race, bool bQuinn)
	{
		const FString Id = Race.IsNone() ? FString(TEXT("Race_Human")) : Race.ToString();
		const TCHAR* Body = bQuinn ? TEXT("Quinn") : TEXT("Manny");
		const FGearRaceHead* Human = nullptr;
		for (const FGearRaceHead& Head : GearRaceHeads)
		{
			if (FCString::Strcmp(Head.Body, Body) != 0)
			{
				continue;
			}
			if (Id == Head.Race)
			{
				return &Head;
			}
			if (FCString::Strcmp(Head.Race, TEXT("Race_Human")) == 0)
			{
				Human = &Head;
			}
		}
		return Human;
	}

	TArray<FString> GarmentCovers(bool bQuinn, const FString& Garment)
	{
		const TCHAR* Body = bQuinn ? TEXT("Quinn") : TEXT("Manny");
		for (const FGearGarmentCover& Cover : GearGarmentCovers)
		{
			if (FCString::Strcmp(Cover.Body, Body) == 0 && Garment == Cover.Garment)
			{
				return SplitList(Cover.Regions);
			}
		}
		return {};
	}

	TArrayView<const FGearLook> AllLooks()
	{
		return TArrayView<const FGearLook>(GearLooks, UE_ARRAY_COUNT(GearLooks));
	}

	TArrayView<const FGearPiece> AllPieces()
	{
		return TArrayView<const FGearPiece>(GearPieces, UE_ARRAY_COUNT(GearPieces));
	}
}
