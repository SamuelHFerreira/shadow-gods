#include "World/ShadowGodsSitePlan.h"

int32 FShadowGodsSitePlan::AddNode(const FVector& Location, FName Name)
{
	const int32 Index = Nodes.Add(Location);
	if (!Name.IsNone())
	{
		NamedNodes.Add(Name, Index);
	}
	return Index;
}

void FShadowGodsSitePlan::AddEdge(int32 A, int32 B, float HalfWidth)
{
	check(Nodes.IsValidIndex(A) && Nodes.IsValidIndex(B));
	Edges.Add({ A, B, HalfWidth });
}

void FShadowGodsSitePlan::AddArea(const FVector& Center, const FVector2D& HalfSize, float Yaw)
{
	Areas.Add({ Center, HalfSize, Yaw });
}

void FShadowGodsSitePlan::AddBoxBlocker(const FVector2D& Center, const FVector2D& HalfSize, float Yaw, float MinZ, float MaxZ)
{
	Blockers.Add({ Center, HalfSize, Yaw, MinZ, MaxZ });
}

void FShadowGodsSitePlan::AddRoundBlocker(const FVector2D& Center, float Radius, float MinZ, float MaxZ)
{
	Blockers.Add({ Center, FVector2D(Radius, 0.f), 0.f, MinZ, MaxZ });
}

bool FShadowGodsSitePlan::IsOnFloor(const FVector& Point) const
{
	const FVector2D Flat(Point);
	for (const FEdge& Edge : Edges)
	{
		const FVector& A = Nodes[Edge.A];
		const FVector& B = Nodes[Edge.B];
		const FVector2D Along = FVector2D(B) - FVector2D(A);
		const double LengthSquared = Along.SizeSquared();
		const double T = LengthSquared > 1.0 ? FMath::Clamp(FVector2D::DotProduct(Flat - FVector2D(A), Along) / LengthSquared, 0.0, 1.0) : 0.0;
		const FVector OnLine = FMath::Lerp(A, B, T);
		if (FVector2D::DistSquared(Flat, FVector2D(OnLine)) <= FMath::Square(Edge.HalfWidth) && FMath::Abs(Point.Z - OnLine.Z) <= HeightTolerance)
		{
			return true;
		}
	}
	for (const FArea& Area : Areas)
	{
		const FVector2D Local = (Flat - FVector2D(Area.Center)).GetRotated(-Area.Yaw);
		if (FMath::Abs(Local.X) <= Area.HalfSize.X && FMath::Abs(Local.Y) <= Area.HalfSize.Y && FMath::Abs(Point.Z - Area.Center.Z) <= HeightTolerance)
		{
			return true;
		}
	}
	return false;
}

bool FShadowGodsSitePlan::IsBlocked(const FVector& Point) const
{
	const FVector2D Flat(Point);
	for (const FBlocker& Blocker : Blockers)
	{
		if (Point.Z < Blocker.MinZ || Point.Z > Blocker.MaxZ)
		{
			continue;
		}
		if (Blocker.HalfSize.Y <= 0.f)
		{
			if (FVector2D::DistSquared(Flat, Blocker.Center) < FMath::Square(Blocker.HalfSize.X + BodyMargin))
			{
				return true;
			}
			continue;
		}
		const FVector2D Local = (Flat - Blocker.Center).GetRotated(-Blocker.Yaw);
		if (FMath::Abs(Local.X) < Blocker.HalfSize.X + BodyMargin && FMath::Abs(Local.Y) < Blocker.HalfSize.Y + BodyMargin)
		{
			return true;
		}
	}
	return false;
}

bool FShadowGodsSitePlan::IsWalkable(const FVector& Point) const
{
	return IsOnFloor(Point) && !IsBlocked(Point);
}

bool FShadowGodsSitePlan::IsClearLine(const FVector& From, const FVector& To) const
{
	// The ends themselves may stand a little off the plan (an NPC by a wall, an agent pushed aside):
	// only the line between them has to be clear.
	const double Length = FVector::Dist(From, To);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(Length / SampleStep));
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const double Along = Length * Step / Steps;
		if (Along < EndSlack || Along > Length - EndSlack)
		{
			continue;
		}
		if (!IsWalkable(FMath::Lerp(From, To, Along / Length)))
		{
			return false;
		}
	}
	return true;
}

