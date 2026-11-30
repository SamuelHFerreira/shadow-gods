#include "World/ShadowGodsGaleportLayout.h"

using namespace ShadowGodsSliceLayout;

namespace ShadowGodsGaleport
{
namespace
{
	using FBuilding = FShadowGodsSliceArtLayout::FBuilding;
	using EStyle = FShadowGodsSliceArtLayout::EBuildingStyle;

	/** A rectangle in Galeport's plane: local X along Width (Yaw from the plan's X), +Y its front. */
	struct FRect
	{
		FVector2D Center = FVector2D::ZeroVector;
		float Yaw = 0.f;
		float HalfWidth = 0.f;
		float HalfDepth = 0.f;
	};

	FVector2D ToRect(const FRect& Rect, const FVector2D& Point)
	{
		return (Point - Rect.Center).GetRotated(-Rect.Yaw);
	}

	float BoxDistance(const FVector2D& Point, float HalfWidth, float HalfDepth)
	{
		const float DX = FMath::Max(FMath::Abs(static_cast<float>(Point.X)) - HalfWidth, 0.f);
		const float DY = FMath::Max(FMath::Abs(static_cast<float>(Point.Y)) - HalfDepth, 0.f);
		return FMath::Sqrt(DX * DX + DY * DY);
	}

	TArray<FVector2D> Corners(const FRect& Rect)
	{
		TArray<FVector2D> Out;
		for (const FVector2D& Sign : { FVector2D(-1.f, -1.f), FVector2D(1.f, -1.f), FVector2D(1.f, 1.f), FVector2D(-1.f, 1.f) })
		{
			Out.Add(Rect.Center + FVector2D(Sign.X * Rect.HalfWidth, Sign.Y * Rect.HalfDepth).GetRotated(Rect.Yaw));
		}
		return Out;
	}

	bool SegmentsCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		auto Cross = [](const FVector2D& O, const FVector2D& P, const FVector2D& Q) { return (P.X - O.X) * (Q.Y - O.Y) - (P.Y - O.Y) * (Q.X - O.X); };
		const double D1 = Cross(C, D, A), D2 = Cross(C, D, B), D3 = Cross(A, B, C), D4 = Cross(A, B, D);
		return (D1 > 0.0) != (D2 > 0.0) && (D3 > 0.0) != (D4 > 0.0);
	}

	/** Distance between a rectangle and a segment (0 when they touch). */
	float RectSegmentDistance(const FRect& Rect, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D LA = ToRect(Rect, A), LB = ToRect(Rect, B);
		const FVector2D Box[] = { FVector2D(-Rect.HalfWidth, -Rect.HalfDepth), FVector2D(Rect.HalfWidth, -Rect.HalfDepth), FVector2D(Rect.HalfWidth, Rect.HalfDepth), FVector2D(-Rect.HalfWidth, Rect.HalfDepth) };
		for (int32 Index = 0; Index < 4; ++Index)
		{
			if (SegmentsCross(LA, LB, Box[Index], Box[(Index + 1) % 4]))
			{
				return 0.f;
			}
		}
		float Best = FMath::Min(BoxDistance(LA, Rect.HalfWidth, Rect.HalfDepth), BoxDistance(LB, Rect.HalfWidth, Rect.HalfDepth));
		for (const FVector2D& Corner : Box)
		{
			Best = FMath::Min(Best, DistanceToSegment(Corner, LA, LB));
		}
		return Best;
	}

	/** Separating axes, with the rectangles grown by Margin. */
	bool RectsOverlap(const FRect& First, const FRect& Second, float Margin)
	{
		const TArray<FVector2D> CornersA = Corners(First);
		const TArray<FVector2D> CornersB = Corners(Second);
		for (const FRect* Rect : { &First, &Second })
		{
			for (int32 Axis = 0; Axis < 2; ++Axis)
			{
				const FVector2D Direction = Polar(Rect->Yaw + 90.f * Axis, 1.f);
				auto Project = [&Direction](const TArray<FVector2D>& Points, float& Min, float& Max)
				{
					Min = TNumericLimits<float>::Max();
					Max = TNumericLimits<float>::Lowest();
					for (const FVector2D& Point : Points)
					{
						const float Value = static_cast<float>(FVector2D::DotProduct(Point, Direction));
						Min = FMath::Min(Min, Value);
						Max = FMath::Max(Max, Value);
					}
				};
				float A0, A1, B0, B1;
				Project(CornersA, A0, A1);
				Project(CornersB, B0, B1);
				if (A1 + Margin < B0 || B1 + Margin < A0)
				{
					return false;
				}
			}
		}
		return true;
	}

	float RectCircleDistance(const FRect& Rect, const FVector2D& Center, float Radius)
	{
		return BoxDistance(ToRect(Rect, Center), Rect.HalfWidth, Rect.HalfDepth) - Radius;
	}

	FRect DeckRect(const FDeck& Deck)
	{
		return { Polar(Deck.Angle, (Deck.RootRadius + Deck.TipRadius) * 0.5f), Deck.Angle, Deck.Length() * 0.5f, Deck.HalfWidth };
	}

	/** A building's rectangle in the plan (FBuilding's Yaw is world; Width along its X). */
	FRect BuildingRect(const FBuilding& Building)
	{
		return { ToLocal(Building.Location), static_cast<float>(FRotator::NormalizeAxis(Building.Yaw - GaleportFrontYaw)), Building.Width * 0.5f, Building.Depth * 0.5f };
	}

