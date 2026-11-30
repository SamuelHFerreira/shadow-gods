#include "Art/ShadowGodsBerthComponent.h"
#include "Art/ShadowGodsAirshipComponent.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Items/ShadowGodsVessels.h"
#include "World/ShadowGodsGaleportLayout.h"
#include "World/ShadowGodsSliceArt.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "ShadowGods.h"

UShadowGodsBerthComponent::UShadowGodsBerthComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.5f;
}

void UShadowGodsBerthComponent::AddBerth(int32 BerthIndex, AActor* MooredShip)
{
	FSlot& Slot = Slots.AddDefaulted_GetRef();
	Slot.BerthIndex = BerthIndex;
	Slot.MooredShip = MooredShip;
	Visuals.Add(nullptr);
}

TArray<FName> UShadowGodsBerthComponent::GetShownVessels() const
{
	TArray<FName> Shown;
	for (const FSlot& Slot : Slots)
	{
		Shown.Add(Slot.Shown);
	}
	return Shown;
}

void UShadowGodsBerthComponent::BeginPlay()
{
	Super::BeginPlay();

#if !UE_BUILD_SHIPPING
	FString PreviewList;
	if (FParse::Value(FCommandLine::Get(), TEXT("SGBerthPreview="), PreviewList, false))
	{
		TArray<FString> IDs;
		PreviewList.ParseIntoArray(IDs, TEXT(","));
		for (const FString& ID : IDs)
		{
			Preview.Add(FName(*ID));
		}
	}
#endif
}

void UShadowGodsBerthComponent::SetPreview(const TArray<FName>& Vessels)
{
	Preview = Vessels;
}

TArray<FName> UShadowGodsBerthComponent::GetWantedVessels() const
{
	const int32 Count = ShadowGodsGaleport::GetPlan().Berths.Num();
	if (Preview.Num() > 0)
	{
		TArray<FName> Wanted = Preview;
		Wanted.SetNum(Count);
		return Wanted;
	}

	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(this);
	TArray<ShadowGodsVessels::FBerthClaim> Claims;
	if (GameState && Data)
	{
		for (const APlayerState* Base : GameState->PlayerArray)
		{
			const AShadowGodsPlayerState* Player = Cast<AShadowGodsPlayerState>(Base);
			if (const FShadowGodsVesselInfo* Flagship = Player ? ShadowGodsVessels::GetFlagship(Player->InventoryComponent, Data->GetItems()) : nullptr)
			{
				Claims.Add({ Player->GetPlayerId(), Flagship->ItemID });
			}
		}
	}
	return ShadowGodsVessels::AssignBerths(Claims, Count);
}

void UShadowGodsBerthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const TArray<FName> Wanted = GetWantedVessels();
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		const FName Vessel = Wanted.IsValidIndex(Slots[Index].BerthIndex) ? Wanted[Slots[Index].BerthIndex] : NAME_None;
		if (Vessel != Slots[Index].Shown)
		{
			Show(Index, Vessel);
		}
	}
}

void UShadowGodsBerthComponent::Show(int32 SlotIndex, FName VesselID)
{
	FSlot& Slot = Slots[SlotIndex];
	if (UPrimitiveComponent* Old = Visuals[SlotIndex])
	{
		// With her screws.
		TArray<USceneComponent*> Children;
		Old->GetChildrenComponents(true, Children);
		for (USceneComponent* Child : Children)
		{
			Child->DestroyComponent();
		}
		Old->DestroyComponent();
	}
	Visuals[SlotIndex] = nullptr;
	Slot.Shown = VesselID;

	using namespace ShadowGodsGaleport;
	const FPlan& Plan = GetPlan();
	const FShadowGodsVesselInfo* Vessel = VesselID.IsNone() ? nullptr : ShadowGodsVessels::Find(VesselID);
	const FBerth* Berth = Plan.Berths.IsValidIndex(Slot.BerthIndex) ? &Plan.Berths[Slot.BerthIndex] : nullptr;
	const FDeck* Deck = Berth ? Plan.FindDeck(Berth->Deck) : nullptr;
	if (Vessel && Deck)
	{
		FBox Bounds(ForceInit);
		if (UPrimitiveComponent* Visual = MakeVisual(*Vessel, Bounds))
		{
			Visual->SetWorldTransform(PlaceInBerth(*Berth, Bounds) * GetDeckFrame(*Deck));
			Visuals[SlotIndex] = Visual;
		}
	}
	if (AActor* Moored = Slot.MooredShip.Get())
	{
		Moored->SetActorHiddenInGame(Visuals[SlotIndex] != nullptr);
	}
}

UPrimitiveComponent* UShadowGodsBerthComponent::MakeVisual(const FShadowGodsVesselInfo& Vessel, FBox& OutBounds)
{
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(this);
	AActor* Owner = GetOwner();
	if (!Art || !Art->IsAvailable() || !Owner)
	{
		return nullptr;
	}

	// The class's kit mesh (bow along +X, deck edge amidships at the origin) and her idling screws,
	// when the plugin has it; tagged with her item ID for the art review.
	if (UStaticMesh* Kit = Art->GetStaticMesh(ShadowGodsVessels::GetKitMeshPath(Vessel)))
	{
		OutBounds = Kit->GetBoundingBox();
		return UShadowGodsAirshipComponent::Create(*Owner, *Kit, Owner->GetActorTransform(), UShadowGodsAirshipComponent::MooredRevolutionsPerSecond, true, Vessel.ItemID);
	}

	// Until then, the harbour's ship design her class maps to, at her size.
	FShadowGodsMeshBuilder Builder(4300);
	FShadowGodsSliceArt::AddVesselFallback(Builder, Vessel);
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Owner);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetupAttachment(Owner->GetRootComponent());
	Mesh->RegisterComponent();
	Builder.Commit(Mesh, [Art](FName Surface) { return Art->ResolveBuilderSurface(Surface); });
	OutBounds = Builder.GetBounds();
	UE_LOG(LogShadowGods, Log, TEXT("Berths: no kit mesh for %s yet; drawing the %s design at %.1f m."), *Vessel.ItemID.ToString(), Vessel.FallbackDesign ? Vessel.FallbackDesign : TEXT("Ferry"), Vessel.LengthMeters);
	return Mesh;
}
