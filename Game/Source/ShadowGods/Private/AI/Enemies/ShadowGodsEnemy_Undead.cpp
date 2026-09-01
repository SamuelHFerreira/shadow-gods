#include "AI/Enemies/ShadowGodsEnemy_Undead.h"
#include "GameFramework/CharacterMovementComponent.h"

AShadowGodsEnemy_Undead::AShadowGodsEnemy_Undead()
{
	EnemyDisplayName = FText::FromString(TEXT("Undead Wight"));

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = 150.f;
	}
}
