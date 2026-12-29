#include "RVFXSubsystem.h"
#include "RVFXPlayer.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PostProcessComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/Package.h"

void URVFXSubsystem::Preload(FName EffectId)
{
	if (!Library || Loaded.Contains(EffectId)) return;
	const TSoftObjectPtr<URVFXEffect>* Soft = Library->Effects.Find(EffectId);
	if (!Soft || Soft->IsNull()) return;
	const TSoftObjectPtr<URVFXEffect> Path = *Soft;
	TWeakObjectPtr<URVFXSubsystem> Self(this);
	Handles.Add(UAssetManager::GetStreamableManager().RequestAsyncLoad(Path.ToSoftObjectPath(), FStreamableDelegate::CreateLambda([Self, EffectId, Path]()
	{
		if (Self.IsValid() && Path.Get()) { Self->Loaded.Add(EffectId, Path.Get()); Self->Warm(Path.Get()); }
	})));
}

void URVFXSubsystem::Warm(URVFXEffect* Effect)
{
	UWorld* World = GetWorld(); if (!Effect || !World || World->GetNetMode() == NM_DedicatedServer) return;
	for (UMaterialInterface* M : {Effect->ScreenMaterial.Get(), Effect->WorldMaterial.Get()})
	{
		if (!M || Warmed.Contains(M)) continue;
		if (!WarmActor)
		{
			FActorSpawnParameters P; P.ObjectFlags = RF_Transient; WarmActor = World->SpawnActor<AActor>(P); if (!WarmActor) return;
			UPostProcessComponent* Post = NewObject<UPostProcessComponent>(WarmActor); Post->bUnbound = true; Post->Priority = -100.f; Post->RegisterComponent(); WarmActor->SetRootComponent(Post);
		}
		Warmed.Add(M); if (UPostProcessComponent* Post = WarmActor->FindComponentByClass<UPostProcessComponent>()) Post->Settings.AddBlendable(M, .002f); WarmFrames = 30;
	}
}

ARVFXPlayer* URVFXSubsystem::PlayCue(const FRVFXCue& Cue)
{
	if (TObjectPtr<URVFXEffect>* Found = Loaded.Find(Cue.EffectId)) return PlayEffect(*Found, Cue);
	const TSoftObjectPtr<URVFXEffect>* Soft = Library ? Library->Effects.Find(Cue.EffectId) : nullptr;
	if (!Soft) { UE_LOG(LogTemp, Warning, TEXT("RitualVFX: unknown effect id %s"), *Cue.EffectId.ToString()); return nullptr; }
	URVFXEffect* Effect = Soft->LoadSynchronous(); // Preload() avoids this hitch
	if (Effect) Loaded.Add(Cue.EffectId, Effect);
	return PlayEffect(Effect, Cue);
}

ARVFXPlayer* URVFXSubsystem::PlayEffect(URVFXEffect* Effect, const FRVFXCue& Cue)
{
	UWorld* World = GetWorld();
	if (!Effect || !World || World->GetNetMode() == NM_DedicatedServer) return nullptr;
	int32 Active = 0; ARVFXPlayer* Free = nullptr;
	for (ARVFXPlayer* P : Players)
	{
		if (P->IsActive()) ++Active;
		else if (!Free || P->GetEffect() == Effect) Free = P;
	}
	// Prefer an idle player already built for this effect; otherwise only recycle when the pool is large.
	if (!Free || (Free->GetEffect() != Effect && Players.Num() < 12))
	{
		FActorSpawnParameters Params; Params.ObjectFlags |= RF_Transient;
		Free = World->SpawnActor<ARVFXPlayer>(Params); Players.Add(Free);
	}
	ERVFXTier Use = Tier;
	if (Active >= FullQualityBudget && Use > ERVFXTier::Low) Use = ERVFXTier(uint8(Use) - 1);
	Free->Play(Effect, Cue, Use, bReduceFlash);
	return Free;
}