	FPlan BuildPlan()
	{
		FPlan Plan;

		// --- Streets: the square, six avenues, the ring, spurs out to the destinations ------------
		auto AddNode = [&Plan](const FVector2D& Point, FName Name = NAME_None)
		{
			const int32 Index = Plan.Nodes.Add(Point);
			if (!Name.IsNone())
			{
				Plan.NamedNodes.Add(Name, Index);
			}
			return Index;
		};
		auto AddEdge = [&Plan](int32 A, int32 B, float HalfWidth = StreetHalfWidth)
		{
			Plan.Edges.Add({ A, B, HalfWidth });
		};

		const int32 Avenues[] = { 0, 60, -60, 120, -120, 180 };
		TMap<int32, int32> SquareNodes;
		for (int32 Angle : Avenues)
		{
			SquareNodes.Add(Angle, AddNode(Polar(Angle, SquareRadius * 0.72f)));
		}
		TArray<int32> RingAngles;
		for (int32 Angle = -180; Angle < 180; Angle += 10)
		{
			RingAngles.Add(Angle);
		}
		for (int32 Angle : { -98, -80, -52, -40, -18, 21, 40, 92, 148 })
		{
			RingAngles.AddUnique(Angle);
		}
		RingAngles.Sort();
		TMap<int32, int32> RingNodes;
		for (int32 Angle : RingAngles)
		{
			RingNodes.Add(Angle, AddNode(Polar(Angle, RingRadius)));
		}
		for (int32 Index = 0; Index < RingAngles.Num(); ++Index)
		{
			AddEdge(RingNodes[RingAngles[Index]], RingNodes[RingAngles[(Index + 1) % RingAngles.Num()]]);
		}
		auto Ring = [&RingNodes](int32 Angle) { return RingNodes.FindChecked(Angle == 180 ? -180 : Angle); };
		for (int32 Angle : Avenues)
		{
			AddEdge(SquareNodes[Angle], Ring(Angle));
		}
		// Across the square between avenues, clear of the monument.
		for (int32 I = 0; I < UE_ARRAY_COUNT(Avenues); ++I)
		{
			for (int32 J = I + 1; J < UE_ARRAY_COUNT(Avenues); ++J)
			{
				if (FMath::Abs(FRotator::NormalizeAxis(static_cast<float>(Avenues[I] - Avenues[J]))) <= 125.f)
				{
					AddEdge(SquareNodes[Avenues[I]], SquareNodes[Avenues[J]]);
				}
			}
		}

		// --- Decks out over the drop ---------------------------------------------------------------
		auto AddDeck = [&Plan](FName Name, EDeck Kind, float Angle, float Out, float HalfWidth)
		{
			FDeck Deck;
			Deck.Name = Name;
			Deck.Kind = Kind;
			Deck.Angle = Angle;
			const float Edge = GaleportEdgeRadius(Angle);
			Deck.RootRadius = Edge - GaleportRimInset - 120.f;
			Deck.TipRadius = Edge + Out;
			Deck.HalfWidth = HalfWidth;
			Plan.Decks.Add(Deck);
		};
		AddDeck(TEXT("GrandPier"), EDeck::Pier, 0.f, 2800.f, 450.f);
		AddDeck(TEXT("EastPier"), EDeck::Pier, -80.f, 2300.f, 340.f);
		AddDeck(TEXT("SouthPier"), EDeck::Pier, 40.f, 2300.f, 340.f);
		AddDeck(TEXT("WestPier"), EDeck::Pier, 92.f, 2300.f, 340.f);
		AddDeck(TEXT("Slipway"), EDeck::Slipway, 60.f, 2400.f, 700.f);
		AddDeck(TEXT("OverlookNorth"), EDeck::Balcony, -150.f, 650.f, 380.f);
		AddDeck(TEXT("OverlookEast"), EDeck::Balcony, -60.f, 650.f, 380.f);

		// --- The players' berths --------------------------------------------------------------------
		// Off the free sides of the Grand, East and West Piers (their cranes and moored ships are on
		// the other), sterns 3 m clear of the cliff's edge; then the East Pier merchant's place, its
		// near side out past the crane's jib and its stern past the east overlook. A ship moored there
		// stands in for the merchant.
		auto AddBerth = [&Plan](FName DeckName, float Side, float Clearance, float AlongStart)
		{
			const FDeck* Deck = Plan.FindDeck(DeckName);
			FBerth& Berth = Plan.Berths.AddDefaulted_GetRef();
			Berth.Deck = DeckName;
			Berth.Side = Side;
			Berth.AlongStart = AlongStart;
			Berth.AlongEnd = AlongStart + BerthLength;
			Berth.LateralNear = Deck->HalfWidth + Clearance;
			Berth.LateralFar = Berth.LateralNear + BerthWidth;
			Berth.BowAlong = Deck->Length() - 70.f;
		};
		const float RimAlong = GaleportRimInset + 120.f;
		AddBerth(TEXT("GrandPier"), 1.f, 70.f, RimAlong + 300.f);
		AddBerth(TEXT("EastPier"), -1.f, 70.f, RimAlong + 300.f);
		AddBerth(TEXT("WestPier"), 1.f, 70.f, RimAlong + 300.f);
		AddBerth(TEXT("EastPier"), 1.f, 600.f, 1500.f);

		// --- Spurs to the destinations ---------------------------------------------------------------
		auto DeckEnd = [&Plan](FName Name, float FromTip)
		{
			const FDeck* Deck = Plan.FindDeck(Name);
			return Deck->At(Deck->Length() - FromTip, 0.f);
		};
		const int32 Landing = AddNode(Polar(0.f, 5500.f), TEXT("Landing"));
		AddEdge(Ring(0), Landing);
		AddEdge(Landing, AddNode(DeckEnd(TEXT("GrandPier"), 450.f), TEXT("GrandPier")));
		AddEdge(Ring(-40), AddNode(Polar(-40.f, 5700.f), TEXT("Beacon")));
		AddEdge(Ring(-52), AddNode(Polar(-52.f, 4500.f), TEXT("Pell")), PathHalfWidth);
		AddEdge(Ring(-60), AddNode(DeckEnd(TEXT("OverlookEast"), 250.f), TEXT("OverlookEast")));
		AddEdge(Ring(-80), AddNode(DeckEnd(TEXT("EastPier"), 500.f), TEXT("EastPier")));
		AddEdge(Ring(-98), AddNode(Polar(-98.f, 4680.f), TEXT("Works")), PathHalfWidth);
		AddEdge(Ring(-120), AddNode(Polar(-120.f, 5500.f), TEXT("VatYard")));
		AddEdge(Ring(-150), AddNode(DeckEnd(TEXT("OverlookNorth"), 250.f), TEXT("OverlookNorth")));
		AddEdge(Ring(21), AddNode(Polar(21.f, 5450.f), TEXT("TavernYard")));
		AddEdge(Ring(40), AddNode(DeckEnd(TEXT("SouthPier"), 500.f), TEXT("SouthPier")));
		const int32 Shipyard = AddNode(Polar(60.f, 5600.f), TEXT("Shipyard"));
		AddEdge(Ring(60), Shipyard);
		AddEdge(Shipyard, AddNode(DeckEnd(TEXT("Slipway"), 600.f), TEXT("Slipway")));
		AddEdge(Ring(92), AddNode(DeckEnd(TEXT("WestPier"), 500.f), TEXT("WestPier")));
		AddEdge(Ring(120), AddNode(Polar(120.f, 5600.f), TEXT("Warehouses")));
		AddEdge(Ring(180), AddNode(Polar(180.f, 4580.f), TEXT("Shrine")), PathHalfWidth);
		AddEdge(Ring(-18), AddNode(Polar(-18.f, 4580.f), TEXT("Harbour")), PathHalfWidth);

		// The crag stair: from a lane off the ring up to the Crag Ledge.
		Plan.StairFoot = Polar(148.f, 5300.f);
		Plan.StairHead = Polar(159.f, 5450.f);
		Plan.LedgeCenter = Plan.StairHead + (Plan.StairHead - Plan.StairFoot).GetSafeNormal() * (Plan.LedgeHalfSize - 20.f);
		const int32 StairFoot = AddNode(Plan.StairFoot, TEXT("StairFoot"));
		const int32 StairHead = AddNode(Plan.StairHead, TEXT("StairHead"));
		AddEdge(Ring(148), StairFoot);
		AddEdge(StairFoot, StairHead, PathHalfWidth);
		AddEdge(StairHead, AddNode(Plan.LedgeCenter, TEXT("Ledge")), PathHalfWidth);

		// --- Open ground and round landmarks -------------------------------------------------------
		Plan.Yards = {
			{ TEXT("Square"), FVector2D::ZeroVector, SquareRadius },
			{ TEXT("Landing"), Polar(0.f, 5500.f), 1100.f },
			{ TEXT("TavernYard"), Polar(21.f, 5450.f), 620.f },
			{ TEXT("Shipyard"), Polar(60.f, 5600.f), 900.f },
			{ TEXT("VatYard"), Polar(-120.f, 5500.f), 750.f },
			{ TEXT("Warehouses"), Polar(120.f, 5600.f), 600.f },
		};
		Plan.Rounds = {
			{ TEXT("Monument"), FVector2D::ZeroVector, MonumentRadius, 1000.f },
			{ TEXT("Lighthouse"), Polar(-40.f, 6450.f), 450.f, 3700.f },
			{ TEXT("Shrine"), Polar(180.f, 5100.f), 450.f, 900.f },
		};
		// The Aether Works' copper stills round the far side of the vat yard.
		if (const FYard* Vats = Plan.FindYard(TEXT("VatYard")))
		{
			for (float Offset : { -62.f, -22.f, 22.f, 62.f })
			{
				Plan.Rounds.Add({ TEXT("Vat"), Vats->Center + Polar(AngleOf(Vats->Center) + Offset, Vats->Radius + 200.f), 200.f, 500.f });
			}
		}

		// --- Landmarks ----------------------------------------------------------------------------
		// Round the square they face its centre; beyond the ring, the ring street (sheds face their yard).
		auto AddLandmark = [&Plan](EStyle Style, const FVector2D& Center, float LocalYaw, float Width, float Depth, int32 Storeys)
		{
			FBuilding& Building = Plan.Buildings.AddDefaulted_GetRef();
			Building.Location = ToWorld(Center);
			Building.Yaw = ToWorldYaw(LocalYaw);
			Building.Width = Width;
			Building.Depth = Depth;
			Building.Storeys = Storeys;
			Building.Style = Style;
			Building.bRidgeAlongStreet = true;
			Building.Seed = 7700 + Plan.Buildings.Num() * 37;
		};
		auto Facing = [](float Angle) { return Angle + 90.f; };
		AddLandmark(EStyle::WindHall, Polar(-150.f, 2950.f), Facing(-150.f), 1800.f, 1100.f, 1);
		AddLandmark(EStyle::Admiralty, Polar(150.f, 2950.f), Facing(150.f), 1700.f, 1050.f, 1);
		AddLandmark(EStyle::GullTavern, Polar(30.f, 2950.f), Facing(30.f), 1500.f, 1000.f, 3);
		AddLandmark(EStyle::CustomsHouse, Polar(-30.f, 2950.f), Facing(-30.f), 1500.f, 1000.f, 1);
		AddLandmark(EStyle::Chandlery, Polar(-90.f, 2950.f), Facing(-90.f), 1400.f, 950.f, 2);
		AddLandmark(EStyle::Observatory, Polar(90.f, 2950.f), Facing(90.f), 1300.f, 950.f, 1);
		AddLandmark(EStyle::AetherWorks, Polar(-98.f, 5250.f), Facing(-98.f), 1900.f, 1000.f, 1);
		AddLandmark(EStyle::Office, Polar(-18.f, 5000.f), Facing(-18.f), 850.f, 700.f, 2);
		AddLandmark(EStyle::Office, Polar(-52.f, 4900.f), Facing(-52.f), 700.f, 650.f, 1);
		AddLandmark(EStyle::Warehouse, Polar(109.f, 5650.f), 109.f, 1300.f, 750.f, 1);
		AddLandmark(EStyle::Warehouse, Polar(131.f, 5650.f), 131.f - 180.f, 1300.f, 750.f, 1);
		Plan.LandmarkCount = Plan.Buildings.Num();

		// --- Houses: wherever a street front leaves room, facing it --------------------------------
		TArray<FRect> Taken;
		for (const FBuilding& Building : Plan.Buildings)
		{
			Taken.Add(BuildingRect(Building));
		}
		auto HouseFits = [&Plan, &Taken](const FRect& Rect)
		{
			for (const FVector2D& Corner : Corners(Rect))
			{
				const float Angle = AngleOf(Corner);
				if (Corner.Size() > GaleportEdgeRadius(Angle) - 150.f || GetGreyspireHeight(ToWorld2D(Corner)) > GaleportHeight + 25.f)
				{
					return false;
				}
			}
			for (const FPlan::FEdge& Edge : Plan.Edges)
			{
				if (RectSegmentDistance(Rect, Plan.Nodes[Edge.A], Plan.Nodes[Edge.B]) < Edge.HalfWidth + 40.f)
				{
					return false;
				}
			}
			for (const FRect& Other : Taken)
			{
				if (RectsOverlap(Rect, Other, 50.f))
				{
					return false;
				}
			}
			for (const FYard& Yard : Plan.Yards)
			{
				if (RectCircleDistance(Rect, Yard.Center, Yard.Radius) < 60.f)
				{
					return false;
				}
			}
			for (const FRound& Round : Plan.Rounds)
			{
				if (RectCircleDistance(Rect, Round.Center, Round.Radius) < 60.f)
				{
					return false;
				}
			}
			for (const FDeck& Deck : Plan.Decks)
			{
				if (RectsOverlap(Rect, DeckRect(Deck), 80.f))
				{
					return false;
				}
			}
			return RectSegmentDistance(Rect, Plan.StairFoot, Plan.StairHead) > Plan.StairHalfWidth + 90.f
				&& RectCircleDistance(Rect, Plan.LedgeCenter, Plan.LedgeHalfSize * 1.5f) > 40.f;
		};
		auto NearestStreet = [&Plan](const FVector2D& Point, FVector2D& OutClosest)
		{
			float Best = TNumericLimits<float>::Max();
			for (const FPlan::FEdge& Edge : Plan.Edges)
			{
				const FVector2D A = Plan.Nodes[Edge.A], B = Plan.Nodes[Edge.B];
				const FVector2D AB = B - A;
				const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / FMath::Max(AB.SizeSquared(), 1.0), 0.0, 1.0);
				const FVector2D Closest = A + AB * T;
				const float Distance = static_cast<float>(FVector2D::Distance(Point, Closest)) - Edge.HalfWidth;
				if (Distance < Best)
				{
					Best = Distance;
					OutClosest = Closest;
				}
			}
			return Best;
		};

