#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RVFXTypes.h"
#include "RVFXPreviewActor.generated.h"

class ARVFXPlayer;

/**
 * Drop-in showcase actor: drag into any level, pick a URVFXEffect DataAsset, and press Play.
 * Supports draggable 3D target gizmo, auto-looping, companion audio, and camera shake registration.
 */
UCLASS(Blueprintable, Placeable)
class RITUALVFX_API ARVFXPreviewActor : public AActor
{
	GENERATED_BODY()
public:
	ARVFXPreviewActor();

	/** Effect DataAsset to spawn (e.g. RVFX_SevenfoldDecree, RVFX_ThousandSeals, RVFX_FireLotus). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual VFX")
	TObjectPtr<URVFXEffect> Effect = nullptr;

	/** Local offset from this actor to the spell's target point (draggable gizmo in viewport). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual VFX", meta=(MakeEditWidget=true))
	FVector TargetOffset = FVector(1200.f, 0.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual VFX", meta=(ClampMin="0.1", ClampMax="5.0"))
	float Scale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual VFX", meta=(ClampMin="0.1", ClampMax="5.0"))
	float Intensity = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual VFX")
	bool bAutoPlayOnBeginPlay = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual VFX")
	bool bLoop = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual VFX", meta=(ClampMin="0.0", EditCondition="bLoop"))
	float LoopDelay = 1.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual VFX")
	bool bPlayCompanionAudio = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual VFX")
	bool bRegisterCameraShake = true;

	UFUNCTION(BlueprintCallable, CallInEditor, Category="Ritual VFX")
	void TriggerEffect();

	UFUNCTION(BlueprintCallable, Category="Ritual VFX")
	void StopEffect();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	TWeakObjectPtr<ARVFXPlayer> ActivePlayer;
	float WaitTimer = 0.f;
};
