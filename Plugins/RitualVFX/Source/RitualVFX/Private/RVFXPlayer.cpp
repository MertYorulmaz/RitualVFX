#include "RVFXPlayer.h"
#include "UObject/UObjectIterator.h"
#include "RVFXSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

/** Measuring only: layers named here (comma separated, a star at the end matches the rest; World = the screen pass) are not shown, so that the price of one layer can be read. */
static TAutoConsoleVariable<FString> CVarRVFXSkip(TEXT("rvfx.Skip"), TEXT(""), TEXT("Layers that are not shown, for measuring."));
static bool RVFXSkips(const FString& List, const FString& Name)
{
	if (List.IsEmpty()) return false; TArray<FString> Parts; List.ParseIntoArray(Parts, TEXT(","));
	for (const FString& P : Parts) if (P.EndsWith(TEXT("*")) ? Name.StartsWith(P.LeftChop(1)) : P == Name) return true;
	return false;
}

namespace RVFX
{
	static const TSet<FName>& Reserved()
	{
		static const TSet<FName> Names = {"X","Y","Z","Pitch","Yaw","Roll","S","SX","SY","SZ","Light","Radius","Volume"};
		return Names;
	}
	static float Curve(const FRVFXLayer& L, const TCHAR* Name, float T, float Default)
	{
		const FRuntimeFloatCurve* C = L.Curves.Find(FName(Name));
		return C ? ARVFXPlayer::Eval(*C, T, Default) : Default;
	}
}

float ARVFXPlayer::Eval(const FRuntimeFloatCurve& Curve, float T, float Default)
{
	const FRichCurve* Rich = Curve.GetRichCurveConst();
	return Rich && Rich->GetNumKeys() ? Rich->Eval(T) : Default;
}

float URVFXEffect::Advance(float T, float Delta, float ChannelRate) const
{
	constexpr int32 Steps = 24;
	for (int32 i = 0; i < Steps; ++i) T += Delta / Steps * FMath::Max(0.f, ARVFXPlayer::Eval(Rate, T, 1.f)) * (T >= Channel.X && T < Channel.Y ? ChannelRate : 1.f);
	return T;
}

ARVFXPlayer::ARVFXPlayer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
	SetReplicates(false);
	SetCanBeDamaged(false);
}

FTransform ARVFXPlayer::AnchorTransform(ERVFXAnchor Anchor) const
{
	const FVector From = Cue.Origin.GetLocation();
	const FVector Flat = FVector(Cue.Target - From).GetSafeNormal2D();
	const FQuat Facing = Flat.IsNearlyZero() ? Cue.Origin.GetRotation() : Flat.ToOrientationQuat();
	const FVector Scale(Cue.Scale);
	switch (Anchor)
	{
	case ERVFXAnchor::Target: return FTransform(Facing, Cue.Target, Scale);
	case ERVFXAnchor::Path:
	{
		const float Distance = FVector::Dist(From, Cue.Target);
		return FTransform(FVector(Cue.Target - From).ToOrientationQuat(), From, FVector(Distance / FMath::Max(1.f, Effect->AuthoredDistance), Cue.Scale, Cue.Scale));
	}
	case ERVFXAnchor::Attach:
		if (AttachTo.IsValid())
		{
			FTransform S = AttachTo->GetSocketTransform(Cue.AttachSocket);
			S.SetScale3D(Scale);
			return S;
		}
		[[fallthrough]];
	case ERVFXAnchor::Body:
		if (const AActor* A = Cue.Instigator) { const APawn* P = Cast<APawn>(A); return FTransform(FRotator(0, A->GetActorRotation().Yaw, 0), P ? P->GetNavAgentLocation() : A->GetActorLocation(), Scale); }
		[[fallthrough]];
	default: return FTransform(Facing, From, Scale);
	}
}