		FRandomStream Random(4242);
		struct FCandidate
		{
			float Distance;
			FVector2D Point;
			FVector2D Street;
		};
		TArray<FCandidate> Candidates;
		const float Step = 170.f;
		for (int32 IX = -46; IX <= 46; ++IX)
		{
			for (int32 IY = -46; IY <= 46; ++IY)
			{
				const FVector2D Point(IX * Step + Random.FRandRange(-60.f, 60.f), IY * Step + Random.FRandRange(-60.f, 60.f));
				const float Radius = static_cast<float>(Point.Size());
				if (Radius < RingRadius || Radius > GaleportPlateauRadius * 1.04f)
				{
					continue;
				}
				FVector2D Street;
				const float Distance = NearestStreet(Point, Street);
				Candidates.Add({ Distance, Point, Street });
			}
		}
		Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.Distance < B.Distance; });
		for (const FCandidate& Candidate : Candidates)
		{
			for (int32 Attempt = 0; Attempt < 3; ++Attempt)
			{
				const float Shrink = 1.f - 0.12f * Attempt;
				const float Width = Random.FRandRange(500.f, 820.f) * Shrink;
				const float Depth = Random.FRandRange(600.f, 900.f) * Shrink;
				const FVector2D ToStreet = Candidate.Street - Candidate.Point;
				if (ToStreet.SizeSquared() < 100.f)
				{
					break; // on the street itself
				}
				const float Yaw = AngleOf(ToStreet) - 90.f;
				FVector2D Center = Candidate.Point;
				if (Candidate.Distance < 1150.f)
				{
					// Front rows stand at the street's edge.
					Center = Candidate.Street - ToStreet.GetSafeNormal() * (StreetHalfWidth + 55.f + Depth * 0.5f);
				}
				const FRect Rect{ Center, Yaw, Width * 0.5f, Depth * 0.5f };
				if (!HouseFits(Rect))
				{
					continue;
				}
				Taken.Add(Rect);
				FBuilding& House = Plan.Buildings.AddDefaulted_GetRef();
				House.Location = ToWorld(Center);
				House.Yaw = ToWorldYaw(Yaw);
				House.Width = Width;
				House.Depth = Depth;
				const float Roll = Random.FRand();
				House.Storeys = Roll < 0.25f ? 2 : (Roll < 0.75f ? 3 : 4);
				House.Style = EStyle::Harbor;
				House.bRidgeAlongStreet = Random.FRand() < 0.6f;
				House.Seed = 8800 + Plan.Buildings.Num() * 53;
				break;
			}
		}

		// --- Where people stand, and the points of interest ------------------------------------------
		auto Spot = [&Plan](FName Name, const FVector2D& Local, float LocalYaw, float Height = 0.f)
		{
			Plan.NpcSpots.Add(Name, FTransform(FRotator(0.f, ToWorldYaw(LocalYaw), 0.f), ToWorld(Local, Height + 100.f)));
		};
		auto FacingCentre = [](const FVector2D& Local) { return AngleOf(-Local); };
		auto SpotFacingCentre = [&](FName Name, const FVector2D& Local) { Spot(Name, Local, FacingCentre(Local)); };
		const FDeck& Grand = *Plan.FindDeck(TEXT("GrandPier"));
		SpotFacingCentre(TEXT("npc_galeport_mayor"), Polar(-150.f, 2150.f));
		SpotFacingCentre(TEXT("npc_galeport_commodore"), Polar(150.f, 2200.f));
		SpotFacingCentre(TEXT("npc_galeport_chandler"), Polar(-90.f, 2250.f));
		SpotFacingCentre(TEXT("npc_galeport_innkeeper"), Polar(30.f, 2250.f));
		SpotFacingCentre(TEXT("npc_galeport_tollwarden"), Polar(-30.f, 2250.f));
		SpotFacingCentre(TEXT("npc_galeport_cartographer"), Polar(90.f, 2300.f));
		SpotFacingCentre(TEXT("npc_galeport_alchemist"), Polar(-98.f, 4560.f));
		SpotFacingCentre(TEXT("npc_galeport_harbormaster"), Polar(-9.f, 5650.f));
		SpotFacingCentre(TEXT("npc_galeport_lamplighter"), Polar(-52.f, 4450.f));
		SpotFacingCentre(TEXT("npc_galeport_shipwright"), Polar(54.f, 4950.f));
		// The shipbroker across the shipyard's lane from Kael: she builds them, he sells them.
		SpotFacingCentre(TEXT("npc_galeport_shipbroker"), Polar(66.f, 4950.f));
		SpotFacingCentre(TEXT("npc_galeport_beacon"), Polar(-40.f, 5880.f));
		SpotFacingCentre(TEXT("npc_galeport_shrine"), Polar(180.f, 4580.f));
		Spot(TEXT("npc_ferry_galeport"), Grand.At(Grand.Length() - 420.f, 260.f), 180.f);

		auto Place = [&Plan](FName Name, const FVector2D& Local, float Height = 0.f)
		{
			Plan.Places.Add(Name, ToWorld(Local, Height + 100.f));
		};
		auto PlaceAtSpot = [&Plan](FName Name, FName SpotName)
		{
			Plan.Places.Add(Name, Plan.NpcSpots.FindChecked(SpotName).GetLocation());
		};
		Place(TEXT("POI_Galeport"), Polar(0.f, 1150.f));
		Place(TEXT("POI_GaleportFerry"), Grand.At(Grand.Length() - 650.f, 0.f));
		PlaceAtSpot(TEXT("POI_GaleportMayor"), TEXT("npc_galeport_mayor"));
		PlaceAtSpot(TEXT("POI_GaleportGuild"), TEXT("npc_galeport_commodore"));
		PlaceAtSpot(TEXT("POI_GaleportShop"), TEXT("npc_galeport_chandler"));
		PlaceAtSpot(TEXT("POI_GaleportTavern"), TEXT("npc_galeport_innkeeper"));
		PlaceAtSpot(TEXT("POI_GaleportCustoms"), TEXT("npc_galeport_tollwarden"));
		PlaceAtSpot(TEXT("POI_GaleportCartographer"), TEXT("npc_galeport_cartographer"));
		PlaceAtSpot(TEXT("POI_GaleportWorks"), TEXT("npc_galeport_alchemist"));
		PlaceAtSpot(TEXT("POI_GaleportHarbor"), TEXT("npc_galeport_harbormaster"));
		PlaceAtSpot(TEXT("POI_GaleportLamplighter"), TEXT("npc_galeport_lamplighter"));
		PlaceAtSpot(TEXT("POI_GaleportShipyard"), TEXT("npc_galeport_shipwright"));
		PlaceAtSpot(TEXT("POI_GaleportBeacon"), TEXT("npc_galeport_beacon"));
		PlaceAtSpot(TEXT("POI_GaleportShrine"), TEXT("npc_galeport_shrine"));
		Place(TEXT("POI_GaleportTavernYard"), Polar(21.f, 5450.f));
		Place(TEXT("POI_GaleportVatYard"), Polar(-120.f, 5500.f));
		Place(TEXT("POI_GaleportWarehouses"), Polar(120.f, 5600.f));
		Place(TEXT("POI_GaleportCrag"), Plan.LedgeCenter, LedgeHeight);
		Place(TEXT("POI_OverlookNorth"), DeckEnd(TEXT("OverlookNorth"), 250.f));
		Place(TEXT("POI_OverlookEast"), DeckEnd(TEXT("OverlookEast"), 250.f));
		Place(TEXT("POI_GaleportEastPier"), Plan.FindDeck(TEXT("EastPier"))->At(1150.f, 0.f));
		Place(TEXT("POI_GaleportSouthPier"), Plan.FindDeck(TEXT("SouthPier"))->At(1050.f, 0.f));
		Place(TEXT("POI_GaleportWestPier"), Plan.FindDeck(TEXT("WestPier"))->At(1150.f, 0.f));
		Place(TEXT("POI_GaleportSlipway"), DeckEnd(TEXT("Slipway"), 600.f));
		return Plan;
	}
}

