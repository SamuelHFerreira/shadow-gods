#include "Characters/ShadowGodsCharacterBase.h"
#include "Art/ShadowGodsCharacterArtComponent.h"
#include "Audio/ShadowGodsCharacterAudioComponent.h"
#include "AbilitySystemComponent.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Abilities/GA_Dodge.h"
#include "ShadowGodsGameplayTags.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "Core/ShadowGodsGameState.h"
#include "GameFramework/Controller.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace ShadowGodsCharacterVisuals
{
	static const FName ColorParameter(TEXT("Color"));
}

AShadowGodsCharacterBase::AShadowGodsCharacterBase()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);

	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	CoreAttributes = CreateDefaultSubobject<UShadowGodsCoreAttributeSet>(TEXT("CoreAttributes"));

	DodgeAbilityClass = UGA_Dodge::StaticClass();

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = BaseWalkSpeed;
	}

	// Placeholder blockout visuals. Engine basic shapes ship with every engine install, so these
	// resolve without any project content.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	auto MakeShape = [this](const TCHAR* Name, UStaticMesh* ShapeMesh, USceneComponent* Parent) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetupAttachment(Parent);
		Component->SetStaticMesh(ShapeMesh);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		return Component;
	};

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	BodyMesh = MakeShape(TEXT("BodyMesh"), CylinderMesh.Object, Capsule);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -21.f));
	BodyMesh->SetRelativeScale3D(FVector(0.8f, 0.8f, 1.5f));

	HeadMesh = MakeShape(TEXT("HeadMesh"), SphereMesh.Object, Capsule);
	HeadMesh->SetRelativeLocation(FVector(10.f, 0.f, 76.f));
	HeadMesh->SetRelativeScale3D(FVector(0.45f));

	WeaponMesh = MakeShape(TEXT("WeaponMesh"), CubeMesh.Object, Capsule);
	WeaponMesh->SetRelativeLocation(FVector(45.f, 38.f, 10.f));
	WeaponMesh->SetRelativeScale3D(FVector(0.9f, 0.1f, 0.1f));

	if (ShapeMaterial.Object)
	{
		BodyMesh->SetMaterial(0, ShapeMaterial.Object);
		HeadMesh->SetMaterial(0, ShapeMaterial.Object);
		WeaponMesh->SetMaterial(0, ShapeMaterial.Object);
	}
}

UAbilitySystemComponent* AShadowGodsCharacterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AShadowGodsCharacterBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AShadowGodsCharacterBase, OutgoingDamageMultiplier);
	DOREPLIFETIME(AShadowGodsCharacterBase, OutgoingPoiseDamageMultiplier);
	DOREPLIFETIME(AShadowGodsCharacterBase, AttackWindupScale);
	DOREPLIFETIME(AShadowGodsCharacterBase, AttackRecoveryScale);
	DOREPLIFETIME(AShadowGodsCharacterBase, TelegraphReach);
	DOREPLIFETIME(AShadowGodsCharacterBase, TelegraphDuration);
	DOREPLIFETIME(AShadowGodsCharacterBase, TelegraphTarget);
}

bool AShadowGodsCharacterBase::IsDead() const
{
	return HasGameplayTag(ShadowGodsGameplayTags::State_Dead);
}

bool AShadowGodsCharacterBase::HasGameplayTag(const FGameplayTag& Tag) const
{
	return AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(Tag);
}

bool AShadowGodsCharacterBase::IsWindingUpAttack() const
{
	return HasGameplayTag(ShadowGodsGameplayTags::State_Attacking_Windup);
}

bool AShadowGodsCharacterBase::IsHostileTo(const AActor* Other) const
{
	const AShadowGodsCharacterBase* OtherCharacter = Cast<AShadowGodsCharacterBase>(Other);
	if (!OtherCharacter || OtherCharacter == this || OtherCharacter->IsDead())
	{
		return false;
	}

	// A yielded enemy is out of the fight for good, on every machine (the tag replicates; Team does not).
	if (HasGameplayTag(ShadowGodsGameplayTags::State_Yielded) || OtherCharacter->HasGameplayTag(ShadowGodsGameplayTags::State_Yielded))
	{
		return false;
	}

	return Team != EShadowGodsTeam::Neutral
		&& OtherCharacter->Team != EShadowGodsTeam::Neutral
		&& Team != OtherCharacter->Team;
}