void ARVFXPlayer::Build()
{
	if (BuiltFor == Effect) return;
	for (USceneComponent* C : Owned) if (C) C->DestroyComponent();
	Owned.Reset(); OwnedMids.Reset(); Runtime.Reset(); ScreenMid = nullptr; WorldMid = nullptr;
	if (Post) { Post->DestroyComponent(); Post = nullptr; }

	auto MakeMid = [this](UMaterialInterface* Base, const FRVFXLayer& L, FRuntime& R) -> UMaterialInstanceDynamic*
	{
		if (!Base) return nullptr;
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
		for (const auto& It : L.Scalars) Mid->SetScalarParameterValue(It.Key, It.Value);
		for (const auto& It : L.Colors) Mid->SetVectorParameterValue(It.Key, It.Value);
		for (const auto& It : L.Textures) if (It.Value) Mid->SetTextureParameterValue(It.Key, It.Value);
		OwnedMids.Add(Mid); R.Mids.Add(Mid);
		return Mid;
	};
	for (const FRVFXLayer& L : Effect->Layers)
	{
		FRuntime R; USceneComponent* Made = nullptr;
		if (L.Type == ERVFXLayerType::Mesh && L.Mesh)
		{
			UStaticMeshComponent* C;
			if (L.Instances.Num())
			{
				UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
				I->SetStaticMesh(L.Mesh); I->SetNumCustomDataFloats(4);
				for (const FRVFXInstance& It : L.Instances)
				{
					const int32 Index = I->AddInstance(It.Transform);
					const float Data[4] = {It.Custom.X, It.Custom.Y, It.Custom.Z, It.Custom.W};
					I->SetCustomData(Index, MakeArrayView(Data, 4));
				}
				C = I;
			}
			else { C = NewObject<UStaticMeshComponent>(this); C->SetStaticMesh(L.Mesh); }
			C->SetMobility(EComponentMobility::Movable);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetGenerateOverlapEvents(false); C->SetCanEverAffectNavigation(false);
			C->SetCastShadow(L.bCastShadow); C->bReceivesDecals = false;
			C->bAffectDistanceFieldLighting = false; C->bAffectDynamicIndirectLighting = L.bCastShadow;
			C->TranslucencySortPriority = L.SortPriority; const float* Bounds = L.Scalars.Find(TEXT("BoundsScale")); C->BoundsScale = Bounds ? *Bounds : 1.6f; // meshes whose vertices travel far ask for more
			for (int32 i = 0; i < C->GetNumMaterials(); ++i)
			{
				UMaterialInterface* Base = L.Materials.IsValidIndex(i) ? L.Materials[i].Get() : (L.Materials.Num() ? L.Materials.Last().Get() : C->GetMaterial(i));
				if (UMaterialInstanceDynamic* Mid = MakeMid(Base, L, R)) C->SetMaterial(i, Mid);
			}
			Made = C;
		}
		else if (L.Type == ERVFXLayerType::Niagara && L.Niagara)
		{
			UNiagaraComponent* C = NewObject<UNiagaraComponent>(this);
			C->SetAutoActivate(false); C->SetAsset(L.Niagara); C->TranslucencySortPriority = L.SortPriority; C->SetCastShadow(L.bCastShadow);
			Made = C;
		}
		else if (L.Type == ERVFXLayerType::Light)
		{
			UPointLightComponent* C = NewObject<UPointLightComponent>(this);
			C->SetMobility(EComponentMobility::Movable); C->SetIntensityUnits(ELightUnits::Candelas);
			C->SetCastShadows(L.bCastShadow); C->SetIntensity(0.f); C->SetSourceRadius(24.f);
			if (const FLinearColor* Color = L.Colors.Find("Color")) C->SetLightColor(*Color);
			Made = C;
		}
		else if (L.Type == ERVFXLayerType::Sun)
		{
			// Lets a world-scale effect relight the scene without touching the level's own lights.
			UDirectionalLightComponent* C = NewObject<UDirectionalLightComponent>(this);
			C->SetMobility(EComponentMobility::Movable); C->SetIntensity(0.f); C->SetCastShadows(L.bCastShadow); C->SetAtmosphereSunLight(false); C->SetDynamicShadowDistanceMovableLight(9000.f);
			if (const FLinearColor* Color = L.Colors.Find("Color")) C->SetLightColor(*Color);
			Made = C;
		}
		else if (L.Type == ERVFXLayerType::Decal && L.Materials.Num())
		{
			UDecalComponent* C = NewObject<UDecalComponent>(this);
			C->DecalSize = L.DecalSize; C->SortOrder = L.SortPriority; C->SetFadeScreenSize(0.002f);
			if (UMaterialInstanceDynamic* Mid = MakeMid(L.Materials[0], L, R)) C->SetDecalMaterial(Mid);
			Made = C;
		}
		else if ((L.Type == ERVFXLayerType::Overlay || L.Type == ERVFXLayerType::Ghost) && L.Materials.Num()) MakeMid(L.Materials[0], L, R);
		if (Made)
		{
			Made->SetupAttachment(RootComponent); Made->SetUsingAbsoluteLocation(true); Made->SetUsingAbsoluteRotation(true); Made->SetUsingAbsoluteScale(true);
			Made->RegisterComponent(); Made->SetVisibility(false);
		}
		R.Component = Made; Owned.Add(Made); Runtime.Add(MoveTemp(R));
	}
	if (Effect->ScreenMaterial || Effect->WorldMaterial || Effect->ScreenCurves.Num())
	{
		Post = NewObject<UPostProcessComponent>(this);
		Post->bUnbound = true; Post->BlendWeight = 0.f; Post->Priority = 50.f; Post->SetupAttachment(RootComponent); Post->RegisterComponent();
		if (Effect->ScreenMaterial)
		{
			ScreenMid = UMaterialInstanceDynamic::Create(Effect->ScreenMaterial, this);
			Post->Settings.AddBlendable(ScreenMid, 1.f);
		}
		if (Effect->WorldMaterial) WorldMid = UMaterialInstanceDynamic::Create(Effect->WorldMaterial, this);
	}
	BuiltFor = Effect;
}