const FDeck* FPlan::FindDeck(FName Name) const
{
	return Decks.FindByPredicate([Name](const FDeck& Deck) { return Deck.Name == Name; });
}

const FYard* FPlan::FindYard(FName Name) const
{
	return Yards.FindByPredicate([Name](const FYard& Yard) { return Yard.Name == Name; });
}

const FRound* FPlan::FindRound(FName Name) const
{
	return Rounds.FindByPredicate([Name](const FRound& Round) { return Round.Name == Name; });
}

const FPlan& GetPlan()
{
	static const FPlan Plan = BuildPlan();
	return Plan;
}

FTransform GetDeckFrame(const FDeck& Deck)
{
	return FTransform(FRotator(0.f, ToWorldYaw(Deck.Angle), 0.f), ToWorld(Polar(Deck.Angle, Deck.RootRadius)));
}

FTransform PlaceInBerth(const FBerth& Berth, const FBox& ShipBounds)
{
	const float SizeX = static_cast<float>(ShipBounds.Max.X - ShipBounds.Min.X);
	const float SizeY = static_cast<float>(ShipBounds.Max.Y - ShipBounds.Min.Y);
	if (!ShipBounds.IsValid || SizeX <= 0.f || SizeY <= 0.f)
	{
		return FTransform(FVector((Berth.AlongStart + Berth.AlongEnd) * 0.5f, Berth.Side * (Berth.LateralNear + Berth.LateralFar) * 0.5f, Berth.DeckHeight));
	}
	const float Scale = FMath::Min3(1.f, (Berth.AlongEnd - Berth.AlongStart) / SizeX, (Berth.LateralFar - Berth.LateralNear) / SizeY);
	const float BowX = FMath::Clamp(Berth.BowAlong, Berth.AlongStart + SizeX * Scale, Berth.AlongEnd);
	const float X = BowX - static_cast<float>(ShipBounds.Max.X) * Scale;
	const float Y = Berth.Side > 0.f ? Berth.LateralNear - static_cast<float>(ShipBounds.Min.Y) * Scale : -Berth.LateralNear - static_cast<float>(ShipBounds.Max.Y) * Scale;
	return FTransform(FQuat::Identity, FVector(X, Y, Berth.DeckHeight), FVector(Scale));
}