float AShadowGodsCharacterBase::GetHealth() const { return CoreAttributes ? CoreAttributes->GetHealth() : 0.f; }
float AShadowGodsCharacterBase::GetMaxHealth() const { return CoreAttributes ? CoreAttributes->GetMaxHealth() : 0.f; }
float AShadowGodsCharacterBase::GetStamina() const { return CoreAttributes ? CoreAttributes->GetStamina() : 0.f; }
float AShadowGodsCharacterBase::GetMaxStamina() const { return CoreAttributes ? CoreAttributes->GetMaxStamina() : 0.f; }
float AShadowGodsCharacterBase::GetPoise() const { return CoreAttributes ? CoreAttributes->GetPoise() : 0.f; }
float AShadowGodsCharacterBase::GetMaxPoise() const { return CoreAttributes ? CoreAttributes->GetMaxPoise() : 0.f; }
float AShadowGodsCharacterBase::GetMana() const { return CoreAttributes ? CoreAttributes->GetMana() : 0.f; }
float AShadowGodsCharacterBase::GetMaxMana() const { return CoreAttributes ? CoreAttributes->GetMaxMana() : 0.f; }

float AShadowGodsCharacterBase::GetHealthFraction() const
{
	const float Max = GetMaxHealth();
	return Max > 0.f ? GetHealth() / Max : 0.f;
}

void AShadowGodsCharacterBase::BeginPlay()
{
	Super::BeginPlay();
	InitializeAbilityActorInfo();

	if (HasAuthority() && AbilitySystemComponent)
	{
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UShadowGodsCoreAttributeSet::GetStaminaAttribute())
			.AddUObject(this, &AShadowGodsCharacterBase::HandleStaminaChanged);
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		SetupPlaceholderMaterials();
		ArtComponent = UShadowGodsCharacterArtComponent::AddTo(this);
		UShadowGodsCharacterAudioComponent::AddTo(this);
	}
}

void AShadowGodsCharacterBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	InitializeAbilityActorInfo();
}

void AShadowGodsCharacterBase::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	InitializeAbilityActorInfo();
}

void AShadowGodsCharacterBase::InitializeAbilityActorInfo()
{
	if (!AbilitySystemComponent)
	{
		return;
	}

	// ASC lives on this pawn (owner == avatar), so InitAbilityActorInfo is safe to call from both
	// BeginPlay (covers AI-controlled enemies and remote-client cosmetic setup) and
	// PossessedBy/OnRep_PlayerState (covers the locally-controlled player as soon as possession
	// happens, without waiting a frame for BeginPlay's tag/attribute replication to settle).
	AbilitySystemComponent->InitAbilityActorInfo(this, this);

	if (HasAuthority() && !bAbilitiesInitialized)
	{
		bAbilitiesInitialized = true;
		GrantDodgeAbility();
	}
}

void AShadowGodsCharacterBase::GrantDodgeAbility()
{
	if (DodgeAbilityClass && AbilitySystemComponent)
	{
		const FGameplayAbilitySpec Spec(DodgeAbilityClass, 1, static_cast<int32>(EShadowGodsAbilityInputID::Dodge), this);
		AbilitySystemComponent->GiveAbility(Spec);
	}
}

void AShadowGodsCharacterBase::RestoreVitals()
{
	if (!HasAuthority() || !AbilitySystemComponent || !CoreAttributes)
	{
		return;
	}

	AbilitySystemComponent->SetNumericAttributeBase(UShadowGodsCoreAttributeSet::GetHealthAttribute(), CoreAttributes->GetMaxHealth());
	AbilitySystemComponent->SetNumericAttributeBase(UShadowGodsCoreAttributeSet::GetStaminaAttribute(), CoreAttributes->GetMaxStamina());
	AbilitySystemComponent->SetNumericAttributeBase(UShadowGodsCoreAttributeSet::GetPoiseAttribute(), CoreAttributes->GetMaxPoise());
	AbilitySystemComponent->SetNumericAttributeBase(UShadowGodsCoreAttributeSet::GetManaAttribute(), CoreAttributes->GetMaxMana());
}