void ARVFXPlayer::Play(URVFXEffect* InEffect, const FRVFXCue& InCue, ERVFXTier InTier, bool bInReduceFlash)
{
	Effect = InEffect; Cue = InCue; Tier = InTier; bReduceFlash = bInReduceFlash;
	AttachTo = nullptr;
	if (Cue.Instigator)
	{
		TArray<USceneComponent*> Parts; Cue.Instigator->GetComponents(Parts);
		for (USceneComponent* C : Parts) if (C->ComponentHasTag(Cue.AttachTag)) { AttachTo = C; break; }
		if (!AttachTo.IsValid()) AttachTo = Cue.Instigator->GetRootComponent();
	}
	Time = FMath::Max(0.f, Cue.StartOffset); Fade = 1.f; bCancelled = false; bPlaying = true; Aim = Cue.Target; Drift = FVector::ZeroVector; bSteered = false; SweepFrom = -1.f;
	SetActorTransform(FTransform(Cue.Origin.GetRotation(), Cue.Origin.GetLocation()));
	Build();
	for (FRuntime& R : Runtime) { R.bLive = false; R.bHunting = false; R.bLocked = false; }
	SetActorTickEnabled(true);
	Chase(0.f); Evaluate(Time);
}

void ARVFXPlayer::Cancel()
{
	if (!bPlaying || Time >= Effect->CommitTime) return;
	// A broken ritual sputters out over a moment; ordinary wind-ups vanish within 0.2 s.
	for (FVoice& V : Voices) if (V.Component.IsValid()) V.Component->FadeOut(.45f, 0.f);
	bCancelled = true; FadeTime = Effect->IsChannelled() && Time > Effect->Channel.X ? .9f : .18f;
}
void ARVFXPlayer::Release()
{
	if (!bPlaying || bCancelled || SweepFrom >= 0.f || !Effect->IsChannelled() || Time >= float(Effect->Channel.Y)) return;
	if (bSteered) SweepFrom = Time; else Time = Effect->Channel.Y;
}
void ARVFXPlayer::SteerTo(const FVector& WorldTarget) { Aim = WorldTarget; bSteered = true; }
float ARVFXPlayer::GetChannelAlpha() const { return Effect && Effect->IsChannelled() ? FMath::Clamp((Time - Effect->Channel.X) / (Effect->Channel.Y - Effect->Channel.X), 0.f, 1.f) : 1.f; }

void ARVFXPlayer::Stop()
{
	// Tails ring out after a natural end; anything held or cut short is faded.
	const bool bNatural = Effect && Time >= Effect->Duration - .05f; for (FVoice& V : Voices) if (V.Component.IsValid() && (V.bHeld || !bNatural)) V.Component->FadeOut(.2f, 0.f); Voices.Reset();
	bPlaying = false; SetActorTickEnabled(false); for (FRuntime& R : Runtime) Undress(R);
	for (USceneComponent* C : Owned) if (C)
	{
		if (UNiagaraComponent* N = Cast<UNiagaraComponent>(C)) N->DeactivateImmediate();
		C->SetVisibility(false);
	}
	if (Post) Post->BlendWeight = 0.f;
}

