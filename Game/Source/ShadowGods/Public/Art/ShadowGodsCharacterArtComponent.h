#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "ShadowGodsCharacterArtComponent.generated.h"

class AShadowGodsCharacterBase;
class UAnimMontage;
class UAnimSequenceBase;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
namespace ShadowGodsCharacterArt { struct FLook; }

/**
 * Dresses a character with the ShadowGodsArt plugin's mannequin (Game/Docs/art-pipeline.md): a
 * per-class / per-enemy look (materials, scale, generated weapons and headgear) and animation driven
 * entirely by replicated gameplay state, so it runs on every client:
 *  - an attack wind-up plays a swing time-stretched so its impact lands when the hit does
 *    (AShadowGodsCharacterBase::TelegraphDuration), and the weapon glows ember-red meanwhile;
 *  - blocking raises the guard (MM_Guard_Additive over the walk, the shield brought upright in
 *    front of the fist) and lights the shield blue; blocked hits throw sparks
 *    (AShadowGodsImpactFlash); hits flash, staggers glow yellow;
 *  - sprinting speeds up the run cycle to match the ground speed;
 *  - dodges play the mannequin's dash; death plays a death reaction, then a ragdoll finishes
 *    the fall (the mesh is put back on the capsule if the character is revived).
 * Purely cosmetic: never created on dedicated servers, and the placeholder shapes return when the
 * art plugin is missing.
 *
 * Each archetype's look is registered per continent (ShadowGodsCharacterLook.h, ShadowGodsLooks).
 * Looks come from the generated gear kit first (ShadowGodsGearKit, built by the SGDE toolkit): the
 * mannequin split into body regions, skinned undersuit garments that follow it through
 * SetLeaderPoseComponent (the regions they cover are hidden), stylised heads, and rigid pieces
 * (helmets, armour, belts, cloth panels, weapons, shields) on the bones. When any kit asset is
 * missing the figure keeps the procedural look below (generated shapes, tinted mannequin).
 */
UCLASS()
class SHADOWGODS_API UShadowGodsCharacterArtComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShadowGodsCharacterArtComponent();

	/** Adds the component when the art is available; returns null otherwise. */
	static UShadowGodsCharacterArtComponent* AddTo(AShadowGodsCharacterBase* Character);

	/**
	 * Dresses a non-character figure (an NPC): a mannequin under Parent with its feet HalfHeight below
	 * it, in a fixed look ("Npc_Herald", "Npc_Trader"). Returns null when the art is unavailable.
	 */
	static UShadowGodsCharacterArtComponent* AddToFigure(AActor* Owner, USceneComponent* Parent, float HalfHeight, FName Archetype);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	bool IsDressed() const { return bDressed; }

	/** Re-tints the body (e.g. the Beastkin Alpha's second phase). */
	void SetBodyTint(const FLinearColor& Tint);

private:
	bool TryDress();
	/** Dresses the figure from the gear kit; false (nothing changed) when the kit can't dress it. */
	bool TryDressKit(const ShadowGodsCharacterArt::FLook& Look, FName Archetype, FName Race);
	void SetKitEnraged(bool bEnraged);
	/** Removes the gear and outfit so the next tick dresses the figure afresh. */
	void Undress();
	void BuildGear(const ShadowGodsCharacterArt::FLook& Look);
	UProceduralMeshComponent* AttachGear(class FShadowGodsMeshBuilder& Builder, FName Bone, const FTransform& Offset, bool bTracksGlow);
	UAnimMontage* PlayAnimation(UAnimSequenceBase* Animation, float PlayRate, float StartAt = 0.f, float BlendIn = 0.12f, int32 LoopCount = 1);
	void UpdateAttack(bool bWindingUp);
	void UpdateGuard(float DeltaTime, bool bBlocking);
	void UpdateGlow(double Now);
	void HandleHitFeedback(AShadowGodsCharacterBase* Victim, EShadowGodsHitFeedback Kind, FVector From, AActor* Attacker);
	void StartRagdoll(const FVector& Velocity);
	void StopRagdoll();

	TWeakObjectPtr<AShadowGodsCharacterBase> Character;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> TargetMesh;

	FName FixedArchetype;

	/** The archetype the figure is dressed as; a change (a promotion) re-dresses it. */
	FName DressedArchetype;
	float FigureHalfHeight = 0.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> BodyMaterials;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> WeaponMaterials;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ShieldMaterials;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> Gear;

	/** The kit's undersuit garments, following TargetMesh's pose. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> Garments;

	/** Kit pieces by name (a phase change swaps a piece's mesh). */
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UStaticMeshComponent>> KitPieces;

	/** Body and garment materials' own colours, for the enraged tint. */
	TArray<FLinearColor> BodyBaseColors;
	TArray<TPair<FString, FString>> KitPhase2;
	bool bKitDressed = false;
	bool bHeadBoneHidden = false;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> AttackMontage;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> GuardMontage;

	/** The shield (kite or buckler), swung upright in front of the fist while guarding. */
	UPROPERTY(Transient)
	TObjectPtr<UPrimitiveComponent> ShieldPiece;
	FTransform ShieldRest;
	float GuardBlend = 0.f;
	bool bWasBlocking = false;
	double ShieldFlashUntil = 0.0;

	bool bDressed = false;
	bool bWasEnraged = false;
	FLinearColor BaseBodyTint = FLinearColor::White;
	bool bCaster = false;
	FLinearColor EyeGlow = FLinearColor::Black;
	float DressAttemptTime = 0.f;
	int32 AttackCount = 0;
	float AttackImpactTime = 0.f;
	double WindupStartedAt = -1.0;
	bool bWasWindingUp = false;
	bool bWasDodging = false;
	bool bWasDead = false;
	/** Death: when the ragdoll takes over from the death clip, and the pelvis's last position (for its speed). */
	double RagdollAt = 0.0;
	FVector LastPelvis = FVector::ZeroVector;
	bool bRagdoll = false;
	bool bRagdollSimulating = false;
	TWeakObjectPtr<USceneComponent> RagdollParent;
	FName RagdollSocket;
	FTransform RagdollRest;
	FName RagdollProfile;
	float LastHealth = -1.f;
	double HitFlashUntil = 0.0;
};