void AShadowGodsCharacterBase::HandleDeath(AActor* Killer)
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->CancelAllAbilities();
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}

	TelegraphReach = 0.f;
	TelegraphTarget = nullptr;
	OnDied.Broadcast(this, Killer);
}

void AShadowGodsCharacterBase::Revive()
{
	if (!HasAuthority() || !AbilitySystemComponent)
	{
		return;
	}

	AbilitySystemComponent->SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Dead, 0, EGameplayTagReplicationState::TagOnly);
	AbilitySystemComponent->SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Staggered, 0, EGameplayTagReplicationState::TagOnly);
	RestoreVitals();

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->SetMovementMode(MOVE_Walking);
	}
	SetActorEnableCollision(true);
}

void AShadowGodsCharacterBase::HandleDamageTaken(AActor* DamageInstigator, float Damage)
{
	// A blocked hit was already reported by UExecCalc_Damage in this same frame.
	ReportHitFeedback(EShadowGodsHitFeedback::Hit, DamageInstigator);
	OnDamaged.Broadcast(this, DamageInstigator, Damage);
}

namespace ShadowGodsGuard
{
	/** A guard lowered for less than this re-rises without a perfect-block window. */
	constexpr double RearmSeconds = 0.5;
}

void AShadowGodsCharacterBase::NotifyGuardRaised()
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	PerfectBlockUntil = -1.0;
	if (Now - GuardLoweredTime >= ShadowGodsGuard::RearmSeconds)
	{
		const AShadowGodsGameState* GameState = World->GetGameState<AShadowGodsGameState>();
		const FShadowGodsDifficultySettings Settings = GameState ? GameState->GetDifficultySettings() : ShadowGodsDifficulty::GetSettings(EShadowGodsDifficulty::Normal);
		PerfectBlockUntil = Now + Settings.PerfectBlockWindowSeconds;
	}
}

void AShadowGodsCharacterBase::NotifyGuardLowered()
{
	if (const UWorld* World = GetWorld())
	{
		GuardLoweredTime = World->GetTimeSeconds();
	}
	PerfectBlockUntil = -1.0;
}

bool AShadowGodsCharacterBase::IsInPerfectBlockWindow() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() <= PerfectBlockUntil;
}

void AShadowGodsCharacterBase::ReportHitFeedback(EShadowGodsHitFeedback Kind, AActor* From)
{
	if (!HasAuthority() || LastHitFeedbackFrame == GFrameCounter)
	{
		return;
	}
	LastHitFeedbackFrame = GFrameCounter;

	if (const AController* InstigatorController = Cast<AController>(From))
	{
		From = InstigatorController->GetPawn();
	}
	MulticastHitFeedback(Kind, From ? From->GetActorLocation() : GetActorLocation() + GetActorForwardVector() * 100.f, From);
}

void AShadowGodsCharacterBase::MulticastHitFeedback_Implementation(EShadowGodsHitFeedback Kind, FVector_NetQuantize From, AActor* Attacker)
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		OnHitFeedback.Broadcast(this, Kind, From, Attacker);
	}
}

bool AShadowGodsCharacterBase::IsSprinting() const
{
	return HasGameplayTag(ShadowGodsGameplayTags::State_Sprinting);
}

void AShadowGodsCharacterBase::HandleStaggered()
{
	// A stagger interrupts whatever the character was doing - this is what makes poise-breaking
	// an enemy mid-wind-up worthwhile. Buffs (auras, beastform) are not interruptible.
	if (AbilitySystemComponent)
	{
		const FGameplayTagContainer InterruptTags(ShadowGodsGameplayTags::Ability_Interruptible);
		AbilitySystemComponent->CancelAbilities(&InterruptTags);
	}
	TelegraphReach = 0.f;
	TelegraphTarget = nullptr;
}

void AShadowGodsCharacterBase::HandleStaminaChanged(const FOnAttributeChangeData& Data)
{
	if (Data.NewValue < Data.OldValue && GetWorld())
	{
		LastStaminaSpendTime = GetWorld()->GetTimeSeconds();
	}
}

void AShadowGodsCharacterBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority())
	{
		TickRegeneration(DeltaSeconds);
	}

	TickMovementSpeed();

	if (GetNetMode() != NM_DedicatedServer)
	{
		TickVisuals();
	}
}

void AShadowGodsCharacterBase::TickRegeneration(float DeltaSeconds)
{
	if (!AbilitySystemComponent || !CoreAttributes || IsDead() || !GetWorld())
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const bool bAttacking = HasGameplayTag(ShadowGodsGameplayTags::State_Attacking);
	const bool bDodging = HasGameplayTag(ShadowGodsGameplayTags::State_Dodging);
	const bool bBlocking = HasGameplayTag(ShadowGodsGameplayTags::State_Blocking);

	auto Regen = [this](const FGameplayAttribute& Attribute, float Current, float Max, float Amount)
	{
		if (Amount > 0.f && Current < Max)
		{
			AbilitySystemComponent->SetNumericAttributeBase(Attribute, FMath::Min(Max, Current + Amount));
		}
	};

	// Sprinting drains stamina while actually moving (holding the key in place does not), and an
	// empty bar ends the sprint. HandleStaminaChanged records the spend, so regen waits as usual.
	const bool bSprintMoving = IsSprinting() && GetVelocity().SizeSquared2D() > FMath::Square(150.f);
	if (bSprintMoving)
	{
		const float Stamina = FMath::Max(0.f, CoreAttributes->GetStamina() - SprintStaminaPerSecond * DeltaSeconds);
		AbilitySystemComponent->SetNumericAttributeBase(UShadowGodsCoreAttributeSet::GetStaminaAttribute(), Stamina);
		if (Stamina <= 0.f)
		{
			const FGameplayTagContainer SprintTags(ShadowGodsGameplayTags::Ability_Sprint);
			AbilitySystemComponent->CancelAbilities(&SprintTags);
		}
	}
	else if (!bAttacking && !bDodging && Now - LastStaminaSpendTime >= StaminaRegenDelaySeconds)
	{
		const float Rate = StaminaRegenPerSecond * (bBlocking ? 0.3f : 1.f);
		Regen(UShadowGodsCoreAttributeSet::GetStaminaAttribute(), CoreAttributes->GetStamina(), CoreAttributes->GetMaxStamina(), Rate * DeltaSeconds);
	}

	if (Now - LastPoiseDamageTime >= PoiseRegenDelaySeconds)
	{
		Regen(UShadowGodsCoreAttributeSet::GetPoiseAttribute(), CoreAttributes->GetPoise(), CoreAttributes->GetMaxPoise(), PoiseRegenPerSecond * DeltaSeconds);
	}

	Regen(UShadowGodsCoreAttributeSet::GetManaAttribute(), CoreAttributes->GetMana(), CoreAttributes->GetMaxMana(), ManaRegenPerSecond * DeltaSeconds);
}

void AShadowGodsCharacterBase::TickMovementSpeed()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement || !CoreAttributes)
	{
		return;
	}

	float Multiplier = FMath::Clamp(CoreAttributes->GetMoveSpeedMultiplier(), 0.3f, 2.5f);
	if (HasGameplayTag(ShadowGodsGameplayTags::State_Staggered))
	{
		Multiplier *= 0.1f;
	}
	else if (HasGameplayTag(ShadowGodsGameplayTags::State_Attacking))
	{
		Multiplier *= 0.3f;
	}
	else if (HasGameplayTag(ShadowGodsGameplayTags::State_Blocking))
	{
		Multiplier *= 0.5f;
	}
	else if (IsSprinting())
	{
		Multiplier *= SprintSpeedMultiplier;
	}

	Multiplier *= AISpeedMultiplier;
	Movement->MaxWalkSpeed = BaseWalkSpeed * Multiplier;
	Movement->MaxFlySpeed = BaseWalkSpeed * 1.2f * Multiplier;
}

