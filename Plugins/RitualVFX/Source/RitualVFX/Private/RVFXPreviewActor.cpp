#include "RVFXPreviewActor.h"
#include "RVFXPlayer.h"
#include "RVFXSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

ARVFXPreviewActor::ARVFXPreviewActor()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ARVFXPreviewActor::BeginPlay()
{
	Super::BeginPlay();
	if (bRegisterCameraShake)
	{
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			if (PC->PlayerCameraManager && !PC->PlayerCameraManager->FindCameraModifierByClass(URVFXCameraModifier::StaticClass()))
			{
				PC->PlayerCameraManager->AddNewCameraModifier(URVFXCameraModifier::StaticClass());
			}
		}
	}
	if (URVFXSubsystem* Sub = GetWorld()->GetSubsystem<URVFXSubsystem>())
	{
		if (Effect)
		{
			Sub->Warm(Effect);
		}
	}
	if (bAutoPlayOnBeginPlay && Effect)
	{
		TriggerEffect();
	}
}

void ARVFXPreviewActor::TriggerEffect()
{
	UWorld* World = GetWorld();
	if (!World || !Effect) return;
	if (URVFXSubsystem* Sub = World->GetSubsystem<URVFXSubsystem>())
	{
		const FTransform Origin = GetActorTransform();
		const FVector WorldTarget = Origin.TransformPosition(TargetOffset);
		ActivePlayer = Sub->SpawnEffect(Effect, Origin, WorldTarget, Scale, Intensity, this, bPlayCompanionAudio);
		WaitTimer = 0.f;
	}
}

void ARVFXPreviewActor::StopEffect()
{
	if (ActivePlayer.IsValid())
	{
		ActivePlayer->Stop();
		ActivePlayer.Reset();
	}
}

void ARVFXPreviewActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bLoop || !Effect) return;
	if (ActivePlayer.IsValid() && ActivePlayer->IsActive())
	{
		WaitTimer = 0.f;
		return;
	}
	WaitTimer += DeltaSeconds;
	if (WaitTimer >= LoopDelay)
	{
		TriggerEffect();
	}
}