void ARVFXPlayer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bPlaying) return;
	const bool bSweep = SweepFrom >= 0.f && Time < float(Effect->Channel.Y); // the window is stored in doubles, the clock is a float: compared as they are, it never arrives
	const float Next = bSweep ? FMath::Min(float(Effect->Channel.Y), Time + DeltaSeconds * float(Effect->Channel.Y - SweepFrom) / ReleaseSweep) : Effect->Advance(Time, DeltaSeconds * FMath::Max(.05f, Cue.PlayRate), Cue.ChannelDuration > 0.f && Effect->IsChannelled() ? float(Effect->Channel.Y - Effect->Channel.X) / Cue.ChannelDuration : 1.f), Rate = bSweep ? 1.f : DeltaSeconds > 0.f ? (Next - Time) / DeltaSeconds : 1.f;
	Time = Next;
	if (bSteered && DeltaSeconds > 0.f)
	{
		// Heavy things do not turn on the spot: position eases after the aim, and the lean eases after the speed.
		const FVector Before = Cue.Target; Cue.Target = FMath::VInterpTo(Cue.Target, Aim, DeltaSeconds, Effect->SteerSpeed);
		Drift = FMath::VInterpTo(Drift, (Cue.Target - Before) / DeltaSeconds, DeltaSeconds, 2.6f);
		for (FVoice& V : Voices) if (V.bHeld && V.Component.IsValid()) V.Component->SetWorldLocation(Cue.Target);
	}
	if (bCancelled) Fade -= DeltaSeconds / FadeTime;
	if (Time >= Effect->Duration || Fade <= 0.f) { Stop(); return; }
	for (USceneComponent* C : Owned) if (UNiagaraComponent* N = Cast<UNiagaraComponent>(C)) N->SetCustomTimeDilation(FMath::Max(.02f, Rate));
	Chase(DeltaSeconds); Evaluate(Time);
}

// Hunters: a mesh layer with the scalar "Lag" (seconds) follows the aim on its own, later than its neighbours, and hands the place to its material as W_Aim.
// Its curve "Lock" above one half means it has made up its mind: a blow that has begun can be dodged. "AimBody" = 1 follows the instigator instead of the aim.
void ARVFXPlayer::Chase(float DeltaSeconds)
{
	for (int32 Index = 0; Index < Runtime.Num(); ++Index)
	{
		FRuntime& R = Runtime[Index]; const FRVFXLayer& L = Effect->Layers[Index]; const float* Lag = L.Scalars.Find(TEXT("Lag")); if (!Lag) continue;
		const float* OnBody = L.Scalars.Find(TEXT("AimBody")); const FVector Prey = OnBody && *OnBody > .5f ? AnchorTransform(ERVFXAnchor::Body).GetLocation() : bSteered ? Aim : Cue.Target;
		if (!R.bHunting) { R.Hunt = Prey; R.bHunting = true; }
		else if (RVFX::Curve(L, TEXT("Lock"), Time, 0.f) < .5f) R.Hunt = FMath::VInterpTo(R.Hunt, Prey, DeltaSeconds, 1.f / FMath::Max(.02f, *Lag));
		for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Weak : R.Mids) if (UMaterialInstanceDynamic* Mid = Weak.Get()) Mid->SetVectorParameterValue("W_Aim", FLinearColor(R.Hunt.X, R.Hunt.Y, R.Hunt.Z, Cue.Scale));
	}
}

void ARVFXPlayer::Undress(FRuntime& R)
{
	// Two effects may dress the same body and end in any order. Whoever put its layer on top of ours remembers ours: hand it what we found instead, so that nothing of us comes back later.
	UMaterialInterface* Ours = R.Mids.Num() ? R.Mids[0].Get() : nullptr;
	if (Ours) for (auto& It : R.Worn) if (UMeshComponent* M = It.Key.Get())
	{
		if (M->GetOverlayMaterial() == Ours) { M->SetOverlayMaterial(It.Value.Get()); continue; }
		for (TObjectIterator<ARVFXPlayer> P; P; ++P) for (FRuntime& Other : P->Runtime) for (auto& Worn : Other.Worn) if (Worn.Key == It.Key && Worn.Value.Get() == Ours) Worn.Value = It.Value;
	}
	R.Worn.Reset();
	for (const TWeakObjectPtr<UMeshComponent>& G : R.Ghosts) if (UMeshComponent* M = G.Get()) M->DestroyComponent();
	R.Ghosts.Reset();
}