bool IsRimOpening(const FVector2D& Local, float Margin)
{
	for (const FDeck& Deck : GetPlan().Decks)
	{
		const FVector2D Root = Polar(Deck.Angle, Deck.RootRadius);
		const FVector2D Along = Polar(Deck.Angle, 1.f);
		const FVector2D Across = Polar(Deck.Angle + 90.f, 1.f);
		const float AlongDistance = static_cast<float>(FVector2D::DotProduct(Local - Root, Along));
		const float Lateral = static_cast<float>(FVector2D::DotProduct(Local - Root, Across));
		if (AlongDistance > -200.f && AlongDistance < Deck.Length() + 200.f && FMath::Abs(Lateral) < Deck.HalfWidth + Margin)
		{
			return true;
		}
	}
	return false;
}

float FloorHeightAt(const FVector2D& Local)
{
	const FPlan& Plan = GetPlan();
	const FVector2D Run = Plan.StairHead - Plan.StairFoot;
	const float Length = static_cast<float>(Run.Size());
	const FVector2D Along = Run / FMath::Max(Length, 1.f);
	const FVector2D Across(-Along.Y, Along.X);
	const FVector2D FromFoot = Local - Plan.StairFoot;
	const float T = static_cast<float>(FVector2D::DotProduct(FromFoot, Along));
	const float Side = static_cast<float>(FVector2D::DotProduct(FromFoot, Across));
	if (FMath::Abs(Side) <= Plan.StairHalfWidth && T >= 0.f && T <= Length)
	{
		return LedgeHeight * T / FMath::Max(Length, 1.f);
	}
	const FVector2D FromLedge = (Local - Plan.LedgeCenter);
	if (FMath::Abs(FVector2D::DotProduct(FromLedge, Along)) <= Plan.LedgeHalfSize && FMath::Abs(FVector2D::DotProduct(FromLedge, Across)) <= Plan.LedgeHalfSize)
	{
		return LedgeHeight;
	}
	return 0.f;
}

