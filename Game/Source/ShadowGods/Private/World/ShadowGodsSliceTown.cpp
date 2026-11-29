#include "World/ShadowGodsSliceTown.h"
#include "ShadowGods.h"

using namespace ShadowGodsSliceLayout;
using FBuilding = FShadowGodsSliceArtLayout::FBuilding;
using EBuildingStyle = FShadowGodsSliceArtLayout::EBuildingStyle;

namespace ShadowGodsSliceTown
{
	float FStreet::DistanceTo(const FVector2D& Point) const
	{
		float Best = TNumericLimits<float>::Max();
		const int32 Count = bClosed ? Points.Num() : Points.Num() - 1;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Best = FMath::Min(Best, ShadowGodsSliceLayout::DistanceToSegment(Point, Points[Index], Points[(Index + 1) % Points.Num()]));
		}
		return Best;
	}

	float FStreet::Length() const
	{
		float Total = 0.f;
		const int32 Count = bClosed ? Points.Num() : Points.Num() - 1;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Total += static_cast<float>(FVector2D::Distance(Points[Index], Points[(Index + 1) % Points.Num()]));
		}
		return Total;
	}

	void FStreet::Sample(float Distance, FVector2D& OutPoint, FVector2D& OutDirection) const
	{
		const int32 Count = bClosed ? Points.Num() : Points.Num() - 1;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector2D A = Points[Index];
			const FVector2D B = Points[(Index + 1) % Points.Num()];
			const float Segment = static_cast<float>(FVector2D::Distance(A, B));
			if (Distance <= Segment || Index == Count - 1)
			{
				OutDirection = (B - A) / FMath::Max(Segment, 1.f);
				OutPoint = A + OutDirection * FMath::Min(Distance, Segment);
				return;
			}
			Distance -= Segment;
		}
		OutPoint = Points.Num() > 0 ? Points[0] : FVector2D::ZeroVector;
		OutDirection = FVector2D(1.f, 0.f);
	}

	namespace
	{
		TArray<FVector2D> Circle(float Radius, int32 Steps)
		{
			TArray<FVector2D> Points;
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				const float Angle = 2.f * PI * Step / Steps;
				Points.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
			}
			return Points;
		}

		// The streets, in the order their frontages are filled.
		enum EStreet : int32
		{
			North, South, East, West, Ring, WallLane, FirstLane
		};

		TArray<FStreet> MakeStreets()
		{
			TArray<FStreet> Streets;
			const float Out = CityWallApothem + 300.f;
			Streets.Add({ { FVector2D(CastleRingOuter, 0.f), FVector2D(Out, 0.f) }, CityMainStreetHalfWidth, false });
			Streets.Add({ { FVector2D(-CastleRingOuter, 0.f), FVector2D(-Out, 0.f) }, CityMainStreetHalfWidth, false });
			Streets.Add({ { FVector2D(0.f, CastleRingOuter), FVector2D(0.f, Out) }, CityMainStreetHalfWidth, false });
			Streets.Add({ { FVector2D(0.f, GateSquareY.X), FVector2D(0.f, -Out) }, CityMainStreetHalfWidth, false });
			Streets.Add({ Circle(CityRingRadius, 72), CityRingHalfWidth, true });
			Streets.Add({ Circle(CityLotRadius + 200.f, 72), 230.f, true });
			// Lanes: from the crag street's corners out to the wall lane, and radial lanes through the outer district.
			for (int32 SX = -1; SX <= 1; SX += 2)
			{
				for (int32 SY = -1; SY <= 1; SY += 2)
				{
					const FVector2D Diagonal = FVector2D(SX, SY).GetSafeNormal();
					Streets.Add({ { FVector2D(SX, SY) * CastleRingOuter, Diagonal * (CityLotRadius + 100.f) }, 230.f, false });
				}
			}
			for (int32 Lane = 0; Lane < 8; ++Lane)
			{
				const float Angle = FMath::DegreesToRadians(22.5f + 45.f * Lane);
				const FVector2D Direction(FMath::Cos(Angle), FMath::Sin(Angle));
				if (Direction.Y < -0.8f)
				{
					continue; // the guildhall and the tavern stand there, either side of the western main street
				}
				Streets.Add({ { Direction * (CityRingRadius + CityRingHalfWidth), Direction * (CityLotRadius + 100.f) }, 200.f, false });
			}
			return Streets;
		}

		struct FLot
		{
			FVector2D Center;
			float Yaw = 0.f; // radians
			float Width = 0.f;
			float Depth = 0.f;
			FVector2D Corners[4];

			void Update()
			{
				const FVector2D X(FMath::Cos(Yaw), FMath::Sin(Yaw));
				const FVector2D Y(-X.Y, X.X);
				Corners[0] = Center - X * (Width * 0.5f) - Y * (Depth * 0.5f);
				Corners[1] = Center + X * (Width * 0.5f) - Y * (Depth * 0.5f);
				Corners[2] = Center + X * (Width * 0.5f) + Y * (Depth * 0.5f);
				Corners[3] = Center - X * (Width * 0.5f) + Y * (Depth * 0.5f);
			}

			FVector2D Local(float FX, float FY) const
			{
				const FVector2D X(FMath::Cos(Yaw), FMath::Sin(Yaw));
				const FVector2D Y(-X.Y, X.X);
				return Center + X * (FX * Width) + Y * (FY * Depth);
			}
		};

		/** Separating-axis test; Margin < 0 lets neighbours touch (rows of houses share walls). */
		bool Overlap(const FLot& A, const FLot& B, float Margin = -8.f)
		{
			for (const FLot* Lot : { &A, &B })
			{
				for (int32 Edge = 0; Edge < 4; ++Edge)
				{
					const FVector2D Along = Lot->Corners[(Edge + 1) % 4] - Lot->Corners[Edge];
					const FVector2D Axis = FVector2D(-Along.Y, Along.X).GetSafeNormal();
					double MinA = TNumericLimits<double>::Max(), MaxA = -TNumericLimits<double>::Max();
					double MinB = MinA, MaxB = MaxA;
					for (int32 Corner = 0; Corner < 4; ++Corner)
					{
						const double PA = FVector2D::DotProduct(A.Corners[Corner], Axis);
						const double PB = FVector2D::DotProduct(B.Corners[Corner], Axis);
						MinA = FMath::Min(MinA, PA); MaxA = FMath::Max(MaxA, PA);
						MinB = FMath::Min(MinB, PB); MaxB = FMath::Max(MaxB, PB);
					}
					if (MaxA + Margin <= MinB || MaxB + Margin <= MinA)
					{
						return false;
					}
				}
			}
			return true;
		}

		/** Ground no house may stand on: the crag and its street, the square, the wall lane, the fountain and well. */
		bool IsReserved(const FVector2D& Point)
		{
			if (IsInTownCore(Point) || Point.Size() > CityLotRadius)
			{
				return true;
			}
			return FVector2D::Distance(Point, FVector2D(FountainCenter.X, FountainCenter.Y)) < FountainRadius + 200.f
				|| FVector2D::Distance(Point, FVector2D(WellCenter.X, WellCenter.Y)) < WellRadius + 220.f;
		}

		class FPlanner
		{
		public:
			FPlanner(FShadowGodsSliceArtLayout& InLayout) : Layout(InLayout), Random(9001), Streets(GetStreets()) {}

			bool Fits(const FLot& Lot, int32 IgnoreStreet = INDEX_NONE) const
			{
				for (int32 FX = -1; FX <= 1; ++FX)
				{
					for (int32 FY = -1; FY <= 1; ++FY)
					{
						const FVector2D Point = Lot.Local(FX * 0.5f, FY * 0.5f);
						if (IsReserved(Point))
						{
							return false;
						}
						for (int32 Index = 0; Index < Streets.Num(); ++Index)
						{
							if (Index != IgnoreStreet && Streets[Index].DistanceTo(Point) < Streets[Index].HalfWidth + 10.f)
							{
								return false;
							}
						}
					}
				}
				for (const FLot& Other : Lots)
				{
					if (FVector2D::Distance(Other.Center, Lot.Center) < 2600.f && Overlap(Lot, Other))
					{
						return false;
					}
				}
				return true;
			}

			void Add(const FLot& Lot, EBuildingStyle Style, int32 Storeys, bool bRidgeAlongStreet)
			{
				Lots.Add(Lot);
				FBuilding& Building = Layout.Buildings.AddDefaulted_GetRef();
				Building.Location = FVector(Lot.Center, 0.f);
				Building.Yaw = FMath::RadiansToDegrees(Lot.Yaw);
				Building.Width = Lot.Width;
				Building.Depth = Lot.Depth;
				Building.Storeys = Storeys;
				Building.Style = Style;
				Building.bRidgeAlongStreet = bRidgeAlongStreet;
				Building.Seed = 7000 + Layout.Buildings.Num() * 13;
			}

			/** A landmark at a fixed spot, facing (local +Y) the given direction. */
			void AddLandmark(const FVector2D& Center, const FVector2D& Facing, float Width, float Depth, EBuildingStyle Style, int32 Storeys)
			{
				FLot Lot;
				Lot.Center = Center;
				Lot.Yaw = FMath::Atan2(Facing.Y, Facing.X) - HALF_PI;
				Lot.Width = Width;
				Lot.Depth = Depth;
				Lot.Update();
				if (!Fits(Lot))
				{
					UE_LOG(LogShadowGods, Warning, TEXT("Town plan: landmark at %s overlaps a street or another building."), *Center.ToString());
				}
				Add(Lot, Style, Storeys, false);
			}

			/** Houses along one side (+1 left of travel, -1 right) of a street, filling its frontage. */
			int32 Frontage(const FStreet& Street, int32 Side, int32 MinStoreys, int32 MaxStoreys, float ShopChance, float StoneChance)
			{
				const float Length = Street.Length();
				float Distance = 60.f;
				int32 Count = 0;
				while (Distance < Length - 150.f)
				{
					const float Width = Random.FRandRange(430.f, 660.f);
					if (!Street.bClosed && Distance + Width > Length)
					{
						break;
					}
					FVector2D Middle, Direction;
					Street.Sample(Distance + Width * 0.5f, Middle, Direction);
					const FVector2D Normal = FVector2D(-Direction.Y, Direction.X) * Side;
					bool bPlaced = false;
					const float Depths[] = { static_cast<float>(Random.FRandRange(640.f, 820.f)), 560.f, 470.f, 400.f };
					for (float Depth : Depths)
					{
						FLot Lot;
						Lot.Width = Width;
						Lot.Depth = Depth;
						Lot.Center = Middle + Normal * (Street.HalfWidth + Random.FRandRange(0.f, 40.f) + Depth * 0.5f);
						// Local +Y faces the street; a little crookedness, as built by hand.
						Lot.Yaw = FMath::Atan2(-Normal.Y, -Normal.X) - HALF_PI + FMath::DegreesToRadians(Random.FRandRange(-2.5f, 2.5f));
						Lot.Update();
						if (Fits(Lot))
						{
							const float Roll = Random.FRand();
							const EBuildingStyle Style = Roll < ShopChance ? EBuildingStyle::Shop : (Roll < ShopChance + StoneChance ? EBuildingStyle::Stone : EBuildingStyle::Timber);
							const int32 Storeys = Random.RandRange(MinStoreys, MaxStoreys);
							const bool bAlong = Style == EBuildingStyle::Stone ? false : (Width > Depth * 1.05f ? Random.FRand() < 0.8f : Random.FRand() < 0.35f);
							Add(Lot, Style, Storeys, bAlong);
							bPlaced = true;
							break;
						}
					}
					if (bPlaced)
					{
						++Count;
						// Mostly shared walls; now and then an alley.
						Distance += Width + (Random.FRand() < 0.1f ? Random.FRandRange(180.f, 320.f) : Random.FRandRange(0.f, 30.f));
					}
					else
					{
						Distance += 110.f;
					}
				}
				return Count;
			}

			/** Lamp posts along a street, alternating sides, clear of crossings. */
			void Lamps(const FStreet& Street, float Spacing, int32 StreetIndex)
			{
				const float Length = Street.Length();
				int32 Side = 1;
				for (float Distance = Spacing * 0.5f; Distance < Length - 200.f; Distance += Spacing)
				{
					FVector2D Point, Direction;
					Street.Sample(Distance, Point, Direction);
					const FVector2D Normal = FVector2D(-Direction.Y, Direction.X) * Side;
					const FVector2D Base = Point + Normal * (Street.HalfWidth - 55.f);
					Side = -Side;
					bool bCrossing = IsInTownCore(Base, 150.f) || Base.Size() > CityLotRadius + 60.f;
					for (int32 Index = 0; Index < Streets.Num() && !bCrossing; ++Index)
					{
						bCrossing = Index != StreetIndex && Streets[Index].DistanceTo(Base) < Streets[Index].HalfWidth + 90.f;
					}
					if (!bCrossing)
					{
						Layout.Lamps.Add({ FVector(Base, 0.f), FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(-Normal.Y, -Normal.X)), 0.f), 0.f, 0.f });
					}
				}
			}

			/** Clutter against some house fronts, and trees in the larger yards between houses. */
			void Dressing()
			{
				for (const FLot& Lot : Lots)
				{
					if (Random.FRand() < 0.34f)
					{
						const float Along = Random.FRandRange(-0.32f, 0.32f);
						const FVector2D Front = Lot.Local(Along, 0.5f) + FVector2D(-FMath::Sin(Lot.Yaw), FMath::Cos(Lot.Yaw)) * 45.f;
						Layout.Clutter.Add({ FVector(Front, 0.f), FRotator(0.f, FMath::RadiansToDegrees(Lot.Yaw), 0.f), 0.f, static_cast<float>(Random.RandRange(0, 2)) });
					}
				}
				int32 Planted = 0;
				for (int32 Attempt = 0; Attempt < 3000 && Planted < 26; ++Attempt)
				{
					const float Angle = Random.FRandRange(0.f, 2.f * PI);
					const FVector2D Spot = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Random.FRandRange(CastleRingOuter * 1.3f, CityLotRadius - 150.f);
					if (IsReserved(Spot))
					{
						continue;
					}
					bool bClear = true;
					for (const FStreet& Street : Streets)
					{
						bClear &= Street.DistanceTo(Spot) > Street.HalfWidth + 110.f;
					}
					for (const FLot& Lot : Lots)
					{
						if (!bClear)
						{
							break;
						}
						const FVector2D Local = (Spot - Lot.Center).GetRotated(-FMath::RadiansToDegrees(Lot.Yaw));
						bClear = FMath::Abs(Local.X) > Lot.Width * 0.5f + 130.f || FMath::Abs(Local.Y) > Lot.Depth * 0.5f + 130.f;
					}
					for (const FShadowGodsSliceArtLayout::FPlacement& Tree : Layout.TownTrees)
					{
						bClear &= FVector2D::Distance(FVector2D(Tree.Location), Spot) > 600.f;
					}
					if (bClear)
					{
						Layout.TownTrees.Add({ FVector(Spot, 0.f), FRotator::ZeroRotator, static_cast<float>(Random.FRandRange(380.f, 560.f)), static_cast<float>(Random.FRandRange(170.f, 240.f)) });
						++Planted;
					}
				}
			}

			FShadowGodsSliceArtLayout& Layout;
			FRandomStream Random;
			const TArray<FStreet>& Streets;
			TArray<FLot> Lots;
		};
	}

	const TArray<FStreet>& GetStreets()
	{
		static const TArray<FStreet> Streets = MakeStreets();
		return Streets;
	}

	bool IsInTownCore(const FVector2D& Point, float Margin)
	{
		if (FMath::Max(FMath::Abs(Point.X), FMath::Abs(Point.Y)) < CastleRingOuter + Margin)
		{
			return true;
		}
		return Point.X > GateSquareX.X - Margin && Point.X < GateSquareX.Y + Margin && Point.Y > GateSquareY.X - Margin && Point.Y < GateSquareY.Y + Margin;
	}

	void Plan(FShadowGodsSliceArtLayout& Layout)
	{
		FPlanner Planner(Layout);
		const TArray<FStreet>& Streets = GetStreets();

		// The square's landmarks: the guildhall and the tavern face the citadel across it from the
		// west, either side of the main street; the chapel stands in the south-east district.
		Planner.AddLandmark(FVector2D(-1480.f, -5660.f), FVector2D(0.f, 1.f), 1720.f, 1000.f, EBuildingStyle::Guildhall, 2);
		Planner.AddLandmark(FVector2D(1470.f, -5620.f), FVector2D(0.f, 1.f), 1700.f, 920.f, EBuildingStyle::Tavern, 3);
		{
			const float Angle = FMath::DegreesToRadians(123.75f);
			const FVector2D Out(FMath::Cos(Angle), FMath::Sin(Angle));
			Planner.AddLandmark(Out * 5880.f, -Out, 900.f, 1480.f, EBuildingStyle::Chapel, 1);
		}

		// The square's north and south sides, then the street round the crag, then the main
		// streets, the ring street, the lane along the wall and the lanes.
		FStreet SquareNorth{ { FVector2D(GateSquareX.Y, GateSquareY.X), FVector2D(GateSquareX.Y, GateSquareY.Y) }, 1.f, false };
		FStreet SquareSouth{ { FVector2D(GateSquareX.X, GateSquareY.Y), FVector2D(GateSquareX.X, GateSquareY.X) }, 1.f, false };
		int32 Count = Planner.Frontage(SquareNorth, -1, 2, 3, 0.6f, 0.2f) + Planner.Frontage(SquareSouth, -1, 2, 3, 0.6f, 0.2f);
		const float R = CastleRingOuter;
		FStreet Crag{ { FVector2D(R, -R), FVector2D(R, R), FVector2D(-R, R), FVector2D(-R, -R) }, 1.f, false };
		Count += Planner.Frontage(Crag, -1, 2, 3, 0.3f, 0.3f);
		for (int32 Index = North; Index <= West; ++Index)
		{
			Count += Planner.Frontage(Streets[Index], 1, 2, 3, 0.45f, 0.2f);
			Count += Planner.Frontage(Streets[Index], -1, 2, 3, 0.45f, 0.2f);
		}
		Count += Planner.Frontage(Streets[Ring], 1, 2, 3, 0.25f, 0.2f);
		Count += Planner.Frontage(Streets[Ring], -1, 1, 2, 0.2f, 0.2f);
		for (int32 Index = FirstLane; Index < Streets.Num(); ++Index)
		{
			Count += Planner.Frontage(Streets[Index], 1, 1, 2, 0.f, 0.2f);
			Count += Planner.Frontage(Streets[Index], -1, 1, 2, 0.f, 0.2f);
		}
		Count += Planner.Frontage(Streets[WallLane], 1, 1, 2, 0.f, 0.15f);

		for (int32 Index = North; Index <= West; ++Index)
		{
			Planner.Lamps(Streets[Index], 1250.f, Index);
		}
		Planner.Lamps(Streets[Ring], 1500.f, Ring);
		Planner.Dressing();

		UE_LOG(LogShadowGods, Log, TEXT("Town plan: %d buildings (%d along the streets), %d lamps, %d clutter piles, %d yard trees."),
			Layout.Buildings.Num(), Count, Layout.Lamps.Num(), Layout.Clutter.Num(), Layout.TownTrees.Num());
	}
}
