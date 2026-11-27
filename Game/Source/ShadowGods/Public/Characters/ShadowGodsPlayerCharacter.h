#pragma once

#include "CoreMinimal.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "ShadowGodsPlayerCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;

/**
 * The locally-controlled player pawn. Input is bound via the legacy Action/Axis system
 * (Config/DefaultInput.ini - see the comment there for why Enhanced Input was deliberately
 * skipped this phase) and forwarded to the ability system via
 * UAbilitySystemComponent::AbilityLocalInputPressed/Released, keyed by EShadowGodsAbilityInputID -
 * the same pattern GAS sample projects use so abilities don't need bespoke input-handling code.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsPlayerCharacter : public AShadowGodsCharacterBase
{
	GENERATED_BODY()

public:
	AShadowGodsPlayerCharacter();

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ShadowGods|Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Input")
	float BaseTurnRate = 90.f;

	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Input")
	float BaseLookUpRate = 90.f;

	/** How far (cm) AttemptInteract traces to find an IShadowGodsInteractable in front of the camera. */
	UPROPERTY(EditDefaultsOnly, Category = "ShadowGods|Interaction")
	float InteractTraceDistance = 250.f;

	void MoveForward(float Value);
	void MoveRight(float Value);
	void TurnAtRate(float Rate);
	void LookUpAtRate(float Rate);

	void OnDodgePressed();
	void OnLightAttackPressed();
	void OnBlockPressed();
	void OnBlockReleased();
	void OnAbility1Pressed(); void OnAbility1Released();
	void OnAbility2Pressed(); void OnAbility2Released();
	void OnAbility3Pressed(); void OnAbility3Released();
	void OnAbility4Pressed(); void OnAbility4Released();

	void AttemptInteract();

	/**
	 * The interact trace runs on the owning client (it needs the camera), but NPC dialogue and other
	 * interactions are server-authoritative, so the hit actor is forwarded here. The server re-checks
	 * range before calling IShadowGodsInteractable::OnInteract.
	 */
	UFUNCTION(Server, Reliable)
	void ServerInteract(AActor* Target);

	/** Placeholder hooks for the ShadowGodsUI module to bind widgets to - see GDD non-goals (no HUD/menus this phase). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ShadowGods|UI")
	void OnLockOnRequested();

	UFUNCTION(BlueprintImplementableEvent, Category = "ShadowGods|UI")
	void OnInventoryToggleRequested();

	UFUNCTION(BlueprintImplementableEvent, Category = "ShadowGods|UI")
	void OnTalentTreeToggleRequested();
};