namespace
{
	const TArray<FRect>& GetBuildingRects()
	{
		static const TArray<FRect> Rects = []
		{
			TArray<FRect> Out;
			for (const FBuilding& Building : GetPlan().Buildings)
			{
				Out.Add(BuildingRect(Building));
			}
			return Out;
		}();
		return Rects;
	}

	/** On the summit inside the rim's balustrade, or on a deck, Margin clear of their edges. */
	bool IsWalkable(const FVector2D& Local, float Margin)
	{
		// The balustrade's wall is 60 cm thick, centred on the rim line.
		if (Local.Size() < GaleportEdgeRadius(AngleOf(Local)) - GaleportRimInset - 30.f - Margin)
		{
			return true;
		}
		for (const FDeck& Deck : GetPlan().Decks)
		{
			const FVector2D FromRoot = Local - Polar(Deck.Angle, Deck.RootRadius);
			const float Along = static_cast<float>(FVector2D::DotProduct(FromRoot, Polar(Deck.Angle, 1.f)));
			const float Lateral = static_cast<float>(FVector2D::DotProduct(FromRoot, Polar(Deck.Angle + 90.f, 1.f)));
			if (Along >= 0.f && Along <= Deck.Length() - 30.f - Margin && FMath::Abs(Lateral) <= Deck.HalfWidth - Margin)
			{
				return true;
			}
		}
		return false;
	}
}

