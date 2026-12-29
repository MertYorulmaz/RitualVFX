#pragma once
#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"
#include "Engine/DataAsset.h"
#include "RVFXTypes.generated.h"

class UStaticMesh; class UMaterialInterface; class UNiagaraSystem; class UTexture; class USoundBase;

/** Quality tiers. A layer is skipped when its MinTier is above the active tier. */
UENUM(BlueprintType) enum class ERVFXTier : uint8 { Low, Medium, High, Epic };
UENUM(BlueprintType) enum class ERVFXLayerType : uint8 { Mesh, Niagara, Light, Decal, Sound, Sun, Overlay, Ghost };
/** Ghost: the body of Cue.Instigator as it stands when the layer begins, frozen in that pose and left behind (or set down at Location of the anchor) in the material of the layer. Skeletal, poseable and static meshes that are visible at that moment; tag RVFXNoGhost leaves one out. Hide the real body a frame AFTER the cue, not before. */
/** Overlay: worn by every mesh of Cue.Instigator while the layer lives (auras, enchantments, frozen, burning). Meshes tagged RVFXNoOverlay are left alone; whatever overlay a mesh had comes back afterwards. */
/** Frame a layer lives in. Path = origin frame, X stretched so that 1 unit of authored X = distance/AuthoredDistance. */
UENUM(BlueprintType) enum class ERVFXAnchor : uint8 { Origin, Target, Attach, Path, Body };
/** Body: the feet of Cue.Instigator, upright, facing where it faces. */
UENUM(BlueprintType) enum class ERVFXFieldKind : uint8 { Push, Frost, Scorch, Dawn };

/** One replicable event. Everything visible is derived from it; nothing else has to be sent over the network. */
USTRUCT(BlueprintType)
struct RITUALVFX_API FRVFXCue
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") FName EffectId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") FTransform Origin;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") FVector Target = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") FName Surface;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") FName Element;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") float Intensity = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") float Scale = 1.f;
	/** >1 plays faster. Lets gameplay fit the effect to an ability duration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") float PlayRate = 1.f;
	/** Seconds the channel should last for this cast (0 = as authored). Only the channel window is stretched, wind-up and release keep their timing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") float ChannelDuration = 0.f;
	/** Late joiners pass the elapsed server time here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") float StartOffset = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") int32 Seed = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") uint8 Team = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") TObjectPtr<AActor> Instigator = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") FName AttachTag;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cue") FName AttachSocket;
};

USTRUCT(BlueprintType)
struct FRVFXInstance
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category="Instance") FTransform Transform;
	/** x delay, y random, z,w free. Read in materials through PerInstanceCustomData. */
	UPROPERTY(EditAnywhere, Category="Instance") FVector4f Custom = FVector4f(0,0,0,0);
};

USTRUCT(BlueprintType)
struct FRVFXLayer
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category="Layer") FName Name;
	UPROPERTY(EditAnywhere, Category="Layer") ERVFXLayerType Type = ERVFXLayerType::Mesh;
	UPROPERTY(EditAnywhere, Category="Layer") ERVFXAnchor Anchor = ERVFXAnchor::Origin;
	/** Visuals: re-evaluate the anchor every frame. Sounds: the layer owns the sound and fades it out at End (channel beds). */
	UPROPERTY(EditAnywhere, Category="Layer") bool bFollow = false;
	UPROPERTY(EditAnywhere, Category="Layer") float Start = 0.f;
	UPROPERTY(EditAnywhere, Category="Layer") float End = 1.f;
	UPROPERTY(EditAnywhere, Category="Layer") ERVFXTier MinTier = ERVFXTier::Low;
	/** Dropped when flashes are reduced for accessibility. */
	UPROPERTY(EditAnywhere, Category="Layer") bool bFlash = false;
	UPROPERTY(EditAnywhere, Category="Layer") bool bCastShadow = false;
	UPROPERTY(EditAnywhere, Category="Layer") int32 SortPriority = 0;

	UPROPERTY(EditAnywhere, Category="Assets") TObjectPtr<UStaticMesh> Mesh;
	UPROPERTY(EditAnywhere, Category="Assets") TArray<TObjectPtr<UMaterialInterface>> Materials;
	UPROPERTY(EditAnywhere, Category="Assets") TObjectPtr<UNiagaraSystem> Niagara;
	UPROPERTY(EditAnywhere, Category="Assets") TObjectPtr<USoundBase> Sound;

	UPROPERTY(EditAnywhere, Category="Transform") FVector Location = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category="Transform") FRotator Rotation = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, Category="Transform") FVector Scale = FVector::OneVector;
	/** Decal: half extents. */
	UPROPERTY(EditAnywhere, Category="Transform") FVector DecalSize = FVector(200);
	UPROPERTY(EditAnywhere, Category="Transform") TArray<FRVFXInstance> Instances;

	/** Effect-time curves. X Y Z Pitch Yaw Roll S SX SY SZ Light Radius Volume are reserved, anything else is a material scalar or Niagara User float. */
	UPROPERTY(EditAnywhere, Category="Animation") TMap<FName, FRuntimeFloatCurve> Curves;
	UPROPERTY(EditAnywhere, Category="Animation") TMap<FName, float> Scalars;
	UPROPERTY(EditAnywhere, Category="Animation") TMap<FName, FLinearColor> Colors;
	UPROPERTY(EditAnywhere, Category="Animation") TMap<FName, TObjectPtr<UTexture>> Textures;
	UPROPERTY(EditAnywhere, Category="Animation") float Flicker = 0.f;
};

