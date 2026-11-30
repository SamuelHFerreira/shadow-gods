#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "ShadowGodsAirshipComponent.generated.h"

/**
 * An airship drawn with her kit mesh from the art plugin (SGDE's Nanite SM_Airship_<Class>[_<Livery>],
 * Game/Docs/art-pipeline.md): bow along +X, starboard +Y, the deck's edge amidships at the origin.
 * Her screws are separate rotor meshes (SM_Airship_<Class>_Screw<N>) on the hull's "screw" sockets,
 * spun about their shafts (local X) leading edge first; port screws are mirrored, so each pair turns
 * the opposite ways. Purely visual: no collision, no navigation.
 */
UCLASS(ClassGroup = (ShadowGods))
class SHADOWGODS_API UShadowGodsAirshipComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UShadowGodsAirshipComponent();

	/** Screws idle slowly at a mooring... */
	static constexpr float MooredRevolutionsPerSecond = 0.35f;
	/** ...and turn fast under way (below the frame rate's aliasing at 25 fps for 3-4 blades). */
	static constexpr float UnderWayRevolutionsPerSecond = 2.f;

	/** A kit ship's object path: /ShadowGodsArt/Meshes/Airships/SM_Airship_<Kit> (Kit "Skua_Pirate"). */
	static FString GetKitPath(const FString& Kit);

	/**
	 * Adds a kit ship to Owner, attached to its root at Transform (world): the hull and its rotors,
	 * turning at RevolutionsPerSecond. Static mobility for a ship that never moves (her rotors still
	 * turn). Tag names her for the art review. Null when the art plugin lacks the mesh.
	 */
	static UShadowGodsAirshipComponent* Create(AActor& Owner, const FString& Kit, const FTransform& Transform, float RevolutionsPerSecond, bool bMovable, FName Tag = NAME_None);

	/** The same with the hull mesh already loaded. */
	static UShadowGodsAirshipComponent* Create(AActor& Owner, UStaticMesh& Hull, const FTransform& Transform, float RevolutionsPerSecond, bool bMovable, FName Tag = NAME_None);

	/**
	 * The rotor a screw socket carries (SGDE names a class's rotors by size, Screw0 the smallest),
	 * e.g. ("Kittiwake", "prop_C0") -> SM_Airship_Kittiwake_Screw0; and +1 or -1, the way it turns.
	 */
	static FString GetRotorPath(const FString& Class, const FString& Socket);
	static float GetRotorDirection(const FString& Socket);

	/** The ship's class from a kit mesh's name ("SM_Airship_Skua_Pirate" -> "Skua"). */
	static FString GetClassName(const UStaticMesh& Hull);

	/** The rotors on her screw sockets. */
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetRotors() const { return Rotors; }

	/** A socket's location in the world, if her mesh has it (e.g. "bridle", "gangway_R"). */
	bool GetKitSocket(FName Socket, FVector& OutLocation) const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void AddRotors();

	float RevolutionsPerSecond = MooredRevolutionsPerSecond;
	float Angle = 0.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Rotors;
	/** Per rotor: +1 or -1 (the way it turns), and its phase (degrees) so the screws don't turn in step. */
	TArray<float> Directions;
	TArray<float> Phases;
};
