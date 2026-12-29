# RitualVFX for Unreal Engine 5 (Volume 1: Arcane & Seals)

![Thousand Seals Volley — Unreal Engine 5.8 Niagara + Custom HLSL](docs/images/01_cover_thousand_seals_volley.jpg)

Self-contained, production-ready real-time VFX runtime plugin for **Unreal Engine 5.8** built with **Niagara**, a custom **HLSL shader library (`RitualFX.ush`)**, procedural meshes, synchronized audio, actor pooling, dynamic quality tiers, and a single Blueprint/C++ cue entry point.

Created by **Mert Yorulmaz** ([Portfolio](https://mertyorulmaz.github.io/) · [Fab Store: Devotia 3D](https://www.fab.com/sellers/Devotia%203D) · [Instagram @devotiastudio](https://www.instagram.com/devotiastudio/) · [Discord](https://discord.com/invite/N7ujbcKp4W) · [ArtStation](https://www.artstation.com/mertyorulmaz) · [LinkedIn](https://www.linkedin.com/in/mertyorulmaz-dev/)).

| Thousand Seals (Orbital Beam) | Sevenfold Decree (7 Stacked Seals) |
| :---: | :---: |
| ![Thousand Seals Beam](docs/images/02_thousand_seals_orbital_beam.jpg) | ![Sevenfold Decree](docs/images/03_sevenfold_decree_rings.jpg) |
| **Fire Lotus** | **Winter Cathedral** |
| ![Fire Lotus](docs/images/05_fire_lotus.jpg) | ![Winter Cathedral](docs/images/06_winter_cathedral.jpg) |
| **Sword Heaven** | **Storm Dragon** |
| ![Sword Heaven](docs/images/07_sword_heaven.jpg) | ![Storm Dragon](docs/images/08_storm_dragon.jpg) |

## Included in Volume 1 (6 Hero Spells + Synchronized Audio)

| Effect DataAsset | Description | Companion Audio |
| :--- | :--- | :--- |
| `RVFX_ThousandSeals` | 46-seal sacred geometry dome with curved missile volley, stacked rings, orbital laser, and nova detonation | `RVFX_ThousandSeals_Audio` |
| `RVFX_SevenfoldDecree` | Seven stacked turquoise & gold arcane seals descending into an orbital blast | `RVFX_SevenfoldDecree_Audio` |
| `RVFX_FireLotus` | Blooming crimson-gold lotus mandala and thermal detonation | `RVFX_FireLotus_Audio` |
| `RVFX_WinterCathedral` | Crystalline frost spires erupting with freezing ground field response | `RVFX_WinterCathedral_Audio` |
| `RVFX_SwordHeaven` | Orbital rune circle raining crimson-gold energy swords | `RVFX_SwordHeaven_Audio` |
| `RVFX_StormDragon` | Coiling electric-blue and gold lightning ribbons with thunderbolt strike | `RVFX_StormDragon_Audio` |

## Architecture Highlights

- **Zero External Dependencies:** Pure Runtime modules (`RitualVFXShaders` + `RitualVFX`) with only UE's built-in `Niagara` plugin required. Zero `/Game/` asset dependencies. Verified with Epic's `RunUAT BuildPlugin` for both `Win64 Development` and `Win64 Shipping` (`0 errors, 0 warnings`).
- **Custom HLSL Library (`Shaders/RitualFX.ush`):** Reusable stylized heat ramps (`RV_Heat`), triplanar normal/height blending (`RV_Tri`, `RV_Bump`), volumetric cloud helpers (`RV_Clouds`), spring overshoot growth (`RV_Grow`), and interactive surface fields (`RV_Field`: Push, Frost, Scorch, Dawn).
- **Gameplay-Safe Runtime (`URVFXSubsystem`):**
  - Dedicated-server early-out (cosmetic only)
  - Actor pooling (`ARVFXPlayer`) to eliminate spawn hitching
  - Async preloading & shader warming (`Preload`, `Warm`)
  - Automatic quality budgeting (`ERVFXTier`: Low / Medium / High / Epic, `FullQualityBudget`, `WorldPassBudget`, and `bReduceFlash` accessibility toggle)
  - Integrated camera shakes (`URVFXCameraModifier`) and audio ducking (`GetHush()`)

## Quickstart (30 Seconds)

### 1. Install the Plugin
1. Download the latest release ZIP (`RitualVFX_Vol1_ArcaneSeals_UE58.zip`) from **Releases** (or clone this repo).
2. Copy `Plugins/RitualVFX` into `<YourUE5Project>/Plugins/RitualVFX`.
3. Right-click your `.uproject` -> **Generate Visual Studio project files** and build (or open the project and click **Yes** when Unreal prompts to compile `RitualVFX`).
4. Ensure **Ritual VFX** and **Niagara** are enabled in **Edit -> Plugins**.

### 2. Zero-Code Drag & Drop Test (`ARVFXPreviewActor`)
1. Open any level in Unreal Engine 5.8.
2. Place **RVFX Preview Actor** into the scene.
3. In the **Details** panel, set **Effect** to any Volume 1 asset (e.g. `RVFX_ThousandSeals` or `RVFX_SevenfoldDecree`).
4. Drag the **TargetOffset** diamond gizmo in the viewport to aim the spell.
5. Press **Play (PIE)** — the effect loops with synchronized audio and camera shake automatically.

### 3. Trigger from Blueprint (1 Node)
```text
Get World Subsystem (URVFXSubsystem)
  -> Spawn Effect
       Effect: RVFX_ThousandSeals
       Origin: Caster Actor Transform
       Target: Target World Location
       Scale: 1.0
       Intensity: 1.0
       Instigator: Self
       Play Companion Audio: True
```

### 4. Trigger from C++
```cpp
#include "RVFXSubsystem.h"

if (URVFXSubsystem* VFX = GetWorld()->GetSubsystem<URVFXSubsystem>())
{
    VFX->SpawnEffect(MyEffectAsset, Caster->GetActorTransform(), TargetLocation);
}
```

### Optional: Camera Shake & Surface Response
- **Camera Shakes:** On `BeginPlay`, call `PlayerCameraManager->AddNewCameraModifier(URVFXCameraModifier::StaticClass())`.
- **Frost / Scorch Ground Response:** Expose `RVF0_A`, `RVF0_B`, `RVF0_K` .. `RVF3_K` vector parameters in your floor material (using `RV_Field` from `/RitualVFX/RitualFX.ush`) and call `VFX->RegisterResponder(FloorMeshComponent)`.

## License
- **C++ source & HLSL shaders:** MIT License (free for personal & commercial UE5 projects).
- **Content assets (`.uasset`):** Free for personal and commercial Unreal Engine projects. Please credit **Mert Yorulmaz (Devotia 3D)** when showcasing unmodified assets.

## More by Devotia 3D
- **Stylized Sky & Weather (UE5 Plugin on Fab):** [View on Fab](https://www.fab.com/listings/1f82c8d0-8fa2-4fca-92c0-b17fa55e361d)
- **Full VFX Showreel & Interactive Breakdowns:** [mertyorulmaz.github.io](https://mertyorulmaz.github.io/)