void FShadowGodsSitePlan::GetRoute(const FVector& From, const FVector& Goal, TArray<FVector>& OutRoute) const
{
	OutRoute.Reset();
	if (IsClearLine(From, Goal) || Nodes.Num() == 0)
	{
		OutRoute.Add(Goal);
		return;
	}

	// Where the agent can join the graph, and where it can leave it for the goal: every node in clear
	// sight (or, failing that, the nearest one).
	auto Ends = [this](const FVector& Point, TArray<TPair<int32, double>>& Out)
	{
		int32 Nearest = INDEX_NONE;
		double NearestDistance = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Nodes.Num(); ++Index)
		{
			const double Distance = FVector::Dist(Point, Nodes[Index]);
			if (Distance < NearestDistance)
			{
				NearestDistance = Distance;
				Nearest = Index;
			}
			if (IsClearLine(Point, Nodes[Index]))
			{
				Out.Add({ Index, Distance });
			}
		}
		if (Out.Num() == 0 && Nearest != INDEX_NONE)
		{
			Out.Add({ Nearest, NearestDistance });
		}
	};
	TArray<TPair<int32, double>> Starts, Exits;
	Ends(From, Starts);
	Ends(Goal, Exits);

	// Dijkstra over the edges from every start at once (the graphs are small: a plain scan will do).
	const int32 Count = Nodes.Num();
	TArray<double> Cost;
	Cost.Init(TNumericLimits<double>::Max(), Count);
	TArray<int32> Previous;
	Previous.Init(INDEX_NONE, Count);
	TArray<bool> Done;
	Done.Init(false, Count);
	for (const TPair<int32, double>& Start : Starts)
	{
		Cost[Start.Key] = FMath::Min(Cost[Start.Key], Start.Value);
	}
	TArray<TArray<TPair<int32, double>>> Links;
	Links.SetNum(Count);
	for (const FEdge& Edge : Edges)
	{
		const double Length = FVector::Dist(Nodes[Edge.A], Nodes[Edge.B]);
		Links[Edge.A].Add({ Edge.B, Length });
		Links[Edge.B].Add({ Edge.A, Length });
	}
	for (int32 Round = 0; Round < Count; ++Round)
	{
		int32 Best = INDEX_NONE;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (!Done[Index] && Cost[Index] < TNumericLimits<double>::Max() && (Best == INDEX_NONE || Cost[Index] < Cost[Best]))
			{
				Best = Index;
			}
		}
		if (Best == INDEX_NONE)
		{
			break;
		}
		Done[Best] = true;
		for (const TPair<int32, double>& Link : Links[Best])
		{
			if (Cost[Best] + Link.Value < Cost[Link.Key])
			{
				Cost[Link.Key] = Cost[Best] + Link.Value;
				Previous[Link.Key] = Best;
			}
		}
	}
	int32 Exit = INDEX_NONE;
	double ExitCost = TNumericLimits<double>::Max();
	for (const TPair<int32, double>& Candidate : Exits)
	{
		if (Cost[Candidate.Key] < TNumericLimits<double>::Max() && Cost[Candidate.Key] + Candidate.Value < ExitCost)
		{
			ExitCost = Cost[Candidate.Key] + Candidate.Value;
			Exit = Candidate.Key;
		}
	}
	TArray<FVector> Way;
	for (int32 Node = Exit; Node != INDEX_NONE; Node = Previous[Node])
	{
		Way.Insert(Nodes[Node], 0);
	}
	Way.Add(Goal);

	// Pulled taut: from where the agent stands, on to the farthest waypoint in clear sight. An agent
	// replanning on the way so never turns back for a waypoint it has passed.
	FVector Current = From;
	int32 Next = 0;
	while (Next < Way.Num())
	{
		int32 Farthest = Next;
		for (int32 Index = Way.Num() - 1; Index > Next; --Index)
		{
			if (IsClearLine(Current, Way[Index]))
			{
				Farthest = Index;
				break;
			}
		}
		OutRoute.Add(Way[Farthest]);
		Current = Way[Farthest];
		Next = Farthest + 1;
	}
}