ARVFXPlayer* URVFXSubsystem::SpawnEffect(URVFXEffect* Effect, const FTransform& Origin, const FVector& Target, float Scale, float Intensity, AActor* Instigator, bool bPlayCompanionAudio)
{
	if (!Effect) return nullptr;
	FRVFXCue Cue;
	Cue.EffectId = Effect->EffectId;
	Cue.Origin = Origin;
	Cue.Target = Target.IsNearlyZero() ? Origin.TransformPosition(FVector(FMath::Max(600.f, Effect->AuthoredDistance), 0.f, 0.f)) : Target;
	Cue.Scale = FMath::Max(0.05f, Scale);
	Cue.Intensity = FMath::Max(0.05f, Intensity);
	Cue.Instigator = Instigator;
	if (bPlayCompanionAudio)
	{
		const FString PkgName = Effect->GetOutermost()->GetName();
		const FString AudioName = Effect->GetName() + TEXT("_Audio");
		const FString AudioPath = FString::Printf(TEXT("%s_Audio.%s"), *PkgName, *AudioName);
		if (URVFXEffect* AudioFx = LoadObject<URVFXEffect>(nullptr, *AudioPath))
		{
			PlayEffect(AudioFx, Cue);
		}
	}
	return PlayEffect(Effect, Cue);
}

void URVFXSubsystem::RegisterResponder(UPrimitiveComponent* Component)
{
	if (!Component) return;
	for (int32 i = 0; i < Component->GetNumMaterials(); ++i)
	{
		UMaterialInterface* M = Component->GetMaterial(i); FLinearColor Dummy;
		if (!M || !M->GetVectorParameterValue(FHashedMaterialParameterInfo(FName("RVF0_A")), Dummy)) continue;
		UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(M);
		if (!Mid) { Mid = UMaterialInstanceDynamic::Create(M, this); Component->SetMaterial(i, Mid); }
		Responders.AddUnique(Mid);
	}
}

bool URVFXSubsystem::OwnsWorldPass(const ARVFXPlayer* Player) const
{
	auto Open = [](const ARVFXPlayer* P) { const URVFXEffect* E = P->GetEffect(); return P->IsActive() && E->WorldMaterial && P->GetTime() >= E->WorldWindow.X && P->GetTime() < E->WorldWindow.Y; };
	int32 Ahead = 0; bool bSeen = false;
	for (const ARVFXPlayer* P : Players) { if (P == Player) { bSeen = true; continue; } if (Open(P) && (P->GetTime() < Player->GetTime() || (P->GetTime() == Player->GetTime() && !bSeen))) ++Ahead; }
	return Ahead < WorldPassBudget;
}

float URVFXSubsystem::GetHush() const
{
	float H = 0.f; for (const ARVFXPlayer* P : Players) if (P->IsActive()) if (const FRuntimeFloatCurve* C = P->GetEffect()->ScreenCurves.Find("Hush")) H = FMath::Max(H, ARVFXPlayer::Eval(*C, P->GetTime(), 0.f) * P->GetFade());
	return FMath::Clamp(H, 0.f, 1.f);
}

void URVFXSubsystem::RegisterSky(UPrimitiveComponent* Component)
{
	if (!Component) return;
	for (int32 i = 0; i < Component->GetNumMaterials(); ++i)
	{
		UMaterialInterface* M = Component->GetMaterial(i); FLinearColor Dummy;
		if (!M || !M->GetVectorParameterValue(FHashedMaterialParameterInfo(FName("RVS_Centre")), Dummy)) continue;
		UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(M); if (!Mid) { Mid = UMaterialInstanceDynamic::Create(M, this); Component->SetMaterial(i, Mid); }
		Skies.AddUnique(Mid);
	}
}

void URVFXSubsystem::UpdateSky()
{
	if (!Skies.Num()) return;
	const ARVFXPlayer* Lead = nullptr; // the most recently started effect owns the sky
	for (const ARVFXPlayer* P : Players) if (P->IsActive() && P->GetEffect()->SkyCurves.Num() && (!Lead || P->GetTime() < Lead->GetTime())) Lead = P;
	TSet<FName> Now;
	if (Lead)
	{
		const URVFXEffect* E = Lead->GetEffect(); const FTransform X = Lead->AnchorTransform(E->SkyAnchor); const FVector C = X.GetLocation(), F = X.GetRotation().GetForwardVector();
		for (UMaterialInstanceDynamic* Mid : Skies) if (Mid)
		{
			Mid->SetVectorParameterValue("RVS_Centre", FLinearColor(C.X, C.Y, F.X, F.Y));
			for (const auto& It : E->SkyColors) Mid->SetVectorParameterValue(It.Key, It.Value);
			for (const auto& It : E->SkyCurves) Mid->SetScalarParameterValue(It.Key, ARVFXPlayer::Eval(It.Value, Lead->GetTime(), 0.f) * Lead->GetFade());
		}
		for (const auto& It : E->SkyCurves) Now.Add(It.Key);
	}
	for (const FName& N : SkyTouched) if (!Now.Contains(N)) for (UMaterialInstanceDynamic* Mid : Skies) if (Mid) Mid->SetScalarParameterValue(N, 0.f);
	SkyTouched = MoveTemp(Now);
}

