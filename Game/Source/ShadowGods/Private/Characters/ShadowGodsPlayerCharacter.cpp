#include "Characters/ShadowGodsPlayerCharacter.h"
#include "Characters/ShadowGodsInteractable.h"
#include "Core/ShadowGodsGameMode.h"
#include "Core/ShadowGodsPlayerController.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/InputComponent.h"
#include "AbilitySystemComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

AShadowGodsPlayerCharacter::AShadowGodsPlayerCharacter()
{
	Team = EShadowGodsTeam::Players;
	bUseControllerRotationYaw = false;
	BodyColor = FLinearColor(0.2f, 0.35f, 0.7f);

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->bOrientRotationToMovement = true;
		Movement->RotationRate = FRotator(0.f, 540.f, 0.f);
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	// Over-the-shoulder and a little high, so the character never hides what it is fighting.
	CameraBoom->TargetArmLength = 560.f;
	CameraBoom->SocketOffset = FVector(0.f, 75.f, 110.f);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 12.f;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
}

void AShadowGodsPlayerCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AShadowGodsPlayerCharacter, LockOnTarget);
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
	PlayerInputComponent->BindAction("UseItem", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnUseItemPressed);

	PlayerInputComponent->BindAction("Interact", IE_Pressed, this, &AShadowGodsPlayerCharacter::AttemptInteract);
	PlayerInputComponent->BindAction("LockOn", IE_Pressed, this, &AShadowGodsPlayerCharacter::ToggleLockOn);
	PlayerInputComponent->BindAction("OpenInventory", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnInventoryToggleRequested);
	PlayerInputComponent->BindAction("OpenTalentTree", IE_Pressed, this, &AShadowGodsPlayerCharacter::OnTalentTreePressed);
}

void AShadowGodsPlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bClassColorApplied)
	{
		ApplyClassColor();
	}

	// Locked on: face the target (the camera looks at it) and strafe instead of turning to run.
	// Driven by the replicated LockOnTarget, so server and owning client agree on rotation.
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		const bool bLocked = LockOnTarget != nullptr;
		Movement->bOrientRotationToMovement = !bLocked;
		Movement->bUseControllerDesiredRotation = bLocked;
	}

	if (IsLocallyControlled())
	{
		TickLockOn(DeltaSeconds);
	}
}

void AShadowGodsPlayerCharacter::ApplyClassColor()
{
	const AShadowGodsPlayerState* ShadowGodsPlayerState = GetPlayerState<AShadowGodsPlayerState>();
	if (!ShadowGodsPlayerState || ShadowGodsPlayerState->ClassID.IsNone())
	{
		return;
	}

	bClassColorApplied = true;
	const FName ClassID = ShadowGodsPlayerState->ClassID;
	if (ClassID == TEXT("Class_Cleric"))
	{
		SetBodyColor(FLinearColor(0.9f, 0.85f, 0.7f));
	}
	else if (ClassID == TEXT("Class_Sorcerer"))
	{
		SetBodyColor(FLinearColor(0.25f, 0.2f, 0.75f));
	}
	else if (ClassID == TEXT("Class_Rogue"))
	{
		SetBodyColor(FLinearColor(0.15f, 0.18f, 0.15f));
	}
	else
	{
		SetBodyColor(FLinearColor(0.2f, 0.35f, 0.7f));
	}
}

namespace ShadowGodsPlayerInput
{
	/** No walking around behind the start menu: input waits until race and class are chosen. */
	static bool IsCharacterReady(const APawn* Pawn)
	{
		const AShadowGodsPlayerState* ShadowGodsPlayerState = Pawn ? Pawn->GetPlayerState<AShadowGodsPlayerState>() : nullptr;
		return ShadowGodsPlayerState && ShadowGodsPlayerState->bCharacterInitialized;
	}
}

void AShadowGodsPlayerCharacter::MoveForward(float Value)
{
	if (Controller && Value != 0.f && ShadowGodsPlayerInput::IsCharacterReady(this))
	{
		const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
		AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), Value);
	}
}

