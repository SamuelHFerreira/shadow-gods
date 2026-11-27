#include "Characters/ShadowGodsPlayerCharacter.h"
#include "Characters/ShadowGodsInteractable.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/InputComponent.h"
#include "AbilitySystemComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"

AShadowGodsPlayerCharacter::AShadowGodsPlayerCharacter()
{
	bUseControllerRotationYaw = false;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->bOrientRotationToMovement = true;
		Movement->RotationRate = FRotator(0.f, 540.f, 0.f);
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 400.f;
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
}

void AShadowGodsPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	PlayerInputComponent->BindAxis("MoveForward", this, &AShadowGodsPlayerCharacter::MoveForward);
	PlayerInputComponent->BindAxis("MoveRight", this, &AShadowGodsPlayerCharacter::MoveRight);
	PlayerInputComponent->BindAxis("Turn", this, &APawn::AddControllerYawInput);
	PlayerInputComponent->BindAxis("LookUp", this, &APawn::AddControllerPitchInput);
	PlayerInputComponent->BindAxis("TurnRate", this, &AShadowGodsPlayerCharacter::TurnAtRate);
	PlayerInputComponent->BindAxis("LookUpRate", this, &AShadowGodsPlayerCharacter::LookUpAtRate);

	PlayerInputComponent->BindAction("Jump", IE_Pressed, this, &ACharacter::Jump);
	PlayerInputComponent->BindAction("Jump", IE_Released, this, &ACharacter::StopJumping);

	PlayerInputComponent->BindAction("Dodge", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnDodgePressed);
	PlayerInputComponent->BindAction("LightAttack", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnLightAttackPressed);
	PlayerInputComponent->BindAction("Block", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnBlockPressed);
	PlayerInputComponent->BindAction("Block", IE_Released, this, &AShadowGodsPlayerCharacter::OnBlockReleased);
	PlayerInputComponent->BindAction("Ability1", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnAbility1Pressed);
	PlayerInputComponent->BindAction("Ability1", IE_Released, this, &AShadowGodsPlayerCharacter::OnAbility1Released);
	PlayerInputComponent->BindAction("Ability2", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnAbility2Pressed);
	PlayerInputComponent->BindAction("Ability2", IE_Released, this, &AShadowGodsPlayerCharacter::OnAbility2Released);
	PlayerInputComponent->BindAction("Ability3", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnAbility3Pressed);
	PlayerInputComponent->BindAction("Ability3", IE_Released, this, &AShadowGodsPlayerCharacter::OnAbility3Released);
	PlayerInputComponent->BindAction("Ability4", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnAbility4Pressed);
	PlayerInputComponent->BindAction("Ability4", IE_Released, this, &AShadowGodsPlayerCharacter::OnAbility4Released);

	PlayerInputComponent->BindAction("Interact", IE_Pressed, this, &AShadowGodsPlayerCharacter::AttemptInteract);
	PlayerInputComponent->BindAction("LockOn", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnLockOnRequested);
	PlayerInputComponent->BindAction("OpenInventory", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnInventoryToggleRequested);
	PlayerInputComponent->BindAction("OpenTalentTree", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnTalentTreeToggleRequested);
}

void AShadowGodsPlayerCharacter::MoveForward(float Value)
{
	if (Controller && Value != 0.f)
	{
		const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
		AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), Value);
	}
}

void AShadowGodsPlayerCharacter::MoveRight(float Value)
{
	if (Controller && Value != 0.f)
	{
		const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
		AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y), Value);
	}
}

void AShadowGodsPlayerCharacter::TurnAtRate(float Rate)
{
	AddControllerYawInput(Rate * BaseTurnRate * GetWorld()->GetDeltaSeconds());
}

void AShadowGodsPlayerCharacter::LookUpAtRate(float Rate)
{
	AddControllerPitchInput(Rate * BaseLookUpRate * GetWorld()->GetDeltaSeconds());
}

void AShadowGodsPlayerCharacter::OnDodgePressed()
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->AbilityLocalInputPressed(static_cast<int32>(EShadowGodsAbilityInputID::Dodge));
	}
}

void AShadowGodsPlayerCharacter::OnLightAttackPressed()
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->AbilityLocalInputPressed(static_cast<int32>(EShadowGodsAbilityInputID::LightAttack));
	}
}

