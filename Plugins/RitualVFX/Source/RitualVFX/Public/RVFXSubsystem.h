#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Camera/CameraModifier.h"
#include "RVFXTypes.h"
#include "RVFXSubsystem.generated.h"

class ARVFXPlayer; class UMaterialInterface; class UMaterialInstanceDynamic; class UPrimitiveComponent; struct FStreamableHandle;

/** Effect id -> soft reference. Nothing loads until it is preloaded or first requested. */
UCLASS(BlueprintType)
class RITUALVFX_API URVFXLibrary : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Library") TMap<FName, TSoftObjectPtr<URVFXEffect>> Effects;
};

/** The only entry point gameplay needs. Cosmetic: never call from code that decides damage. */
UCLASS()
class RITUALVFX_API URVFXSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="Ritual VFX") void SetLibrary(URVFXLibrary* InLibrary) { Library = InLibrary; }
	UFUNCTION(BlueprintCallable, Category="Ritual VFX") void Preload(FName EffectId);
	/** Draws the effect's full-screen materials once, all but invisible, so that their first real use never shows the engine's brown stand-in. Preload does this by itself. */
	UFUNCTION(BlueprintCallable, Category="Ritual VFX") void Warm(URVFXEffect* Effect);
	UFUNCTION(BlueprintCallable, Category="Ritual VFX") ARVFXPlayer* PlayCue(const FRVFXCue& Cue);
	UFUNCTION(BlueprintCallable, Category="Ritual VFX") ARVFXPlayer* PlayEffect(URVFXEffect* Effect, const FRVFXCue& Cue);
	/** Convenience single-node spawner for Blueprints and C++. Optionally plays the matching *_Audio companion DataAsset if present. */
	UFUNCTION(BlueprintCallable, Category="Ritual VFX", meta=(AutoCreateRefTerm="Target"))
	ARVFXPlayer* SpawnEffect(URVFXEffect* Effect, const FTransform& Origin, const FVector& Target, float Scale = 1.f, float Intensity = 1.f, AActor* Instigator = nullptr, bool bPlayCompanionAudio = true);
	/** Registers dynamic materials that use RV_Field surface response parameters (RVF0_A..RVF3_K). */
	UFUNCTION(BlueprintCallable, Category="Ritual VFX") void RegisterResponder(UPrimitiveComponent* Component);
	/** 0..1: how far the world should fall silent right now. Feed it to the game's music and ambience buses. */
	UFUNCTION(BlueprintPure, Category="Ritual VFX") float GetHush() const;
	/** Sky mesh whose material exposes RVS_ parameters. */
	UFUNCTION(BlueprintCallable, Category="Ritual VFX") void RegisterSky(UPrimitiveComponent* Component);
	UFUNCTION(BlueprintCallable, Category="Ritual VFX") void StopAll();
	const TArray<TObjectPtr<ARVFXPlayer>>& GetPlayers() const { return Players; }

	UPROPERTY(BlueprintReadWrite, Category="Ritual VFX") ERVFXTier Tier = ERVFXTier::Epic;
	UPROPERTY(BlueprintReadWrite, Category="Ritual VFX") bool bReduceFlash = false;
	UPROPERTY(BlueprintReadWrite, Category="Ritual VFX") float ShakeScale = 1.f;
	/** Beyond this many live effects the farthest new one drops a tier. */
	UPROPERTY(BlueprintReadWrite, Category="Ritual VFX") int32 FullQualityBudget = 4;
	/** Full-screen world passes allowed at once. The newest effects win; the others keep every layer except lensing, dust walls and shafts. */
	UPROPERTY(BlueprintReadWrite, Category="Ritual VFX") int32 WorldPassBudget = 1;
	bool OwnsWorldPass(const ARVFXPlayer* Player) const;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(URVFXSubsystem, STATGROUP_Tickables); }
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
private:
	UPROPERTY() TObjectPtr<URVFXLibrary> Library;
	UPROPERTY() TArray<TObjectPtr<ARVFXPlayer>> Players;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Responders;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Skies; TSet<FName> SkyTouched; void UpdateSky();
	UPROPERTY() TMap<FName, TObjectPtr<URVFXEffect>> Loaded;
	TArray<TSharedPtr<FStreamableHandle>> Handles;
	bool bFieldsWereActive = false;
	UPROPERTY(Transient) TSet<TObjectPtr<UMaterialInterface>> Warmed; UPROPERTY(Transient) TObjectPtr<AActor> WarmActor; int32 WarmFrames = 0;
};

/** Adds effect shakes to any player camera: PlayerCameraManager->AddNewCameraModifier(URVFXCameraModifier::StaticClass()). */
UCLASS()
class RITUALVFX_API URVFXCameraModifier : public UCameraModifier
{
	GENERATED_BODY()
public:
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
};