void AShadowGodsPlayerCharacter::MoveRight(float Value)
{
	if (Controller && Value != 0.f && ShadowGodsPlayerInput::IsCharacterReady(this))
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

void AShadowGodsPlayerCharacter::PressAbilityInput(EShadowGodsAbilityInputID InputID)
{
	if (AbilitySystemComponent && InputID != EShadowGodsAbilityInputID::None)
	{
		AbilitySystemComponent->AbilityLocalInputPressed(static_cast<int32>(InputID));
	}
}

void AShadowGodsPlayerCharacter::ReleaseAbilityInput(EShadowGodsAbilityInputID InputID)
{
	if (AbilitySystemComponent && InputID != EShadowGodsAbilityInputID::None)
	{
		AbilitySystemComponent->AbilityLocalInputReleased(static_cast<int32>(InputID));
	}
}

bool AShadowGodsPlayerCharacter::HasAbilityForInput(EShadowGodsAbilityInputID InputID) const
{
	return GetAbilityClassForInput(InputID) != nullptr;
}

TSubclassOf<UGameplayAbility> AShadowGodsPlayerCharacter::GetAbilityClassForInput(EShadowGodsAbilityInputID InputID) const
{
	if (!AbilitySystemComponent)
	{
		return nullptr;
	}
	for (const FGameplayAbilitySpec& Spec : AbilitySystemComponent->GetActivatableAbilities())
	{
		if (Spec.InputID == static_cast<int32>(InputID) && Spec.Ability)
		{
			return Spec.Ability->GetClass();
		}
	}
	return nullptr;
}

void AShadowGodsPlayerCharacter::OnDodgePressed() { PressAbilityInput(EShadowGodsAbilityInputID::Dodge); }
void AShadowGodsPlayerCharacter::OnLightAttackPressed() { PressAbilityInput(EShadowGodsAbilityInputID::LightAttack); }
void AShadowGodsPlayerCharacter::OnBlockPressed() { PressAbilityInput(EShadowGodsAbilityInputID::Block); }
void AShadowGodsPlayerCharacter::OnBlockReleased() { ReleaseAbilityInput(EShadowGodsAbilityInputID::Block); }
void AShadowGodsPlayerCharacter::OnAbility1Pressed() { PressAbilityInput(EShadowGodsAbilityInputID::Ability1); }
void AShadowGodsPlayerCharacter::OnAbility1Released() { ReleaseAbilityInput(EShadowGodsAbilityInputID::Ability1); }
void AShadowGodsPlayerCharacter::OnAbility2Pressed() { PressAbilityInput(EShadowGodsAbilityInputID::Ability2); }
void AShadowGodsPlayerCharacter::OnAbility2Released() { ReleaseAbilityInput(EShadowGodsAbilityInputID::Ability2); }
void AShadowGodsPlayerCharacter::OnAbility3Pressed() { PressAbilityInput(EShadowGodsAbilityInputID::Ability3); }
void AShadowGodsPlayerCharacter::OnAbility3Released() { ReleaseAbilityInput(EShadowGodsAbilityInputID::Ability3); }
void AShadowGodsPlayerCharacter::OnAbility4Pressed() { PressAbilityInput(EShadowGodsAbilityInputID::Ability4); }
void AShadowGodsPlayerCharacter::OnAbility4Released() { ReleaseAbilityInput(EShadowGodsAbilityInputID::Ability4); }
void AShadowGodsPlayerCharacter::OnUseItemPressed() { PressAbilityInput(EShadowGodsAbilityInputID::UseItem); }

void AShadowGodsPlayerCharacter::OnTalentTreePressed()
{
	OnTalentTreeToggleRequested();
	if (AShadowGodsPlayerController* ShadowGodsController = Cast<AShadowGodsPlayerController>(GetController()))
	{
		ShadowGodsController->ToggleTalentMenu();
	}
}

AActor* AShadowGodsPlayerCharacter::GetFocusedInteractable() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	// Nearest interactable around the character, preferring what it (or the camera) faces. A
	// camera line-trace was used before, but the camera sits behind the character, so a short
	// trace from it could never reach anything in front.
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShadowGodsInteract), false, this);
	FCollisionObjectQueryParams ObjectParams(FCollisionObjectQueryParams::AllObjects);
	World->OverlapMultiByObjectType(Overlaps, GetActorLocation(), FQuat::Identity, ObjectParams, FCollisionShape::MakeSphere(InteractRange), Params);

	FVector Facing = GetActorForwardVector();
	if (Controller)
	{
		Facing = FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f).Vector();
	}

	AActor* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		if (!Candidate || !Candidate->Implements<UShadowGodsInteractable>())
		{
			continue;
		}
		const FVector ToCandidate = Candidate->GetActorLocation() - GetActorLocation();
		const float Dot = FVector::DotProduct(Facing.GetSafeNormal2D(), ToCandidate.GetSafeNormal2D());
		const float Score = ToCandidate.Size2D() * (1.5f - 0.5f * Dot);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Candidate;
		}
	}
	return Best;
}