void AShadowGodsCharacterBase::SetupPlaceholderMaterials()
{
	if (BodyMesh)
	{
		BodyMaterial = BodyMesh->CreateDynamicMaterialInstance(0);
		if (HeadMesh && BodyMaterial)
		{
			HeadMesh->SetMaterial(0, BodyMaterial);
		}
	}
	if (WeaponMesh)
	{
		WeaponMaterial = WeaponMesh->CreateDynamicMaterialInstance(0);
	}
	SetBodyColor(BodyColor);
	if (WeaponMaterial)
	{
		WeaponMaterial->SetVectorParameterValue(ShadowGodsCharacterVisuals::ColorParameter, WeaponColor);
	}
}

void AShadowGodsCharacterBase::SetBodyColor(const FLinearColor& NewColor)
{
	CurrentBodyColor = NewColor;
	if (BodyMaterial)
	{
		BodyMaterial->SetVectorParameterValue(ShadowGodsCharacterVisuals::ColorParameter, NewColor);
	}
}

void AShadowGodsCharacterBase::TickVisuals()
{
	if (!WeaponMesh || !BodyMesh)
	{
		return;
	}

	// Dressed by the art layer: the placeholder shapes step aside.
	if (ArtComponent && ArtComponent->IsDressed())
	{
		if (BodyMesh->IsVisible())
		{
			BodyMesh->SetVisibility(false);
			HeadMesh->SetVisibility(false);
			WeaponMesh->SetVisibility(false);
		}
		return;
	}

	if (IsDead())
	{
		// Lie the body down so corpses read as corpses in screenshots and playtests.
		BodyMesh->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
		BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -70.f));
		HeadMesh->SetRelativeLocation(FVector(0.f, 80.f, -70.f));
		WeaponMesh->SetVisibility(false);
		return;
	}

	BodyMesh->SetRelativeRotation(FRotator::ZeroRotator);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -21.f));
	HeadMesh->SetRelativeLocation(FVector(10.f, 0.f, 76.f));
	WeaponMesh->SetVisibility(true);

	// Telegraph: the weapon rises and glows during an attack wind-up, swings down on release.
	FRotator WeaponRotation = FRotator::ZeroRotator;
	FVector WeaponLocation(45.f, 38.f, 10.f);
	FLinearColor Tint = WeaponColor;

	if (IsWindingUpAttack())
	{
		WeaponRotation = FRotator(65.f, 0.f, 0.f);
		WeaponLocation = FVector(10.f, 38.f, 60.f);
		Tint = FLinearColor(1.f, 0.35f, 0.05f);
	}
	else if (HasGameplayTag(ShadowGodsGameplayTags::State_Attacking))
	{
		WeaponRotation = FRotator(-25.f, -20.f, 0.f);
	}
	else if (HasGameplayTag(ShadowGodsGameplayTags::State_Blocking))
	{
		WeaponRotation = FRotator(0.f, 90.f, 90.f);
		WeaponLocation = FVector(55.f, 0.f, 20.f);
		Tint = FLinearColor(0.3f, 0.5f, 1.f);
	}

	if (HasGameplayTag(ShadowGodsGameplayTags::State_Invulnerable))
	{
		Tint = FLinearColor(1.f, 1.f, 1.f);
	}

	WeaponMesh->SetRelativeRotation(WeaponRotation);
	WeaponMesh->SetRelativeLocation(WeaponLocation);
	if (WeaponMaterial)
	{
		WeaponMaterial->SetVectorParameterValue(ShadowGodsCharacterVisuals::ColorParameter, Tint);
	}

	if (BodyMaterial)
	{
		// A brief white flash on every hit taken (from replicated health, so clients see it too).
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		const float Health = GetHealth();
		if (LastVisualHealth >= 0.f && Health < LastVisualHealth - 0.5f)
		{
			HitFlashUntil = Now + 0.12;
		}
		LastVisualHealth = Health;

		const bool bStaggered = HasGameplayTag(ShadowGodsGameplayTags::State_Staggered);
		FLinearColor Color = bStaggered ? FLinearColor(1.f, 1.f, 0.2f) : CurrentBodyColor;
		if (Now < HitFlashUntil)
		{
			Color = FLinearColor(1.f, 1.f, 1.f);
		}
		BodyMaterial->SetVectorParameterValue(ShadowGodsCharacterVisuals::ColorParameter, Color);
	}
}