void AShadowGodsPlayerCharacter::OnBlockPressed()
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->AbilityLocalInputPressed(static_cast<int32>(EShadowGodsAbilityInputID::Block));
	}
}

void AShadowGodsPlayerCharacter::OnBlockReleased()
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->AbilityLocalInputReleased(static_cast<int32>(EShadowGodsAbilityInputID::Block));
	}
}

void AShadowGodsPlayerCharacter::OnAbility1Pressed() { if (AbilitySystemComponent) { AbilitySystemComponent->AbilityLocalInputPressed(static_cast<int32>(EShadowGodsAbilityInputID::Ability1)); } }
void AShadowGodsPlayerCharacter::OnAbility1Released() { if (AbilitySystemComponent) { AbilitySystemComponent->AbilityLocalInputReleased(static_cast<int32>(EShadowGodsAbilityInputID::Ability1)); } }
void AShadowGodsPlayerCharacter::OnAbility2Pressed() { if (AbilitySystemComponent) { AbilitySystemComponent->AbilityLocalInputPressed(static_cast<int32>(EShadowGodsAbilityInputID::Ability2)); } }
void AShadowGodsPlayerCharacter::OnAbility2Released() { if (AbilitySystemComponent) { AbilitySystemComponent->AbilityLocalInputReleased(static_cast<int32>(EShadowGodsAbilityInputID::Ability2)); } }
void AShadowGodsPlayerCharacter::OnAbility3Pressed() { if (AbilitySystemComponent) { AbilitySystemComponent->AbilityLocalInputPressed(static_cast<int32>(EShadowGodsAbilityInputID::Ability3)); } }
void AShadowGodsPlayerCharacter::OnAbility3Released() { if (AbilitySystemComponent) { AbilitySystemComponent->AbilityLocalInputReleased(static_cast<int32>(EShadowGodsAbilityInputID::Ability3)); } }
void AShadowGodsPlayerCharacter::OnAbility4Pressed() { if (AbilitySystemComponent) { AbilitySystemComponent->AbilityLocalInputPressed(static_cast<int32>(EShadowGodsAbilityInputID::Ability4)); } }
void AShadowGodsPlayerCharacter::OnAbility4Released() { if (AbilitySystemComponent) { AbilitySystemComponent->AbilityLocalInputReleased(static_cast<int32>(EShadowGodsAbilityInputID::Ability4)); } }

void AShadowGodsPlayerCharacter::AttemptInteract()
{
	if (!FollowCamera)
	{
		return;
	}

	const FVector Start = FollowCamera->GetComponentLocation();
	const FVector End = Start + FollowCamera->GetForwardVector() * InteractTraceDistance;

	FHitResult Hit;
	TArray<AActor*> ActorsToIgnore;
	ActorsToIgnore.Add(this);

	const bool bHit = UKismetSystemLibrary::LineTraceSingle(
		this, Start, End, UEngineTypes::ConvertToTraceType(ECC_Visibility),
		false, ActorsToIgnore, EDrawDebugTrace::None, Hit, true);

	if (bHit && Hit.GetActor() && Hit.GetActor()->Implements<UShadowGodsInteractable>())
	{
		if (HasAuthority())
		{
			IShadowGodsInteractable::Execute_OnInteract(Hit.GetActor(), this);
		}
		else
		{
			ServerInteract(Hit.GetActor());
		}
	}
}

void AShadowGodsPlayerCharacter::ServerInteract_Implementation(AActor* Target)
{
	if (!Target || !Target->Implements<UShadowGodsInteractable>())
	{
		return;
	}

	// The client traced from its camera, which sits CameraBoom->TargetArmLength behind the pawn,
	// so allow that plus the trace distance (and a small slack for latency) measured from the pawn.
	const float ArmLength = CameraBoom ? CameraBoom->TargetArmLength : 0.f;
	const float MaxDistance = InteractTraceDistance + ArmLength + 100.f;
	if (FVector::DistSquared(GetActorLocation(), Target->GetActorLocation()) > FMath::Square(MaxDistance))
	{
		return;
	}

	IShadowGodsInteractable::Execute_OnInteract(Target, this);
}