void ARVFXPlayer::Raise(FRuntime& R, const FRVFXLayer& L)
{
	AActor* Who = Cue.Instigator; UMaterialInstanceDynamic* Mid = R.Mids.Num() ? R.Mids[0].Get() : nullptr; if (!Who || !Mid) return;
	Shades.RemoveAll([](const TObjectPtr<UMeshComponent>& M) { return !IsValid(M); });
	const FTransform A = AnchorTransform(L.Anchor); const FVector Shift = A.TransformPosition(L.Location) - A.GetLocation(); R.GhostAt = AnchorTransform(ERVFXAnchor::Body).GetLocation() + Shift;
	TArray<UMeshComponent*> Meshes; Who->GetComponents(Meshes);
	for (UMeshComponent* M : Meshes)
	{
		if (!M->IsVisible() || M->ComponentHasTag("RVFXNoOverlay") || M->ComponentHasTag("RVFXNoGhost")) continue;
		UMeshComponent* G = nullptr; UPoseableMeshComponent* Pose = nullptr;
		if (USkinnedMeshComponent* Skin = Cast<USkinnedMeshComponent>(M)) { if (!Skin->GetSkinnedAsset()) continue; Pose = NewObject<UPoseableMeshComponent>(this); Pose->SetSkinnedAssetAndUpdate(Skin->GetSkinnedAsset()); G = Pose; }
		else if (UStaticMeshComponent* Still = Cast<UStaticMeshComponent>(M)) { if (!Still->GetStaticMesh()) continue; UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(this); S->SetMobility(EComponentMobility::Movable); S->SetStaticMesh(Still->GetStaticMesh()); G = S; }
		if (!G) continue;
		G->SetCollisionEnabled(ECollisionEnabled::NoCollision); G->SetCastShadow(false); G->bReceivesDecals = false; G->SetTranslucentSortPriority(L.SortPriority);
		G->SetupAttachment(RootComponent); G->SetUsingAbsoluteLocation(true); G->SetUsingAbsoluteRotation(true); G->SetUsingAbsoluteScale(true); G->RegisterComponent();
		FTransform At = M->GetComponentTransform(); At.AddToTranslation(Shift); G->SetWorldTransform(At);
		if (Pose)
		{
			if (const UPoseableMeshComponent* From = Cast<UPoseableMeshComponent>(M)) { Pose->BoneSpaceTransforms = From->BoneSpaceTransforms; Pose->MarkRefreshTransformDirty(); }
			else if (USkeletalMeshComponent* Living = Cast<USkeletalMeshComponent>(M)) Pose->CopyPoseFromSkeletalComponent(Living);
			Pose->RefreshBoneTransforms();
		}
		for (int32 i = 0; i < G->GetNumMaterials(); ++i) G->SetMaterial(i, Mid);
		G->SetOverlayMaterialMaxDrawDistance(1); // an ink outline kept by the mesh itself would stay behind as a brown body. One centimetre, not -1: the cached draw path of skeletal meshes does not listen to a negative distance
		R.Ghosts.Add(G); Shades.Add(G);
	}
}

