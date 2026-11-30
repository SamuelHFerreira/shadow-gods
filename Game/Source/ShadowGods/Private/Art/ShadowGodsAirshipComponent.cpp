#include "Art/ShadowGodsAirshipComponent.h"
#include "Art/ShadowGodsArtSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "ShadowGods.h"

namespace ShadowGodsAirshipKit
{
	/** Beyond this the screws are a few pixels across (a 3 m screw is about 10 px at 1080p): they stop turning. */
	constexpr float SpinDistance = 20000.f;
}

UShadowGodsAirshipComponent::UShadowGodsAirshipComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SetCanEverAffectNavigation(false);
	SetGenerateOverlapEvents(false);
}

FString UShadowGodsAirshipComponent::GetKitPath(const FString& Kit)
{
	return FString::Printf(TEXT("%s/Meshes/Airships/SM_Airship_%s.SM_Airship_%s"), UShadowGodsArtSubsystem::MountRoot, *Kit, *Kit);
}

FString UShadowGodsAirshipComponent::GetClassName(const UStaticMesh& Hull)
{
	FString Name = Hull.GetName();
	Name.RemoveFromStart(TEXT("SM_Airship_"));
	FString Class;
	return Name.Split(TEXT("_"), &Class, nullptr) ? Class : Name;
}

FString UShadowGodsAirshipComponent::GetRotorPath(const FString& Class, const FString& Socket)
{
	// SGDE numbers a class's distinct screws by size, smallest first (blueprint/airships.json); only
	// two classes carry two sizes: the Kittiwake's stern screw is smaller than her sponson screws,
	// the Skua's bow-quarter screws (prop_?1) smaller than her aft ones (prop_?0).
	int32 Index = 0;
	if (Class == TEXT("Kittiwake"))
	{
		Index = Socket.StartsWith(TEXT("prop_C")) ? 0 : 1;
	}
	else if (Class == TEXT("Skua"))
	{
		Index = Socket.EndsWith(TEXT("0")) ? 1 : 0;
	}
	return GetKitPath(FString::Printf(TEXT("%s_Screw%d"), *Class, Index));
}

float UShadowGodsAirshipComponent::GetRotorDirection(const FString& Socket)
{
	// The manifest's spin: starboard and centreline screws +1, port screws -1 (mirrored, see AddRotors).
	return Socket.StartsWith(TEXT("prop_L")) ? -1.f : 1.f;
}

UShadowGodsAirshipComponent* UShadowGodsAirshipComponent::Create(AActor& Owner, const FString& Kit, const FTransform& Transform, float InRevolutionsPerSecond, bool bMovable, FName Tag)
{
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(&Owner);
	UStaticMesh* Hull = Art ? Art->GetStaticMesh(GetKitPath(Kit)) : nullptr;
	return Hull ? Create(Owner, *Hull, Transform, InRevolutionsPerSecond, bMovable, Tag) : nullptr;
}

UShadowGodsAirshipComponent* UShadowGodsAirshipComponent::Create(AActor& Owner, UStaticMesh& Hull, const FTransform& Transform, float InRevolutionsPerSecond, bool bMovable, FName Tag)
{
	UShadowGodsAirshipComponent* Ship = NewObject<UShadowGodsAirshipComponent>(&Owner);
	Ship->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	Ship->SetStaticMesh(&Hull);
	Ship->RevolutionsPerSecond = InRevolutionsPerSecond;
	if (!Tag.IsNone())
	{
		Ship->ComponentTags.Add(Tag);
	}
	if (USceneComponent* Root = Owner.GetRootComponent())
	{
		Ship->SetupAttachment(Root);
	}
	else
	{
		Owner.SetRootComponent(Ship);
	}
	Ship->SetWorldTransform(Transform);
	Ship->RegisterComponent();
	Ship->AddRotors();
	return Ship;
}

void UShadowGodsAirshipComponent::AddRotors()
{
	UShadowGodsArtSubsystem* Art = UShadowGodsArtSubsystem::Get(this);
	const UStaticMesh* Hull = GetStaticMesh();
	if (!Art || !Hull)
	{
		return;
	}
	const FString Class = GetClassName(*Hull);
	for (const UStaticMeshSocket* Socket : Hull->Sockets)
	{
		const FString Name = Socket ? Socket->SocketName.ToString() : FString();
		if (!Socket || (Socket->Tag != TEXT("screw") && !Name.StartsWith(TEXT("prop_"))))
		{
			continue;
		}
		UStaticMesh* RotorMesh = Art->GetStaticMesh(GetRotorPath(Class, Name));
		if (!RotorMesh)
		{
			RotorMesh = Art->GetStaticMesh(GetKitPath(Class + TEXT("_Screw0")));
		}
		if (!RotorMesh)
		{
			UE_LOG(LogShadowGods, Warning, TEXT("Airships: no rotor mesh for %s's %s."), *Hull->GetName(), *Name);
			continue;
		}
		UStaticMeshComponent* Rotor = NewObject<UStaticMeshComponent>(GetOwner());
		Rotor->SetMobility(EComponentMobility::Movable);
		Rotor->SetStaticMesh(RotorMesh);
		Rotor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Rotor->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Rotor->SetCanEverAffectNavigation(false);
		Rotor->SetGenerateOverlapEvents(false);
		// A turning shadow would invalidate its virtual shadow map pages every frame; the screws are small.
		Rotor->SetCastShadow(false);
		Rotor->SetupAttachment(this, Socket->SocketName);
		const float Direction = GetRotorDirection(Name);
		// One rotor mesh serves both sides; port screws are its mirror image (as a real counter-rotating
		// pair is), so both lead with their blades' leading edges.
		Rotor->SetRelativeScale3D(FVector(1.f, Direction, 1.f));
		Rotor->RegisterComponent();
		Rotors.Add(Rotor);
		Directions.Add(Direction);
		Phases.Add(37.f * Rotors.Num());
	}
	SetComponentTickEnabled(Rotors.Num() > 0);
	UE_LOG(LogShadowGods, Verbose, TEXT("Airships: %s with %d screws."), *Hull->GetName(), Rotors.Num());
}

bool UShadowGodsAirshipComponent::GetKitSocket(FName Socket, FVector& OutLocation) const
{
	if (!DoesSocketExist(Socket))
	{
		return false;
	}
	OutLocation = GetSocketLocation(Socket);
	return true;
}

void UShadowGodsAirshipComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const AActor* Owner = GetOwner();
	if (Rotors.Num() == 0 || (Owner && Owner->IsHidden()) || !IsVisible())
	{
		return;
	}
	// Only within sight of the local view (the screws are small).
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (Controller && Controller->PlayerCameraManager
		&& FVector::DistSquared(Controller->PlayerCameraManager->GetCameraLocation(), GetComponentLocation()) > FMath::Square(ShadowGodsAirshipKit::SpinDistance + Bounds.SphereRadius))
	{
		return;
	}
	Angle = FMath::Fmod(Angle + 360.f * RevolutionsPerSecond * DeltaTime, 360.f);
	for (int32 Index = 0; Index < Rotors.Num(); ++Index)
	{
		if (UStaticMeshComponent* Rotor = Rotors[Index])
		{
			// Positive roll carries a blade at +Z towards +Y: its leading edge first (SGDE's screw_rotor).
			Rotor->SetRelativeRotation(FRotator(0.f, 0.f, Directions[Index] * (Angle + Phases[Index])));
		}
	}
}
