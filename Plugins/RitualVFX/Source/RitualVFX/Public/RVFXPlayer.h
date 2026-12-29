#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RVFXTypes.h"
#include "RVFXPlayer.generated.h"

class UMaterialInstanceDynamic; class UPostProcessComponent;

/** Plays one URVFXEffect. Pose is a pure function of effect time, so it can start late, scrub or run in slow motion. */
UCLASS(NotPlaceable, Transient)
class RITUALVFX_API ARVFXPlayer : public AActor
{
	GENERATED_BODY()
public:
	ARVFXPlayer();
	void Play(URVFXEffect* InEffect, const FRVFXCue& InCue, ERVFXTier InTier, bool bInReduceFlash);
	UFUNCTION(BlueprintCallable, Category="Ritual VFX") void Cancel();
	/** Channelled effects: go to the release. Gameplay decides when; the effect never decides it is charged.
	 *  Steered effects grow while they are held, so an early release gathers itself for ReleaseSweep seconds instead of jumping to full size. */
	UFUNCTION(BlueprintCallable, Category="Ritual VFX") void Release();
	/** Steered effects: where the caster aims now. Call it as often as you like, on every machine, with the replicated aim point; the effect leans into the turn and arrives a moment later.
	 *  Speed limits belong to gameplay. Works on layers that follow the target. Call it on the _Audio player too. */
	UFUNCTION(BlueprintCallable, Category="Ritual VFX") void SteerTo(const FVector& WorldTarget);
	/** Where the effect really is right now: hit things here, not at the aim point. */
	UFUNCTION(BlueprintPure, Category="Ritual VFX") FVector GetSteeredTarget() const { return Cue.Target; }
	/** 0..1 through the channel, 1 for effects without one. Drives nothing by itself: useful for UI and AI. */
	UFUNCTION(BlueprintPure, Category="Ritual VFX") float GetChannelAlpha() const;
	static constexpr float ReleaseSweep = .18f;
	void Stop();
	bool IsActive() const { return bPlaying; }
	float GetFade() const { return Fade; }
	float GetTime() const { return Time; }
	URVFXEffect* GetEffect() const { return Effect; }
	const FRVFXCue& GetCue() const { return Cue; }
	FTransform AnchorTransform(ERVFXAnchor Anchor) const;
	void ShakeAt(FVector& OutOffset, FRotator& OutRotation, float& OutFOV) const;
	virtual void Tick(float DeltaSeconds) override;
	static float Eval(const FRuntimeFloatCurve& Curve, float T, float Default);

private:
	void Build();
	void Evaluate(float T);
	void Chase(float DeltaSeconds);
	struct FRuntime
	{
		TWeakObjectPtr<USceneComponent> Component;
		TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Mids;
		FTransform Frozen;
		FVector Hunt = FVector::ZeroVector; bool bHunting = false; // where this one layer believes its prey is
		TArray<TPair<TWeakObjectPtr<class UMeshComponent>, TWeakObjectPtr<class UMaterialInterface>>> Worn;
		TArray<TWeakObjectPtr<class UMeshComponent>> Ghosts; FVector GhostAt = FVector::ZeroVector;
		bool bLive = false, bLocked = false; // locked: the scalar "LockAt" has passed, the place is chosen and no longer moves
	};
	static void Undress(FRuntime& R);
	void Raise(FRuntime& R, const FRVFXLayer& L); // the frozen body of a Ghost layer
	UPROPERTY() TObjectPtr<URVFXEffect> Effect;
	UPROPERTY() TObjectPtr<URVFXEffect> BuiltFor;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Owned;
	UPROPERTY() TArray<TObjectPtr<class UMeshComponent>> Shades; // keeps the frozen bodies alive as long as they stand
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> OwnedMids;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Post;
	struct FVoice { TWeakObjectPtr<class UAudioComponent> Component; int32 Layer = 0; bool bHeld = false; }; TArray<FVoice> Voices;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ScreenMid; UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WorldMid;
	UPROPERTY() FRVFXCue Cue;
	TArray<FRuntime> Runtime;
	TWeakObjectPtr<USceneComponent> AttachTo;
	ERVFXTier Tier = ERVFXTier::Epic;
	bool bReduceFlash = false, bPlaying = false, bCancelled = false;
	float Time = 0.f, Fade = 1.f, FadeTime = .18f;
	FVector Aim = FVector::ZeroVector, Drift = FVector::ZeroVector; bool bSteered = false; float SweepFrom = -1.f;
};