bool IsClearLine(const FVector2D& A, const FVector2D& B, float Margin)
{
	const FPlan& Plan = GetPlan();
	const float Length = static_cast<float>(FVector2D::Distance(A, B));
	const int32 Samples = FMath::Max(1, FMath::CeilToInt(Length / 80.f));
	for (int32 Sample = 0; Sample <= Samples; ++Sample)
	{
		const FVector2D Point = FMath::Lerp(A, B, static_cast<float>(Sample) / Samples);
		if (!IsWalkable(Point, Margin) || FloorHeightAt(Point) > 0.f)
		{
			return false;
		}
	}
	for (const FRect& Rect : GetBuildingRects())
	{
		if (RectSegmentDistance(Rect, A, B) < Margin)
		{
			return false;
		}
	}
	for (const FRound& Round : Plan.Rounds)
	{
		if (DistanceToSegment(Round.Center, A, B) < Round.Radius + Margin)
		{
			return false;
		}
	}
	// The tavern yard's wall, crossed only at its gate (facing the city's centre).
	if (const FYard* Yard = Plan.FindYard(TEXT("TavernYard")))
	{
		const float Wall = Yard->Radius + 40.f;
		const bool bInsideA = FVector2D::Distance(A, Yard->Center) < Wall;
		const bool bInsideB = FVector2D::Distance(B, Yard->Center) < Wall;
		if (bInsideA != bInsideB)
		{
			// Where the segment crosses the wall's circle.
			const FVector2D Inner = bInsideA ? A : B;
			const FVector2D Outer = bInsideA ? B : A;
			float Lo = 0.f, Hi = 1.f;
			for (int32 Step = 0; Step < 20; ++Step)
			{
				const float Mid = (Lo + Hi) * 0.5f;
				(FVector2D::Distance(FMath::Lerp(Inner, Outer, Mid), Yard->Center) < Wall ? Lo : Hi) = Mid;
			}
			const FVector2D Crossing = FMath::Lerp(Inner, Outer, Lo) - Yard->Center;
			// The gate is 40 degrees wide; keep a body's width off its posts.
			if (FMath::Abs(FRotator::NormalizeAxis(AngleOf(Crossing) - AngleOf(-Yard->Center))) > 11.f)
			{
				return false;
			}
		}
	}
	return true;
}