void URVFXSubsystem::StopAll() { for (ARVFXPlayer* P : Players) P->Stop(); }

void URVFXSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (WarmFrames > 0 && --WarmFrames == 0 && WarmActor) { WarmActor->Destroy(); WarmActor = nullptr; }
	UpdateSky();
	struct FActive { FLinearColor A, B, K; };
	TArray<FActive, TInlineAllocator<8>> Active;
	for (const ARVFXPlayer* P : Players)
	{
		if (!P->IsActive()) continue;
		const float T = P->GetTime();
		for (const FRVFXField& F : P->GetEffect()->Fields)
		{
			if (T < F.Start || T >= F.End) continue;
			const FTransform X = P->AnchorTransform(F.Anchor);
			const FVector A = X.TransformPosition(F.Location), B = X.TransformPosition(F.EndLocation);
			const float R = ARVFXPlayer::Eval(F.Radius, T, 0.f) * P->GetCue().Scale, S = ARVFXPlayer::Eval(F.Strength, T, 0.f);
			Active.Add({FLinearColor(A.X, A.Y, A.Z, R), FLinearColor(B.X, B.Y, B.Z, S),
				FLinearColor(F.Kind == ERVFXFieldKind::Push, F.Kind == ERVFXFieldKind::Frost, F.Kind == ERVFXFieldKind::Scorch, F.Kind == ERVFXFieldKind::Dawn)});
		}
	}
	if (!Active.Num() && !bFieldsWereActive) return;
	bFieldsWereActive = Active.Num() > 0;
	static const FName Names[4][3] = {{"RVF0_A","RVF0_B","RVF0_K"},{"RVF1_A","RVF1_B","RVF1_K"},{"RVF2_A","RVF2_B","RVF2_K"},{"RVF3_A","RVF3_B","RVF3_K"}};
	for (UMaterialInstanceDynamic* Mid : Responders)
	{
		if (!Mid) continue;
		for (int32 i = 0; i < 4; ++i)
		{
			const bool bHas = Active.IsValidIndex(i);
			Mid->SetVectorParameterValue(Names[i][0], bHas ? Active[i].A : FLinearColor(0,0,0,0));
			Mid->SetVectorParameterValue(Names[i][1], bHas ? Active[i].B : FLinearColor(0,0,0,0));
			Mid->SetVectorParameterValue(Names[i][2], bHas ? Active[i].K : FLinearColor(0,0,0,0));
		}
	}
}

bool URVFXCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	Super::ModifyCamera(DeltaTime, InOutPOV);
	const UWorld* World = CameraOwner ? CameraOwner->GetWorld() : nullptr;
	const URVFXSubsystem* Sub = World ? World->GetSubsystem<URVFXSubsystem>() : nullptr;
	if (!Sub || Sub->ShakeScale <= 0.f) return false;
	FVector Offset = FVector::ZeroVector; FRotator Turn = FRotator::ZeroRotator; float FOV = 0.f;
	for (const ARVFXPlayer* P : Sub->GetPlayers())
	{
		if (!P->IsActive()) continue;
		const float Near = 1.f - FMath::SmoothStep(3000.f, 9000.f, float(FVector::Dist(InOutPOV.Location, P->GetCue().Target)));
		FVector O = FVector::ZeroVector; FRotator R = FRotator::ZeroRotator; float V = 0.f;
		P->ShakeAt(O, R, V); Offset += O * Near; Turn += R * Near; FOV += V * Near;
	}
	InOutPOV.Location += InOutPOV.Rotation.RotateVector(Offset) * Sub->ShakeScale;
	InOutPOV.Rotation += Turn * Sub->ShakeScale; InOutPOV.FOV += FOV * Sub->ShakeScale;
	return false;
}