void ARVFXPlayer::Evaluate(float T)
{
	const bool bLowTier = Tier == ERVFXTier::Low; const FString Skip = CVarRVFXSkip.GetValueOnGameThread();
	auto Drive = [&](const FRuntime& R, const FRVFXLayer& L)
	{
		const float Age = (T - L.Start) / FMath::Max(.001f, L.End - L.Start);
		const bool bBlend = SweepFrom >= 0.f && T < float(Effect->Channel.Y) && L.Scalars.Contains(TEXT("Lag")); const float Way = bBlend ? FMath::SmoothStep(0.f, 1.f, (T - SweepFrom) / FMath::Max(.01f, float(Effect->Channel.Y) - SweepFrom)) : 0.f; // a hunter goes home from where it is; it does not act out in a fifth of a second what it never got to do
		for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Weak : R.Mids) if (UMaterialInstanceDynamic* Mid = Weak.Get())
		{
			Mid->SetScalarParameterValue("FXTime", T); Mid->SetScalarParameterValue("FXAge", Age);
			Mid->SetScalarParameterValue("FXFade", Fade); Mid->SetScalarParameterValue("FXIntensity", Cue.Intensity);
			Mid->SetScalarParameterValue("FXSeed", float(Cue.Seed % 64)); if (bSteered) Mid->SetVectorParameterValue("W_Drift", FLinearColor(Drift.X, Drift.Y, 0.f, 0.f));
			Mid->SetScalarParameterValue("TierScale", Tier == ERVFXTier::Epic ? 1.f : Tier == ERVFXTier::High ? .8f : .6f);
			for (const auto& It : L.Curves) if (!RVFX::Reserved().Contains(It.Key)) Mid->SetScalarParameterValue(It.Key, bBlend ? FMath::Lerp(Eval(It.Value, SweepFrom, 0.f), Eval(It.Value, float(Effect->Channel.Y), 0.f), Way) : Eval(It.Value, T, 0.f));
		}
	};
	for (int32 Index = 0; Index < Runtime.Num(); ++Index)
	{
		FRuntime& R = Runtime[Index]; const FRVFXLayer& L = Effect->Layers[Index];
		USceneComponent* C = R.Component.Get();
		const bool bWant = T >= L.Start && T < L.End && L.MinTier <= Tier && !RVFXSkips(Skip, L.Name.ToString()) && !(L.bFlash && bReduceFlash) && !(SweepFrom >= 0.f && L.Start > SweepFrom && L.Start < float(Effect->Channel.Y)); // what was never reached is not played on the way out
		const bool bEnter = bWant && !R.bLive;
		// One blow out of many: until LockAt it goes with the aim, then its place is decided, even if the layer itself only appears later. What has landed stays where it landed.
		if (const float* LockAt = L.Scalars.Find(TEXT("LockAt")); LockAt && !R.bLocked && T >= *LockAt) { R.Frozen = AnchorTransform(L.Anchor); R.bLocked = true; }
		if (bEnter)
		{
			if (!R.bLocked) R.Frozen = AnchorTransform(L.Anchor);
			if (L.Type == ERVFXLayerType::Sound && L.Sound)
			{
				const float Volume = RVFX::Curve(L, TEXT("Volume"), T, 1.f); const float Late = T - L.Start;
				const auto Vary = [this](float Lo, float Hi) { return Effect->Duration <= 3.f ? FMath::FRandRange(Lo, Hi) : 1.f; }; // what is heard again and again must not be the same twice; the great abilities stay in their key
				if (UAudioComponent* A = UGameplayStatics::SpawnSoundAtLocation(this, L.Sound, R.Frozen.TransformPosition(L.Location), FRotator::ZeroRotator, Volume * Vary(.90f, 1.04f), Vary(.955f, 1.045f), L.bFollow || Late > .08f ? FMath::Max(0.f, Late) : 0.f))
				{
					Voices.RemoveAll([](const FVoice& V) { return !V.Component.IsValid(); }); Voices.Add({A, Index, L.bFollow});
				}
			}
		}
		const bool bLeave = !bWant && R.bLive;
		if (bLeave) for (FVoice& V : Voices) if (V.bHeld && V.Layer == Index && V.Component.IsValid()) V.Component->FadeOut(.35f, 0.f);
		R.bLive = bWant;
		if (L.Type == ERVFXLayerType::Overlay && R.Mids.Num())
		{
			if (bLeave) Undress(R);
			if (bEnter && Cue.Instigator)
			{
				TArray<UMeshComponent*> Meshes; Cue.Instigator->GetComponents(Meshes);
				for (UMeshComponent* M : Meshes) if (M->IsVisible() && !M->ComponentHasTag("RVFXNoOverlay")) { R.Worn.Add({M, M->GetOverlayMaterial()}); M->SetOverlayMaterial(R.Mids[0].Get()); }
			}
			if (bWant) { Drive(R, L); const FVector Feet = AnchorTransform(ERVFXAnchor::Body).GetLocation(); if (UMaterialInstanceDynamic* Mid = R.Mids[0].Get()) Mid->SetVectorParameterValue("W_Body", FLinearColor(Feet.X, Feet.Y, Feet.Z, Cue.Scale)); }
			continue;
		}
		if (L.Type == ERVFXLayerType::Ghost && R.Mids.Num())
		{
			if (bLeave) Undress(R);
			if (bEnter) Raise(R, L);
			if (bWant) { Drive(R, L); FVector Way = Cue.Target - Cue.Origin.GetLocation(); const float Far = Way.Size(); Way = Way.GetSafeNormal(); if (UMaterialInstanceDynamic* Mid = R.Mids[0].Get()) { Mid->SetVectorParameterValue("W_Body", FLinearColor(R.GhostAt.X, R.GhostAt.Y, R.GhostAt.Z, Cue.Scale)); Mid->SetVectorParameterValue("W_Way", FLinearColor(Way.X, Way.Y, Way.Z, Far)); } }
			continue;
		}
		if (!C) continue;
		if (bLeave)
		{
			if (UNiagaraComponent* N = Cast<UNiagaraComponent>(C)) N->Deactivate(); else C->SetVisibility(false);
		}
		if (!bWant) continue;

		const FTransform Anchor = L.bFollow && !R.bLocked ? AnchorTransform(L.Anchor) : R.Frozen;
		const float S = RVFX::Curve(L, TEXT("S"), T, 1.f);
		const FVector Scale = L.Scale * S * FVector(RVFX::Curve(L, TEXT("SX"), T, 1.f), RVFX::Curve(L, TEXT("SY"), T, 1.f), RVFX::Curve(L, TEXT("SZ"), T, 1.f));
		const FVector Offset = L.Location + FVector(RVFX::Curve(L, TEXT("X"), T, 0.f), RVFX::Curve(L, TEXT("Y"), T, 0.f), RVFX::Curve(L, TEXT("Z"), T, 0.f));
		const FRotator Turn(RVFX::Curve(L, TEXT("Pitch"), T, 0.f), RVFX::Curve(L, TEXT("Yaw"), T, 0.f), RVFX::Curve(L, TEXT("Roll"), T, 0.f));
		C->SetWorldTransform(FTransform(Turn.Quaternion() * L.Rotation.Quaternion(), Offset, Scale.ComponentMax(FVector(1e-4f))) * Anchor);

		if (UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(C))
		{
			Sun->SetIntensity(RVFX::Curve(L, TEXT("Light"), T, 0.f) * Fade); Sun->SetVisibility(true); continue;
		}
		if (UPointLightComponent* Light = Cast<UPointLightComponent>(C))
		{
			const float Noise = L.Flicker > 0.f ? 1.f + L.Flicker * FMath::PerlinNoise1D(T * 21.f + Index * 7.3f + Cue.Seed) : 1.f;
			Light->SetIntensity(RVFX::Curve(L, TEXT("Light"), T, 0.f) * Noise * Cue.Intensity * Fade * (bReduceFlash ? .45f : 1.f));
			Light->SetAttenuationRadius(RVFX::Curve(L, TEXT("Radius"), T, 1200.f) * Cue.Scale);
			Light->SetVisibility(true);
			continue;
		}
		if (UNiagaraComponent* N = Cast<UNiagaraComponent>(C))
		{
			if (bEnter)
			{
				N->SetVariableFloat("User.Seed", float((Cue.Seed * 37 + Index * 11) % 97));
				N->SetVariableFloat("User.Scale", Cue.Scale);
				N->SetVariableFloat("User.Density", Tier == ERVFXTier::Epic ? 1.f : Tier == ERVFXTier::High ? .7f : Tier == ERVFXTier::Medium ? .45f : .25f);
				for (const auto& It : L.Scalars) N->SetVariableFloat(It.Key, It.Value);
				for (const auto& It : L.Colors) N->SetVariableLinearColor(It.Key, It.Value);
				N->SetVisibility(true); N->Activate(true);
				if (T - L.Start > .1f) N->AdvanceSimulationByTime(FMath::Min(T - L.Start, 4.f), 1.f / 20.f); // late join: enough to look populated, bounded cost
			}
			for (const auto& It : L.Curves) if (!RVFX::Reserved().Contains(It.Key)) N->SetVariableFloat(It.Key, Eval(It.Value, T, 0.f));
			continue;
		}
		C->SetVisibility(true); Drive(R, L);
	}
	if (Post)
	{
		float Weight = 0.f;
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController()) if (PC->PlayerCameraManager)
		{
			const float Distance = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), Cue.Origin.GetLocation());
			Weight = 1.f - FMath::SmoothStep(Effect->ScreenRadius * .7f, Effect->ScreenRadius, Distance);
		}
		Post->BlendWeight = Weight * Fade; Post->bEnabled = Weight > 0.f;
		// The picture is torn only for the two it concerns. Decided once a frame, on every machine for its own player.
		bool bMine = Effect->ImpactReach <= 0.f || !Cue.Instigator;
		if (!bMine) if (const APlayerController* PC = GetWorld()->GetFirstPlayerController()) if (const AActor* Me = PC->GetViewTarget())
			bMine = !Me->IsA<APawn>() || Me->ActorHasTag("RVFXSpectator") /* a camera without a body: films, those who only watch */ || Me == Cue.Instigator || PC->GetPawn() == Cue.Instigator || FVector::Dist(Me->GetActorLocation(), AnchorTransform(ERVFXAnchor::Target).GetLocation()) < Effect->ImpactReach * Cue.Scale;
		for (const auto& It : Effect->ScreenCurves)
		{
			float V = Eval(It.Value, T, 0.f); FPostProcessSettings& S = Post->Settings; if (bReduceFlash && V > 0.f && (It.Key == "Exposure" || It.Key == "Flood")) V *= .3f;
			if (It.Key == "Exposure") { S.bOverride_ColorGain = true; const float G = FMath::Pow(2.f, V); S.ColorGain = FVector4(G, G, G, 1); }
			else if (It.Key == "Saturation") { S.bOverride_ColorSaturation = true; S.ColorSaturation = FVector4(V, V, V, 1); }
			else if (It.Key == "Vignette") { S.bOverride_VignetteIntensity = true; S.VignetteIntensity = V; }
			else if (It.Key == "Fringe") { S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = V; }
			else if (It.Key == "BloomIntensity") { S.bOverride_BloomIntensity = true; S.BloomIntensity = V; }
			else { if (ScreenMid) ScreenMid->SetScalarParameterValue(It.Key, It.Key == "Impact" && (bReduceFlash || !bMine) ? 0.f : V); if (WorldMid) WorldMid->SetScalarParameterValue(It.Key, V); }
		}
		if (WorldMid)
		{
			// The pass exists only inside its window, so an idle effect costs nothing.
			const URVFXSubsystem* Sub = GetWorld()->GetSubsystem<URVFXSubsystem>(); const bool bOn = (!Sub || Sub->OwnsWorldPass(this)) && T >= Effect->WorldWindow.X && T < Effect->WorldWindow.Y && Tier >= Effect->WorldTier && Weight > 0.f && !RVFXSkips(Skip, TEXT("World"));
			TArray<FWeightedBlendable>& List = Post->Settings.WeightedBlendables.Array; const int32 At = List.IndexOfByPredicate([&](const FWeightedBlendable& B) { return B.Object == WorldMid; });
			if (bOn && At == INDEX_NONE) Post->Settings.AddBlendable(WorldMid, 1.f); else if (!bOn && At != INDEX_NONE) List.RemoveAt(At);
			const FTransform X = AnchorTransform(ERVFXAnchor::Target); const FVector A = Cue.Origin.GetLocation(), B = X.TransformPosition(Effect->WorldOffset);
			WorldMid->SetVectorParameterValue("W_Origin", FLinearColor(A.X, A.Y, A.Z, Cue.Scale)); WorldMid->SetVectorParameterValue("W_Target", FLinearColor(B.X, B.Y, B.Z, Fade));
			WorldMid->SetScalarParameterValue("FXTime", T); WorldMid->SetScalarParameterValue("FXFade", Fade); WorldMid->SetScalarParameterValue("FXIntensity", Cue.Intensity); WorldMid->SetScalarParameterValue("Steps", Tier == ERVFXTier::Epic ? 1.f : Tier == ERVFXTier::High ? .7f : .45f);
		}
		if (ScreenMid)
		{
			ScreenMid->SetScalarParameterValue("FXTime", T);
			{ const FVector A = Cue.Origin.GetLocation(), B = AnchorTransform(ERVFXAnchor::Target).TransformPosition(Effect->WorldOffset); ScreenMid->SetVectorParameterValue("W_Origin", FLinearColor(A.X, A.Y, A.Z, Cue.Scale)); ScreenMid->SetVectorParameterValue("W_Target", FLinearColor(B.X, B.Y, B.Z, Fade)); }
			// The blow spreads from the projected target, not from the middle of the screen.
			const APlayerController* PC = GetWorld()->GetFirstPlayerController(); FVector2D Pixel; int32 W = 0, H = 0;
			if (PC && PC->PlayerCameraManager)
			{
				PC->GetViewportSize(W, H); const FVector Look = Cue.Target + FVector(0, 0, 260.f * Cue.Scale);
				if (W > 0 && PC->ProjectWorldLocationToScreen(Look, Pixel)) ScreenMid->SetVectorParameterValue("Focus", FLinearColor(Pixel.X / W, Pixel.Y / H, FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), Look), 0));
			}
		}
	}
}

void ARVFXPlayer::ShakeAt(FVector& OutOffset, FRotator& OutRotation, float& OutFOV) const
{
	if (!bPlaying || !Effect) return;
	for (const FRVFXShake& S : Effect->Shakes)
	{
		const float A = (Time - S.Time) / FMath::Max(.01f, S.Duration);
		if (A < 0.f || A > 1.f) continue;
		const float Envelope = FMath::Square(1.f - A) * S.Amplitude; const float P = Time * S.Frequency;
		OutOffset += FVector(FMath::PerlinNoise1D(P + 3.1f), FMath::PerlinNoise1D(P + 41.7f), FMath::PerlinNoise1D(P + 87.3f)) * Envelope;
		OutRotation += FRotator(FMath::PerlinNoise1D(P + 11.9f), FMath::PerlinNoise1D(P + 23.3f), FMath::PerlinNoise1D(P + 59.1f) * 1.4f) * Envelope * .055f;
		OutFOV += S.FOVKick * FMath::Square(1.f - A) * FMath::Min(1.f, A * 12.f);
	}
}