void GetRoute(const FVector& From, const FVector& Goal, TArray<FVector>& OutRoute)
{
	const FPlan& Plan = GetPlan();
	const FVector2D Start = ToLocal(From);
	const FVector2D End = ToLocal(Goal);

	// Each end joins the street graph where it is nearest to a street.
	struct FAttach
	{
		int32 Edge = INDEX_NONE;
		FVector2D Point = FVector2D::ZeroVector;
	};
	auto Attach = [&Plan](const FVector2D& Point)
	{
		FAttach Best;
		float BestDistance = TNumericLimits<float>::Max();
		for (int32 Index = 0; Index < Plan.Edges.Num(); ++Index)
		{
			const FVector2D A = Plan.Nodes[Plan.Edges[Index].A], B = Plan.Nodes[Plan.Edges[Index].B];
			const FVector2D AB = B - A;
			const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / FMath::Max(AB.SizeSquared(), 1.0), 0.0, 1.0);
			const FVector2D Closest = A + AB * T;
			const float Distance = static_cast<float>(FVector2D::Distance(Point, Closest));
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Best.Edge = Index;
				Best.Point = Closest;
			}
		}
		return Best;
	};
	const FAttach First = Attach(Start);
	const FAttach Last = Attach(End);

	auto ToWaypoint = [](const FVector2D& Local) { return ToWorld(Local, FloorHeightAt(Local) + 100.f); };
	auto Push = [&OutRoute](const FVector& Point)
	{
		if (OutRoute.Num() == 0 || FVector::Dist2D(OutRoute.Last(), Point) > 30.f)
		{
			OutRoute.Add(Point);
		}
	};

	if (First.Edge == INDEX_NONE || Last.Edge == INDEX_NONE)
	{
		OutRoute.Add(Goal);
		return;
	}
	if (FVector2D::Distance(Start, First.Point) > 60.f)
	{
		Push(ToWaypoint(First.Point));
	}

	if (First.Edge != Last.Edge)
	{
		// Shortest way along the streets: the two attachment points join their edges' ends.
		const int32 NodeCount = Plan.Nodes.Num();
		const int32 Source = NodeCount;
		const int32 Target = NodeCount + 1;
		TArray<TArray<TPair<int32, float>>> Links;
		Links.SetNum(NodeCount + 2);
		for (const FPlan::FEdge& Edge : Plan.Edges)
		{
			const float Length = static_cast<float>(FVector2D::Distance(Plan.Nodes[Edge.A], Plan.Nodes[Edge.B]));
			Links[Edge.A].Add({ Edge.B, Length });
			Links[Edge.B].Add({ Edge.A, Length });
		}
		const FPlan::FEdge& FirstEdge = Plan.Edges[First.Edge];
		const FPlan::FEdge& LastEdge = Plan.Edges[Last.Edge];
		Links[Source].Add({ FirstEdge.A, static_cast<float>(FVector2D::Distance(First.Point, Plan.Nodes[FirstEdge.A])) });
		Links[Source].Add({ FirstEdge.B, static_cast<float>(FVector2D::Distance(First.Point, Plan.Nodes[FirstEdge.B])) });
		Links[LastEdge.A].Add({ Target, static_cast<float>(FVector2D::Distance(Last.Point, Plan.Nodes[LastEdge.A])) });
		Links[LastEdge.B].Add({ Target, static_cast<float>(FVector2D::Distance(Last.Point, Plan.Nodes[LastEdge.B])) });

		TArray<float> Cost;
		TArray<int32> Previous;
		TArray<bool> Done;
		Cost.Init(TNumericLimits<float>::Max(), NodeCount + 2);
		Previous.Init(INDEX_NONE, NodeCount + 2);
		Done.Init(false, NodeCount + 2);
		Cost[Source] = 0.f;
		for (int32 Round = 0; Round < NodeCount + 2; ++Round)
		{
			int32 Current = INDEX_NONE;
			for (int32 Index = 0; Index < NodeCount + 2; ++Index)
			{
				if (!Done[Index] && Cost[Index] < TNumericLimits<float>::Max() && (Current == INDEX_NONE || Cost[Index] < Cost[Current]))
				{
					Current = Index;
				}
			}
			if (Current == INDEX_NONE || Current == Target)
			{
				break;
			}
			Done[Current] = true;
			for (const TPair<int32, float>& Link : Links[Current])
			{
				if (Cost[Current] + Link.Value < Cost[Link.Key])
				{
					Cost[Link.Key] = Cost[Current] + Link.Value;
					Previous[Link.Key] = Current;
				}
			}
		}
		TArray<int32> Path;
		for (int32 Node = Previous[Target]; Node != INDEX_NONE && Node != Source; Node = Previous[Node])
		{
			Path.Insert(Node, 0);
		}
		for (int32 Node : Path)
		{
			Push(ToWaypoint(Plan.Nodes[Node]));
		}
	}
	if (FVector2D::Distance(End, Last.Point) > 60.f)
	{
		Push(ToWaypoint(Last.Point));
	}
	if (OutRoute.Num() > 0 && FVector::Dist2D(OutRoute.Last(), Goal) <= 30.f)
	{
		OutRoute.Last() = Goal;
	}
	else
	{
		OutRoute.Add(Goal);
	}

	// Straight on to the furthest waypoint in clear view (an agent replanning partway along a leg,
	// or across an open forecourt, never turns back for a street corner).
	for (int32 Index = OutRoute.Num() - 1; Index > 0; --Index)
	{
		if (IsClearLine(Start, ToLocal(OutRoute[Index])))
		{
			OutRoute.RemoveAt(0, Index);
			break;
		}
	}
}
}
