#pragma once

#include "CoreMinimal.h"

/**
 * The generated gear kit (Game/Tools/shadow-god-design-engine, specs/gear): which rigid pieces,
 * undersuit garments and body materials dress each look, and where every piece attaches on the
 * mannequin's bones. The data is ShadowGodsGearKitTable.inl, written by
 * `python3 -m sgde.generators.gear_table` from the SGDE manifest and specs/gear/_looks.json, so
 * the attach transforms live in one place. Lists inside a look are comma-separated
 * ("Tunic=Cloth_Linen,Boots=Leather_Oiled") to keep the generated table flat.
 */
namespace ShadowGodsGearKit
{
	enum class EGearRole : uint8 { None, Main, Off, Shield };

	/** A piece frame relative to its bone, for one body and side (a mirrored left side has Y scale -1). */
	struct FGearAttach
	{
		const TCHAR* Side;
		const TCHAR* Bone;
		FVector3f Translation;
		FQuat4f Rotation;
		FVector3f Scale;
	};

	struct FGearRange
	{
		int32 First;
		int32 Count;
	};

	/** A static mesh /ShadowGodsArt/Meshes/<Kit>/SM_<Name> and its attach entries per body. */
	struct FGearPiece
	{
		const TCHAR* Name;
		const TCHAR* Kit;
		FGearRange Manny;
		FGearRange Quinn;
		int32 Triangles;
	};

	struct FGearGarmentCover
	{
		const TCHAR* Body;
		const TCHAR* Garment;
		const TCHAR* Regions;
	};

	struct FGearRaceHead
	{
		const TCHAR* Race;
		const TCHAR* Body;
		const TCHAR* Pieces;
		const TCHAR* Hair;
		float HeadScale;
	};

	struct FGearLookItem
	{
		const TCHAR* Piece;
		/** nullptr: every side the piece has; otherwise only that side ("" is the unsided entry). */
		const TCHAR* Side;
		EGearRole Role;
	};

	struct FGearLook
	{
		const TCHAR* Archetype;
		const TCHAR* Body;
		const TCHAR* Skin;
		bool bRaceHead;
		bool bRaceHair;
		const TCHAR* Garments;   // Name=Family,...
		const TCHAR* BodySlots;  // Body_Region=Family,...
		const TCHAR* Hide;       // Body_Region,...
		const TCHAR* Phase2;     // Piece=Replacement,...
		const FGearLookItem* Items;
		int32 NumItems;
	};

	const FGearLook* FindLook(FName Archetype);
	const FGearPiece* FindPiece(const FString& Name);
	/** The attach entries of a piece on a body ("Manny" / "Quinn"). */
	TArrayView<const FGearAttach> Attaches(const FGearPiece& Piece, bool bQuinn);
	const FGearRaceHead* FindRaceHead(FName Race, bool bQuinn);
	/** Body regions a garment hides on a body (from the garments manifest). */
	TArray<FString> GarmentCovers(bool bQuinn, const FString& Garment);

	/** "A,B,C" -> {A, B, C}; "K=V,..." pairs via SplitPairs. */
	TArray<FString> SplitList(const TCHAR* List);
	TArray<TPair<FString, FString>> SplitPairs(const TCHAR* List);

	TArrayView<const FGearLook> AllLooks();
	TArrayView<const FGearPiece> AllPieces();
}