/** Surface response volume: a capsule from Location to EndLocation whose front travels outwards. */
USTRUCT(BlueprintType)
struct FRVFXField
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category="Field") ERVFXFieldKind Kind = ERVFXFieldKind::Push;
	UPROPERTY(EditAnywhere, Category="Field") ERVFXAnchor Anchor = ERVFXAnchor::Origin;
	UPROPERTY(EditAnywhere, Category="Field") float Start = 0.f;
	UPROPERTY(EditAnywhere, Category="Field") float End = 1.f;
	UPROPERTY(EditAnywhere, Category="Field") FVector Location = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category="Field") FVector EndLocation = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category="Field") FRuntimeFloatCurve Radius;
	UPROPERTY(EditAnywhere, Category="Field") FRuntimeFloatCurve Strength;
};

USTRUCT(BlueprintType)
struct FRVFXShake
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category="Shake") float Time = 0.f;
	UPROPERTY(EditAnywhere, Category="Shake") float Duration = .5f;
	UPROPERTY(EditAnywhere, Category="Shake") float Amplitude = 10.f;
	UPROPERTY(EditAnywhere, Category="Shake") float Frequency = 18.f;
	UPROPERTY(EditAnywhere, Category="Shake") float FOVKick = 0.f;
};

UCLASS(BlueprintType)
class RITUALVFX_API URVFXEffect : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect") FName EffectId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect") float Duration = 5.f;
	/** Cancel() before this moment fades the wind-up. After it the effect plays out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect") float CommitTime = 1.f;
	/** The moment gameplay should align damage to. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect") float ImpactTime = 1.f;
	/** Channelled abilities: effect-time window that gameplay may stretch, cut short with Release() or break with Cancel(). Zero length = not channelled. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect") FVector2D Channel = FVector2D::ZeroVector;
	bool IsChannelled() const { return Channel.Y > Channel.X; }
	/** Origin-target distance the effect was authored at (Path anchor). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect") float AuthoredDistance = 1500.f;
	/** How fast the target of a steered effect follows the aim. Heavy things turn slowly, what hunts a runner has to be quick. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect") float SteerSpeed = 3.2f;
	/** Playback speed over effect time. Hit-stop lives here, not in global time dilation. */
	UPROPERTY(EditAnywhere, Category="Effect") FRuntimeFloatCurve Rate;
	UPROPERTY(EditAnywhere, Category="Effect", meta=(TitleProperty="Name")) TArray<FRVFXLayer> Layers;
	UPROPERTY(EditAnywhere, Category="Surface") TArray<FRVFXField> Fields;
	UPROPERTY(EditAnywhere, Category="Camera") TArray<FRVFXShake> Shakes;
	UPROPERTY(EditAnywhere, Category="Screen") TObjectPtr<UMaterialInterface> ScreenMaterial;
	/** Ray-marched pass over the lit HDR scene, before tonemapping: lensing, light walls, dust. Reads W_Origin, W_Target (world cm) and the screen curves. */
	UPROPERTY(EditAnywhere, Category="Screen") TObjectPtr<UMaterialInterface> WorldMaterial;
	UPROPERTY(EditAnywhere, Category="Screen") FVector2D WorldWindow = FVector2D(0, 1000);
	UPROPERTY(EditAnywhere, Category="Screen") ERVFXTier WorldTier = ERVFXTier::Medium;
	/** Added to W_Target in the target frame. */
	UPROPERTY(EditAnywhere, Category="Screen") FVector WorldOffset = FVector::ZeroVector;
	/** Exposure Saturation Vignette BloomIntensity are post settings, the rest are ScreenMaterial scalars. */
	UPROPERTY(EditAnywhere, Category="Screen") TMap<FName, FRuntimeFloatCurve> ScreenCurves;
	UPROPERTY(EditAnywhere, Category="Screen") float ScreenRadius = 6000.f;
	/** Who sees the picture torn by the blow (screen curve Impact): the caster, and whoever stands this near to the target, in cm. 0 = everybody, for the blows of a boss. A cue without an instigator shows it to everybody. */
	UPROPERTY(EditAnywhere, Category="Screen") float ImpactReach = 900.f;
	/** Lets the level's own sky take part: clouds part, spin, sink or tear. Written to every registered sky as RVS_<name> scalars / vectors, reset when nothing plays. */
	UPROPERTY(EditAnywhere, Category="Sky") TMap<FName, FRuntimeFloatCurve> SkyCurves;
	UPROPERTY(EditAnywhere, Category="Sky") TMap<FName, FLinearColor> SkyColors;
	UPROPERTY(EditAnywhere, Category="Sky") ERVFXAnchor SkyAnchor = ERVFXAnchor::Target;
	/** Advance effect time by wall time. Sub-stepped so that a frame can never jump over a hit-stop. */
	float Advance(float T, float Delta, float ChannelRate = 1.f) const;
	virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId(TEXT("RVFXEffect"), GetFName()); }
};