void AShadowGodsPlayerCharacter::AttemptInteract()
{
	TriggerInteract();
}

void AShadowGodsPlayerCharacter::TriggerInteract()
{
	if (IsDead())
	{
		return;
	}

	AActor* Target = GetFocusedInteractable();
	if (!Target)
	{
		return;
	}

	if (HasAuthority())
	{
		IShadowGodsInteractable::Execute_OnInteract(Target, this);
	}
	else
	{
		ServerInteract(Target);
	}
}

void AShadowGodsPlayerCharacter::ServerInteract_Implementation(AActor* Target)
{
	if (!Target || !Target->Implements<UShadowGodsInteractable>() || IsDead())
	{
		return;
	}

	// Allow a little slack over the client's own range check for latency.
	if (FVector::Dist(GetActorLocation(), Target->GetActorLocation()) > InteractRange + 150.f)
	{
		return;
	}

	IShadowGodsInteractable::Execute_OnInteract(Target, this);
}

void AShadowGodsPlayerCharacter::ToggleLockOn()
{
	OnLockOnRequested();

	if (LockOnTarget)
	{
		LockOnTarget = nullptr;
		ServerSetLockOnTarget(nullptr);
		return;
	}

	// Best hostile in front of the camera, within range.
	const FVector Facing = Controller ? FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f).Vector() : GetActorForwardVector();
	AActor* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (TActorIterator<AShadowGodsCharacterBase> It(GetWorld()); It; ++It)
	{
		AShadowGodsCharacterBase* Candidate = *It;
		if (!IsHostileTo(Candidate))
		{
			continue;
		}
		const FVector ToCandidate = Candidate->GetActorLocation() - GetActorLocation();
		const float Distance = ToCandidate.Size();
		const float Dot = FVector::DotProduct(Facing, ToCandidate.GetSafeNormal2D());
		if (Distance > LockOnRange || Dot < 0.f)
		{
			continue;
		}
		const float Score = Distance * (2.f - Dot);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Candidate;
		}
	}

	LockOnTarget = Best;
	ServerSetLockOnTarget(Best);
}

void AShadowGodsPlayerCharacter::ServerSetLockOnTarget_Implementation(AActor* NewTarget)
{
	LockOnTarget = (NewTarget && IsHostileTo(NewTarget)) ? NewTarget : nullptr;
}

void AShadowGodsPlayerCharacter::TickLockOn(float DeltaSeconds)
{
	const AShadowGodsCharacterBase* Target = Cast<AShadowGodsCharacterBase>(LockOnTarget);
	if (!LockOnTarget)
	{
		return;
	}

	if (!Target || Target->IsDead() || FVector::Dist(Target->GetActorLocation(), GetActorLocation()) > LockOnRange * 1.3f)
	{
		LockOnTarget = nullptr;
		ServerSetLockOnTarget(nullptr);
		return;
	}

	// Souls-style lock-on: the camera swings to keep the target framed.
	if (Controller)
	{
		const FRotator Current = Controller->GetControlRotation();
		const FRotator Desired = (Target->GetActorLocation() - GetActorLocation()).Rotation();
		const FRotator Blended = FMath::RInterpTo(Current, FRotator(-15.f, Desired.Yaw, 0.f), DeltaSeconds, 8.f);
		Controller->SetControlRotation(Blended);
	}
}

void AShadowGodsPlayerCharacter::HandleDeath(AActor* Killer)
{
	Super::HandleDeath(Killer);

	LockOnTarget = nullptr;
	if (HasAuthority())
	{
		if (AShadowGodsGameMode* GameMode = GetWorld()->GetAuthGameMode<AShadowGodsGameMode>())
		{
			GameMode->HandlePlayerDied(this, Killer);
		}
	}
}
