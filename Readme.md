# ShadowEngine

ShadowEngine is a minimal cross-platform render engine. One platform implementation is selected at build time. The launch module drives that implementation through a shared application contract.

Length is meters. Camera speed is meters per second. Clip planes, light positions, point and area radii, and area width and height are meters. `Environment.json` stores atmosphere heights, the cloud altitude, thickness, density, shape scale, pattern scale, and offset, and the fog height in meters. Cloud density and fog density are extinction per meter. The atmosphere march converts those lengths to kilometers. Sun radius and scene rotation are radians. Field of view is degrees. Unreal mesh positions and rect sizes are converted from centimeters. A point or rect `Radius` property is already meters. Blender export keeps meter lengths and converts Z-up to Y-up.

```text
Launch
  -> IApplication
       -> WindowsApplication     Windows
       -> EmptyApplication       every other platform
```

Windows creates a native window from the viewport configuration and renders into it with Direct3D 12. Every other platform reports that it is unsupported and exits.

On Windows, startup runs this sequence:

```text
main                     registers the D3D12 RHI and the Slang shader compiler
 -> WindowsApplication   loads Config/, creates the Win32 window
 -> Engine               creates the RHI device selected in Renderer.json, then the swap chain
 -> ShaderManager        loads slang-compiler.dll
 -> AssetManager         loads each Scene.json mesh through DescriptionParser, then the cooked .semesh, per-renderer material bindings, and any cooked textures
 -> Scene                one entity per instance, holding a MeshHandle and material-instance handles, plus directional, point, area, and sky lights from Light.json
 -> AssetManager         loads the HDR named by Environment.json through STBAdapter when Sky.Mode is Hdr. Procedural skips that decode
 -> Renderer             Renderer.json selects BlinnPhongRenderer, DebugRenderer, ForwardRenderer, or DeferredRenderer. The base syncs a render proxy, resolves the handles, uploads one GPU batch per material slot that binds the active renderer, and prepares `InstanceScene`. Sections that share one mesh, section, and material instance are grouped into one indirect `DispatchMesh`. A compute pass culls the shared instance table against the view frustum, compacts visible instances, and writes the indirect arguments. The mesh shader reads its instance with `SV_GroupID.y`, tests each meshlet sphere against the draw's view frustum, and emits the surviving triangles. Each group still uses one 1024-byte constant slot and a depth buffer. Forward and Deferred upload the sky pipeline and always create `VirtualShadows`
 -> UIManager           one context for the selected renderer. The settings panel starts hidden, so the cursor is captured. Deferred and Forward keep separate Post, Light, and Insight parameters. BlinnPhong and Debug keep Insight only
 -> every frame          update the camera, sync the proxy, then Renderer::RenderFrame. It builds the ImGui frame, copies that frame's interface state and sky settings, collects render items and camera frustum planes for light selection, calls PrepareFrame, ensures UIRender, fills the pass context, and asks the selected pass to build and execute a RenderGraph. The pass builds the shared instance table, culls each shadow page and then the main camera on the GPU, and draws groups through indirect `DispatchMesh`. Renderer owns command-list begin/end, submit, present, and wait. BlinnPhong and Debug register Scene then UI. Forward registers Shadows, DepthPrepass, Scene, Post, and UI. Deferred registers Shadows, GBuffer, Sky, Lighting, Translucency, Post, and UI
                         shaders are compiled from Shaders/ on this launch and kept in memory. Register deduplicates the vertex, fragment, material, and light paths together with the parameter names declared for that binding
                         the frame-rate number is an ImGui window drawn by UIRender into the back buffer
```

Rendering is split into a backend-agnostic core and pluggable backends. The core defines the render hardware interface (RHI) and the shader data model. Direct3D 12 and Vulkan implement the RHI. Shader compilation lives in its own module, which loads the Slang compiler at runtime instead of linking against it.

```text
ShadowEngine.exe
 ├── WindowsPlatform ── ImGuiWin32
 ├── RHID3D12 ────────── d3d12 / dxgi
 ├── RHIVulkan           empty implementation
 └── ShaderCompiler ──── Slang headers only
         ┆ loaded at runtime
         ↓
   slang-compiler.dll
```

Every module above links `Framework`. `Framework` depends on none of them.

## Building

The project targets the MSYS2 UCRT64 toolchain: GCC, Ninja, and CMake 3.20 or newer.

```sh
cmake --preset ucrt64
cmake --build --preset ucrt64
```

The default build writes `ShadowEngine.exe` and `AssetImportTool.exe` to `build/bin`. The build copies the Slang runtime DLLs next to them. Static libraries are written to `build/lib`.

The engine reads `Config/` relative to the working directory, so run it from the repository root.

## Layout

```text
Assets/
  BaseMaterial/          Shared material parents and their parameter schemas
  EngineAsset/           Default material and default textures
  Environment/           HDR panorama and uncompressed cloud DDS. `Sky.Mode` set to `Hdr` builds the cubemap from the panorama. `Procedural` leaves that file in place
  Mesh/                  One folder per model
    Cube/Mesh/           .asset.json and .semesh. After cook, the description names the .semesh
    Cube/Material/       .material.json
    Suzanne/Texture/     One .texture.json per image. Source names the .setex. Encoding is sRGB or Linear. Mips are stored in the cooked file
Config/                  Runtime configuration
Shaders/                 Slang shader sources, compiled at runtime
  Common/                Per-object data, vertex layout, descriptor-heap helpers, and the constant blocks for Blinn-Phong, Principled, forward, deferred lighting, post, image-based lighting, and shadows
  Mesh/                  Mesh-shader entry points (`SurfaceMesh`, `PositionMesh`, `VelocityMesh`), shared `GpuInstance` layout (`InstanceCommon`), and GPU frustum culling (`InstanceCull`). Mesh shaders read visible instances from `t4` by `SV_GroupID.y`, read cooked meshlets, cull by sphere, and emit triangles
  Material/              EvaluateMaterial for each surface
  Light/                 EvaluateLight for Blinn-Phong and Forward, Deferred fullscreen lighting, shared image-based lighting, and virtual shadow sampling
  BlinnPhong/            Blinn-Phong vertex and fragment entry points
  Principled/            Principled vertex entry point shared by Forward and Deferred
  Forward/               Forward fragment entry point
  Deferred/              G-buffer fragment. It calls EvaluateMaterial and packs that sample. Direct, point, area, and image-based light run later in the fullscreen DeferredLight pass
  Depth/                 Forward depth prepass and the shared virtual-shadow depth shaders. Directional pages, point faces, and area faces all write hardware depth
  ImageBasedLighting/    Irradiance, prefiltered environment, and BRDF lookup generation
  DebugRenderer/         Debug vertex and fragment entry points
  Sky/                   Quarter-resolution atmosphere and cloud trace, fullscreen sample of that target, equirectangular cubemap faces, and the image-based-lighting atmosphere compute shader
  PostProcess/           Compute entry points for camera velocity, TAA, bloom, exposure, and the ACES RRT with a Rec.709 output returned to D65. Mesh velocity stays a mesh shader. The fullscreen-triangle vertex shader is reused by the sky and image-based lighting
  ImGui/                 Interface vertex and fragment entry points
Source/
  Interface/             Contracts shared by every module
  Mathematics/           Vec3, Vec4, Mat3, and Mat4. GLM stays inside GLMAdapter.cpp
  CookedAsset/           Cooked mesh and texture file format. Runtime reads this format
  AssetCook/             Offline import of mesh and material-image assets. The only caller of cgltf and meshoptimizer. Environment HDR is decoded at runtime
  ThirdPartyAdapter/     One adapter per used library, grouped by Texture, Mesh, Serialization, Mathematics, UI, and Shader
  Framework/             Backend-agnostic engine core
    AssetCore/           Mesh, material, and texture descriptions, plus mesh, texture, and sampler handles
    Asset/               Mesh, texture, and material assets, and DescriptionParser
    Common/              Logging and shared types
    Config/              Startup settings
    Engine/              Engine entry object and BaseApplication
    Material/            Materials, instances, parameter layout, and parameter meaning
    Render/              Renderer, camera, render proxy, queue, instance scene, passes, shadow techniques, sky background, and UIRender
    RHI/                 Render hardware interface abstraction and shader reflection records
    Scene/               Scene, entities, transforms, and lights
    Shader/              Shader handles and shader management
    UI/                  UIManager data, per-pipeline parameters, and the ImGui frame. Drawing stays in Render/UIRender
  RHI/
    Direct3D12/          Direct3D 12 RHI backend
    Vulkan/              Vulkan RHI backend
  ShaderCompiler/        Slang shader compiler
  Platform/
    Windows/             Win32 application
    Empty/               Unsupported-platform application
  Launch/                Process entry point
  ThirdParty/            Vendored libraries
Tools/
  Blender/ShadowEngineExporter/          Blender 5.2 add-on. Writes ExportData next to the installed copy
  UnrealEngine/ShadowEngineExporter/     Unreal Editor plugin. Writes ExportData next to the copied plugin
```

Implementation modules keep their API in `Public` and their `.cpp` files and internal headers in `Private`. Include paths start at `Source/`, for example `#include "RHI/Direct3D12/Public/D3D12Device.h"`.

Abstractions and their implementations follow one pattern. `Interface` declares `IApplication` and `Platform/*` implements it. `Framework/RHI` declares the RHI and `RHI/*` implements it.

## Scene exporters

Both exporters have two actions. Export Assets writes the mesh bundle: one `.glb` plus `.asset.json` per mesh, a `Principled` `.material.json` per exported slot, `.texture.json` files for a Texture parent, and `Config/Scene.json` with `Mesh` only. That action removes the previous `Assets` folder and `Scene.json`, and leaves an existing `Light.json`. Export Environment writes `Config/Light.json` and its `Light` array. It does not remove meshes or `Scene.json`. The export can sit in any directory. The engine does not read it at startup.

`ImportScene.ps1` and `ClearScene.ps1` call `build/bin/AssetImportTool.exe`. Each script checks for `libstdc++-6.dll` and `libgcc_s_seh-1.dll` in `C:\msys64\ucrt64\bin` and puts that directory on `PATH` before starting the tool.

`ImportScene.ps1` sets the export directory and the engine directory, then runs `scene`. That clears `Assets/Mesh`, cooks each glTF to a `.semesh` and each image to a `.setex` at the same relative path, and does not copy the raw `.glb` or image. It rewrites each imported `.texture.json` so `Source` names the `.setex`, and each imported `.asset.json` so `source` names the `.semesh`. The renderer reads those cooked paths as written. It copies only the config files present in the export. Asset export contributes `Scene.json`. Environment export contributes `Light.json`. `Engine.json`, `Renderer.json`, and `Environment.json` stay unless the export contains them. `LoadMesh` follows the material path stored in each `.asset.json`. Another `.material.json` in that folder is ignored until a mesh description names it.

`ClearScene.ps1` runs `clear`. It empties `Assets/Mesh` and writes `Config/Scene.json` as an empty `Mesh` object. `Config/Light.json` stays. It does not import. The environment HDR stays in `Assets/Environment`.

`AssetImportTool meshlets <ProjectRoot>` walks `Assets/Mesh` for `.semesh` files and rebuilds meshlets when that list is empty. It does not clear the directory and does not recook textures. A version 1 mesh loads with an empty list so this command can rewrite it. The engine refuses a section that still has no meshlets.

A written material contains `Principled` only. `Parent` sits inside that object and names `Assets/BaseMaterial/Pure.material.json`, `Texture.material.json`, or `Translucent.material.json`. The instance writes `Surface`, `TwoSided`, and `Parameters`. Shader paths and the parameter schema stay on the parent. Forward and Deferred both read that block. `BlinnPhong` and `Debug` are not written. `Surface` and `TwoSided` come from the parent kind: Pure and Texture are Opaque, Translucent is Translucent, and `TwoSided` is false. A slot that does not match a parent, or that is missing a required parameter or texture, stores `Assets/EngineAsset/DefaultAsset.material.json` and records a warning. The scene file is still written.

Pure writes `BaseColor` and `Roughness`. Texture adds `Metallic`, `BaseColorTexture`, `RoughnessTexture`, `MetallicTexture`, `NormalTexture`, and `OcclusionTexture`. Translucent adds `Alpha`. `BaseColorTexture` is `sRGB` when the source image is marked sRGB, and `Linear` otherwise. The other four textures are `Linear`. In `TextureMaterial`, albedo is the sampled color times `BaseColor`, roughness is the sampled red channel times `Roughness`, and metallic is the sampled red channel times `Metallic`. Occlusion is stored on its own and is not multiplied into albedo. A normal map is tangent space with the green channel pointing up. The engine reconstructs the tangent frame from the position and the texture coordinates.

Every directional light becomes a `DirectLight`, in the order it is exported. `Index` starts at 0 for that type. `Atmosphere` is true from Blender and copies `bAtmosphereSunLight` from Unreal. `CastShadow` copies the source shadow flag. Point lights become `PointLight` and area lights become `AreaLight`, each with its own `Index` from 0 and the same `CastShadow` flag. An area light is a rectangle with position, emission direction, width, height, color, intensity, and radius. Intensity for both local lights is the source value multiplied by `0.01`. Radius is the custom property `Radius`, or `10` when that property is absent. One `SkyLight` is always present. It has no `Index`. Its color and intensity scale image-based lighting. `Sky.Mode` set to `Hdr` builds the background cubemap from `Sky.EnvironmentMap`. `Procedural` builds that cubemap once with a compute shader for image-based lighting. Each frame a pixel shader traces the same atmosphere and cloud shell into a quarter-resolution target, and the fullscreen pass samples that target, so the horizon does not break on the cubemap seams. `Cloud.Coverage` is 0 to 1. `Cloud.Altitude`, `Cloud.Thickness`, `Cloud.ShapeScale`, `Cloud.PatternScale`, and `Cloud.Offset` are meters. `Cloud.Density` is extinction per meter. Coverage 0 leaves the sky clear and does not load the maps. Above 0, `Cloud.Shape`, `Cloud.Pattern`, and `Cloud.Profile` are uncompressed DDS. The panorama is not cooked to `.setex`. With no sky source, the color is `(0.45, 0.55, 0.75)` and the intensity is `0.25`. A second `SkyLight` in `Light.json` fails to load. The engine shades the first two visible area lights.

### Blender

`Tools/Blender/ShadowEngineExporter` is a Blender 5.2 add-on. Its manifest id is `ShadowEngineExporter`, and the installed folder uses that same name. Artist steps are in `Tools/Blender/ShadowEngineExporter/Install.md`. `Content/ShadowEngineMaterials.blend` holds the node groups `ShadowEngine_Pure`, `ShadowEngine_Texture`, and `ShadowEngine_Translucent`. `Config/ParentMaterials.json` maps those names to the three parent materials. Enabling the add-on appends a missing group into the file that is open at that moment. Another `.blend` file receives the groups through **File → Append → NodeTree**.

`File → Export → ShadowEngine Assets (.glb)` and the 3D Viewport **ShadowEngine** tab's **Export Assets** write meshes in Object Mode. Hidden objects that remain in the scene are included. A mesh with an armature and matching bone vertex groups is written as `Skeletal`, with skin weights and the rest pose. Animation stays off. Cameras, empties, curves, unused armatures, and spot lights are skipped and reported. Object names that differ only by a Blender suffix such as `.001` share one `.glb`, one `.asset.json`, and the materials of the object whose name has no suffix. Each object still writes its own transform. An object with a different name is a separate export, even when the mesh data matches. Two slots whose material names collapse to the same cleaned name write one material file, and the later slot replaces the earlier one. An empty material slot is named from the model and the slot index, such as `Cube_0`. **Export Environment** on that same menu and tab writes the sun, point lights, area lights, and the world light.

A material matches when the active Material Output surface is driven by a group node whose node-tree name is in `ParentMaterials.json`. Blender has no material-instance asset. The node group is the parent, and each material stores its own socket values. `BaseColor`, `Roughness`, `Metallic`, and `Alpha` are read from unconnected sockets. Texture images are Image Texture nodes outside the group, with their Color output linked into the group's Color sockets. A linked value socket, a missing image, or an unrecognized group selects the default material.

Every Sun becomes a `DirectLight`. Its direction is the light's local -Z after the axis conversion below. `Index` counts exported suns from 0. `Atmosphere` is true. `CastShadow` copies `use_shadow`. Point and area lights use the same `Index` rule and copy `use_shadow` into `CastShadow`. An area light uses that same axis as `Direction`. Square and rectangle shapes keep their size, including object scale. Disk and ellipse shapes are written as the rectangle around them. The world Background color and Strength become the one `SkyLight`.

Blender is Z-up. The exporter converts a transform into the engine's Y-up space before writing it: `(x, y, z)` becomes `(x, z, -y)`. Rotation is the converted ZXY Euler in radians, stored as pitch, yaw, roll. A static glTF file is exported from a temporary copy with an identity transform, so the node transform is not baked into the vertices and `Scene.json` places each instance. A skeletal glTF keeps bind-pose vertices and skin data. Its armature copy is placed at identity, and `Scene.json` still places each instance.

### Unreal

`Tools/UnrealEngine/ShadowEngineExporter` is an Unreal Editor plugin for 5.8. Artist steps are in `Tools/UnrealEngine/ShadowEngineExporter/Install.md`. Copy it into the project's `Plugins` folder. The plugin contains the parent materials `M_Pure`, `M_Texture`, and `M_Translucent`. **Project Settings → Plugins → ShadowEngine Exporter** stores those three references. The menu entries are **Tools → ShadowEngine → Export Assets** and **Export Environment**. Export Assets writes the static meshes and skeletal meshes. Export Environment writes the lights.

The export walks `StaticMeshActor`s and `SkeletalMeshActor`s in the open level, including hidden actors. A mesh on a Blueprint, and instanced static meshes, are left out. Actors that share one mesh and the same material list share one `.asset.json`. Each actor still writes its own transform. A different material assignment on that mesh writes another `.asset.json` and reuses the `.glb`. Materials come from the actor, including a component override. A skeletal mesh is written as `Skeletal`, with vertex skin weights. Animation sequences and morph targets stay off.

A slot matches when the material is a `UMaterialInstance` whose base material is one of the three parents loaded from the plugin settings. The parent material used on its own selects the default material. Parameters are read by the exact names listed above. The texture source image is copied. Material baking stays off, so a GLTFExporter line about baking being disabled is expected. Any warning is also written to `LogShadowEngineExport` and turns the completion notice red.

Mesh vertices use the glTF exporter scale of `0.01`, so centimeters become meters. Actor translation, rotation, and scale use `FGLTFCoreUtilities`, the same conversion as that mesh. Rotation is stored as pitch, yaw, roll in radians. Every directional light becomes a `DirectLight`. `Index` counts that type from 0. `Atmosphere` copies `bAtmosphereSunLight`. `CastShadow` copies `CastShadows`. The first sky light becomes `SkyLight` and has no `Index`. A rect light becomes `AreaLight`. It shines along its forward axis, and its width and height use the same centimeter-to-meter scale after the actor scale. Point lights and rect lights use the same `Index` and `CastShadow`. Spot lights are skipped. A second sky light is skipped.

## Modules

The startup path above is implemented: `Common`, `Config`, `Engine`, `AssetCore`, `Asset`, `Scene`, `Material`, `Render`, `UI`, `RHI`, `Shader`, the D3D12 backend and `ShaderCompiler`. The Vulkan backend is still a skeleton. Dear ImGui builds the settings panel and the frame-rate readout. `UIManager` owns that data, and `UIRender` draws it with the same Slang pipeline as the rest of the frame. The sections below describe the responsibility of each module.

### Interface

Defines the contracts used across the engine.

- `IRuntimeModule` is the lifecycle shared by runtime systems: initialize, tick, and finalize.
- `IApplication` is the application contract. It adds quit state to that lifecycle.
- `IInterface` and `IImplements` are the macros used to declare these contracts.

### Framework

Contains everything that does not depend on a graphics API, a shader compiler, or an operating system. It is one static library.

- `Common` provides logging, shared types, and `NonCopyable`. Third-party calls go through `ThirdPartyAdapter`. Direct3D 12 and Vulkan stay in their RHI modules. DXC is not wrapped.
- `Config` owns runtime settings. See [Config](#config).
- `Engine` is the composition root and owns `BaseApplication`. `EngineModules` is the registry where backends and the shader compiler register factories at startup, so `Framework` never names a concrete implementation. `Engine` creates the device, swap chain, shader manager, asset manager, scene and renderer. It does not parse description files or pack material parameters. Each frame it updates the camera, asks the renderer to sync the proxy from the scene, and ticks the renderer.
- `Asset` loads descriptions through `DescriptionParser`, then loads the cooked mesh and textures. A `.asset.json` names the cooked `.semesh`, a `meshtype` of `Static` or `Skeletal`, and one or more material slots. `Static` loads a `StaticMeshAsset`. `Skeletal` loads a `SkeletalMeshAsset` with joints, inverse bind matrices, and four weights per vertex. Playback is not implemented, so a skeletal mesh draws in bind pose. Load reads the `.semesh` path stored in the description. Each slot becomes one mesh section and stores a local AABB taken from its vertex positions, plus the meshlets stored in the `.semesh`. A section with no meshlets fails to load. A `.material.json` has `Type` and one object per surface (`Principled`, `BlinnPhong`, `Debug`). `Principled` is shared by Forward and Deferred. `BlinnPhong` and `Debug` map to `BlinnPhongRenderer` and `DebugRenderer` when the material loads. Each renderer object may name `Parent`, a path to the base material for that renderer. The loader resolves that parent, then overlays this object's parameters. A value whose name or type is not in the parent schema fails to load. It checks the result against the shader layout and creates one `MaterialInstance`. `Parent` is only a description-file relationship. `MaterialInstance` stores a `MaterialHandle` and the merged parameter block, and it does not keep a parent instance. `Material` stores the shader and reflected layout for each renderer, and it stores no parameter values. A BlinnPhong base supplies `Vertex`, `Fragment`, `Material`, an optional `Light`, and `Parameters` as type names, for example `"BaseColor": "float3"` or `"BaseColorTexture": "texture"`. A Principled base supplies `Vertex`, `Material`, `Surface`, `TwoSided`, and `Parameters`, and does not store `Fragment` or `Light`. The bases are `Assets/BaseMaterial/Pure.material.json`, `Texture.material.json`, `Translucent.material.json`, `BlinnPhongPure.material.json`, `BlinnPhongTexture.material.json`, and `Debug.material.json`. `Debug` declares no parameters. A surface with no `Parent` still supplies its own shader paths. After the parent merge, `Principled` expands into `ForwardRenderer` and `DeferredRenderer`. Opaque and cutout Deferred compile `Deferred/GBufferFragment.slang` and no light file. Translucent Deferred, and every Forward binding, compile `Forward/ForwardFragment.slang` and `Light/ForwardLight.slang`. `BlinnPhong` maps to `BlinnPhongRenderer` and `Debug` maps to `DebugRenderer`. `Surface` is `Opaque`, `Cutout`, or `Translucent`. The three surface values are mutually exclusive. `TwoSided` false culls back faces. `TwoSided` true keeps both sides and the fragment flips the normal on a back face. BlinnPhong and Debug ignore both fields. Their mesh pipelines cull back faces with the same rule. On a base material each parameter is a type name: `float`, `float2`, `float3`, `float4`, or `texture`. On an instance each parameter is one typed value of that same type, for example `"BaseColor": {"float3": [1, 1, 1]}` or `"OcclusionTexture": {"texture": "Assets/Mesh/Suzanne/Texture/T_Default_Linear_PNG.texture.json"}`. The JSON key is the shader field name. The parent schema is the set of names an instance may set. A `texture` value names a `.texture.json` with `Type`, `Source`, and `Encoding` (`sRGB` or `Linear`). After scene import, `Source` names the `.setex`. `TextureAsset` stores the encoding from the description. sRGB mip levels are averaged in linear light while the texture is cooked, then stored encoded. Linear images are averaged as stored. The runtime reads those mips from the cooked file. An sRGB texture is uploaded as an RGBA8 sRGB view, so sampling returns linear color and the material shader does not decode it again. Linear images use an RGBA8 view. `LoadEnvironmentMap` reads the HDR named by `Environment.json` through `STBAdapter` and stores one linear RGBA32-float image, without a mip chain. Assets are exposed as `MeshHandle`, `TextureAssetHandle`, and `SamplerHandle`. `Asset` calls `MaterialParameter` to build a parameter block for each renderer binding, compiles that binding, and checks the reflected layout against the block. `ShaderManager::Register` runs once per renderer binding. A draw reads only the block named by the active renderer. If a binding fails to compile or its resources do not match the reflected layout, the mesh slot logs the error, loads `Renderer.json`'s `DefaultMaterial`, and rewrites that slot in the `.asset.json`. It does not decide what material fields mean.
- `Scene` holds entities, transforms, directional lights, point lights, area lights, and sky lights. An entity stores a `MeshHandle` and the `MaterialInstanceHandle` of each material slot. `Scene.json` groups instances under a mesh description path. Each instance has translation, rotation and scale. `Light.json` stores each light, and each light has a `Type`. Directional lights are an array. Each stores direction, color, intensity, `Atmosphere`, `CastShadow`, and an integer `Index` that starts at 0 among directional lights. The same `Index` cannot repeat inside one type. A point light also stores position, radius, `CastShadow`, and its own `Index` from 0. Inside the radius its attenuation is `saturate(1 - (d²/r²)²)² / (d² + 1)`, where `d` is the distance to the light and `r` is the radius. At and beyond the radius the contribution is zero. An area light is a one-sided rectangle. It stores position, emission direction, width, height, color, intensity, radius, `CastShadow`, and its own `Index` from 0. A receiver behind the emitting plane gets nothing. Shading uses the closest point on the rectangle, the same windowed attenuation measured to that point, and a cosine from the emitting side. The scene has one sky light. It stores color and intensity, has no `Index`, and a second one fails to load. The directional vector, and the area light's direction, are the directions rays travel. The scene exposes this state and does not build a render proxy, load assets, or draw.
- `Material` owns what a material is. `Material` stores one `ShaderHandle` per renderer name. `MaterialInstance` holds a `BaseMaterial`, one `MaterialParameterBlock` per renderer name, and the `Surface` stored on the Forward and Deferred bindings. `Surface` chooses the pass. It is not a shader uniform. `BaseMaterial` is a `MaterialHandle` and points at those shaders. Scalar values live in the block by JSON key. Texture parameters are `TextureAssetHandle` values, and every textured binding shares one `SamplerHandle`. `MaterialParameter` builds the block from the parsed binding and builds `MaterialParameterLayout` from shader reflection. `MaterialAsset` owns the `Material`. This module does not parse JSON, compile shaders, or upload GPU resources.
- `Render` owns the renderer base, `BlinnPhongRenderer`, `DebugRenderer`, `ForwardRenderer`, `DeferredRenderer`, the fly camera, the render proxy, the render queue, `InstanceScene`, the render passes, and `UIRender`. `Renderer::Sync` reads entities, material-instance handles, and lights from the scene and rebuilds the proxy. The proxy carries a `MeshHandle`, material-instance handles, the directional-light list, the point-light list, the area-light list, and the one sky light. The base resolves those handles, uploads one `MeshBatch` per material slot that has a shader for the active renderer, and initializes `InstanceScene`. `Renderer::RenderFrame` is shared by BlinnPhong, Debug, Forward, and Deferred. It calls `UIManager::BeginFrame`, copies that frame's interface state and sky settings into the pass context, then `CollectVisibleItems`, which calls `FillRenderQueue` to build a `RenderItem` for each accepted slot (skipping slots whose material has no shader for the active renderer) and extracts the unjittered camera frustum planes for light selection. Entity frustum culling is no longer done on the CPU. It then calls `PrepareFrame`, ensures `UIRender`, fills `RenderPassContext` through `PopulateContext`, runs that renderer's pass, and calls `StoreFrameHistory`. Those three hooks are empty for BlinnPhong and Debug. Forward overrides them for the depth-prepass pipelines, the environment cube, image-based lighting, shadow maps, post, point-light and area-light selection, projection jitter, and the previous world matrices. Deferred overrides them for the same environment cube, image-based lighting, shadow maps, post, point-light and area-light selection, jitter, and previous matrices, and it also creates the G-buffer and the fullscreen light pipeline. BlinnPhong and Debug therefore still draw straight to the back buffer, and their shading shaders stay on the original Blinn-Phong and debug paths. `RenderItemFilter::Accept` currently accepts every slot. `InstanceScene::Build` groups items by mesh, section, and material instance, packs one 224-byte `GpuSceneInstance` per item (world matrix, previous world matrix, normal matrix, world AABB, and group index) into a shared upload structured buffer, and uploads the per-group ranges. `InstanceScene::Cull` runs three compute dispatches from `Shaders/Mesh/InstanceCull.slang` (`ClearMain`, `CullMain`, `ArgsMain`) against six frustum planes using one 256-byte constant slot per view (slot 0 for the main camera, slots `1..N` for shadow pages), compacts visible instances into a storage buffer, and writes 12-byte `DispatchMesh` indirect arguments `(meshletCount, visibleCount, 1)` per group. `InstanceScene::Draw` binds the visible buffer at `Group.First * 224` on root SRV `t4` and submits one `DrawMeshletsIndirect` per group. Inside the mesh shader, `SV_GroupID.y` selects the visible instance and `SV_GroupID.x` selects the meshlet, whose bounding sphere is tested against the view stored in that draw's constant buffer. Cone bounds stay on the section and are not tested. `Renderer::SelectVisiblePointLights` keeps point lights whose spheres intersect the CPU camera frustum. Forward and Deferred each ask for four. `SelectVisibleAreaLights` keeps the first two area lights whose reach intersects that frustum. Directional lights are not frustum tested. The sky light is single and is not frustum tested. Previous world matrices are stored for every scene entity and read by that entity index, so a section that leaves and re-enters the frustum still receives its own previous matrix. The first frame copies the current matrices into the previous fields. `BlinnPhongRenderPass`, `ForwardRenderPass`, and `DeferredRenderPass` write one 1024-byte per-group constant slot with per-object data, then scalar values and descriptor indices at the offsets reported by reflection. `ForwardRenderPass` also writes the shared previous view-projection (unjittered) and world matrices, the structured-buffer index and count for every directional light, at most four point lights inside the view frustum, the first two visible area lights, and the sky light at those reflected offsets. `DeferredRenderPass` writes that same light block only for a binding whose layout contains it, which is the translucent Forward shader. Opaque and cutout G-buffer draws write the Principled prefix only. `DebugRenderPass` writes the view, world, and normal matrices, and writes any scalar values and descriptor indices the debug material declared. `ForwardRenderPass` and `DeferredRenderPass` record shadows before their camera passes. `CreateShadowTechnique` always returns `VirtualShadows`, and Forward and Deferred share that object. Casters are the opaque and cutout sections that have a batch for the active renderer, including sections outside the camera frustum. Translucent groups stay in the shared scene table for the camera but are skipped when recording shadows, and their shading writes invalid shadow indices so direct, point, and area lights stay fully lit. A cutout section clips shadow pixels with the same `Opacity` and `CutoutThreshold` as the camera passes. Single-sided casters cull back faces. Two-sided casters keep both sides. A light with no resident page stays fully lit. Image-based lighting and the sky are not shadowed. BlinnPhong and Debug do not draw these maps. Every shadow-casting light shares one D32 atlas. It starts at 2048×2048, a 16×16 pool of 128-texel pages, and grows by rows only. It never shrinks, and it stops at 2048 pages, so the texture stays 2048 wide and can reach 16384 tall. Directional marking stops at 1792 pages and leaves the last 256 for point and area lights. The page table is 8 texels wide and 8 rows per virtual level, and it is uploaded every frame. Levels are the clip maps of the directional lights that cast, then 24 point faces, then 2 area faces. `Settings.x` is that level count. `Settings.z` is the directional level count, which is where the point faces begin. Each casting directional light owns four orthographic clip levels, centered on the camera in light view, snapped to the page, covering 8, 16, 32, and 64 meters. Directional visibility fades from full at 16 meters to none at 24 meters in the plane perpendicular to the light, inside the stable part of the outer level. Each level's near and far planes expand outward to the 8 meter page. `CastShadow` comes from that light. The first two such lights in the `Light` array receive a page set. Later ones still shade and allocate no pages. A warning names the dropped light by its type and `Index`. Point and area faces are perspective from the light, store hardware depth, and the shader rebuilds the face matrix instead of storing it in the 1024-byte object slot. A point face is chosen from the dominant axis of the vector from the light to the biased sample. Each area face looks along that rectangle's normal. `CastShadow` false on a point or area light leaves it in the shading list and marks no pages. The CPU marks pages from caster bounds and allocates physical pages from the directional levels first, then point faces, then the area faces. During `VirtualShadows::Record`, each resident page culls the shared `InstanceScene` against that page's view-projection planes on the GPU (cull slot `pageIndex + 1`) and draws only non-translucent groups through indirect `DispatchMesh`. Opaque groups on a page share one view-projection constant slot; cutout groups take one slot per page and group, growing the shadow constant buffer if needed. A page that was not marked stays lit. Shading loads the depth texel inside the physical page and runs a 3×3 filter, resolving the page again for each tap. A tap whose page is not resident is left out of the average. A receiver is lit when its depth is less than or equal to the stored depth. The page table uses the point clamp sampler. The atlas and the page table belong to `VirtualShadows`. The render graph does not allocate them. `EvaluateMaterial` returns a `MaterialSample`: albedo, metallic, roughness, occlusion, emissive, world normal, `Opacity`, and `CutoutThreshold`. That result is not the JSON parameter block. `MaterialSurfaceData` is the input scalars. A textured material samples its maps first. Base color is multiplied by `Surface.BaseColor`. A normal map is converted from tangent space to world space before it leaves `EvaluateMaterial`. Opaque materials leave `Opacity` at one and `CutoutThreshold` at zero. `ForwardRenderPass` culls the shared `InstanceScene` against the jittered camera view-projection (slot 0) before starting the depth prepass. That pass reads `ShadowMaps`, so the graph runs the shadow pass first. It then draws opaque and cutout groups in the depth prepass with color writes disabled. A cutout section uses its material pixel shader for that prepass and for the later color draw, so both discard a pixel when `CutoutThreshold` is greater than zero and `Opacity` is below it. Translucent groups skip the prepass. The color pass clears scene color without clearing depth, draws the sky, then shades opaque and cutout groups with an equal depth test and depth writes disabled. Translucent groups draw after that, sorted far to near by the first instance origin in each group (intra-group order is unsorted), with a less-equal depth test, no depth write, and alpha blending. `DeferredRenderPass` does not run that prepass. It culls the shared `InstanceScene` against the jittered camera view-projection (slot 0) before the G-buffer pass. That pass also reads `ShadowMaps`. It clears the G-buffer and depth, then draws opaque and cutout groups into three targets: `GBufferA` is `R8G8B8A8_UNorm` with linear albedo and metallic, `GBufferB` is `R16G16B16A16_Float` with the world normal, and `GBufferC` is `R8G8B8A8_UNorm` with roughness and occlusion. `Opacity` and `CutoutThreshold` clip while the G-buffer is written and are not stored. Emissive stays zero and is not stored. The sky is then drawn into RGBA16 scene color without reading the G-buffer. A fullscreen pass reads the three targets and depth, reconstructs world position from depth and the inverse view-projection, skips pixels whose depth is still the clear value, and writes GGX direct light, point light, area light, and image-based sky light. It does not clear scene color and does not write depth. Translucent groups draw after that into the same scene color, sorted far to near by each group's first instance origin, with a less-equal test, no depth write, and alpha blending. They use the Forward fragment and do not cast or receive shadows. `DrawSkyBackground` draws into that RGBA16 target for both renderers. `Hdr` samples the environment cubemap. `Procedural` traces the atmosphere and cloud shell into a quarter-resolution target, then the fullscreen pass samples it. A directional light with `Atmosphere` set uses GGX. With `Atmosphere` clear it contributes albedo times the clamped cosine times its radiance and adds no specular. Point and area lights use GGX. On the first frame Forward and Deferred build one RGBA32 cubemap. `Sky.Mode` set to `Hdr` renders the panorama into six faces, one quarter of its width on each side, then releases that source. `Procedural` dispatches `Shaders/Sky/ProceduralSky.slang` over the six faces from the same atmosphere, and `CloudField` uploads the cloud maps when `Cloud.Coverage` is above 0. The shape volume is packed into one RGBA8 atlas with a one-texel wrapped border. Pattern and profile stay separate RGBA8 images. All three share one clamp sampler and have no mip chain. Each directional light with `Atmosphere` set adds one single-scattering integral and a disk of `SunRadius` radians. The first eight such lights are kept, and a warning names any later light by `Index`. Image-based lighting samples that cubemap. The procedural sky background traces the atmosphere into a quarter-resolution target instead, so the horizon stays one line while the camera turns. The sky light's color and intensity scale image-based lighting convolved from the cubemap: irradiance, four prefiltered levels, and a BRDF lookup. Those results stay small equirectangular maps. Convolution clamps sample luminance to 16 so the sun does not saturate the half-float maps. The `Hdr` sky background samples the cubemap and keeps the original HDR range. The `Procedural` background does not sample it. BlinnPhong and Debug do not build this cubemap. `EvaluateIBL` is the shared function. Forward calls it from `ForwardLight.slang`. Deferred calls it from `DeferredLight.slang`. Occlusion scales only the diffuse image-based term. Both then run one post stack. Camera velocity, TAA resolve, bloom, exposure, and tonemap are compute dispatches. Each thread group is 8 by 8, and the filter math is unchanged. Camera velocity reconstructs world position with the jittered inverse view-projection, then projects that point with the unjittered current and previous view-projections. Mesh velocity reuses the camera-culled `InstanceScene` and draws into the motion target with an indirect mesh shader without clearing it. It rasterizes with the jittered view-projection so the motion pixels match the depth buffer, and it writes screen UVs from the unjittered current and previous view-projections with `noperspective`. `StoredViewProjection` saves the unjittered view-projection for the next frame's `PreviousViewProjection`. Tonemap uses the ACES 1.0 RRT and the Rec.709 output returned to D65, then the sRGB encode and a half-step dither. The swap chain cannot be written as an unordered-access view, so tonemap writes an RGBA8 target and copies that image to the UNORM back buffer. Shading, the sky, image-based lighting, TAA, and bloom all stay in linear scene color. The swap chain stays UNORM, so only the tonemap applies the encode. BlinnPhong and Debug cull the shared `InstanceScene` (slot 0) before their scene pass and draw straight to the back buffer. Sampled textures and samplers are allocated into shader-visible descriptor heaps that the shader indexes directly. Each instance group is one indirect `DispatchMesh`. The mesh shader reads the vertex buffer, three meshlet buffers, and the compacted visible instance buffer as root shader-resource views (`t0`–`t4`), selects its instance with `SV_GroupID.y`, tests the meshlet sphere, and emits at most 64 vertices and 124 triangles. The material's vertex shader is still compiled so reflection can build the constant layout. The pipeline that draws the section binds the mesh shader and the pixel shader, not that vertex shader. Opaque depth, shadow depth, and mesh velocity use their own mesh shaders and the same buffers. Instance culling and the procedural cubemap use `Dispatch`. The HDR cubemap, the sky background, image-based lighting, and the deferred light pass stay `Draw`. Post compute passes use `Dispatch`. ImGui stays `DrawIndexed`. The deferred fullscreen light constant is 480 bytes. It carries four point lights, two area lights, the sky light, image-based lighting indices, shadow settings, and `VirtualInfo`. Directional lights live in a structured buffer, and each record holds its own clip rows. Point and area face matrices are rebuilt in the shader. `RenderFrame` calls `UIManager::BeginFrame` before the queue, then `UIRender::Ensure` after `PrepareFrame`. `PopulateContext` passes that `UIRender` to the pass. Forward and Deferred call `UIRender::Draw` after post. BlinnPhong and Debug call it after the mesh pass. The draw uploads the font as an RGBA8 texture, writes ImGui vertices into a persistently mapped upload buffer, and uses one 256-byte constant slot per ImGui command for the projection, texture index, and sampler index. The pipeline is `Shaders/ImGui/ImGui.slang`, alpha blended, with depth off. It does not parse JSON or interpret material field names on its own.
- `RenderGraph` is rebuilt per frame. Passes declare named logical resources as reads or writes; compilation validates handles, duplicate declarations, missing producers and dependency cycles, then performs a stable topological sort. The graph executes callbacks in that order. It does not create textures, allocate descriptors, alias memory, or insert resource barriers. Existing RHI calls still own physical resources and perform state changes. The post stack builds a nested graph with separate camera velocity, mesh velocity, TAA resolve, exposure, bloom level, and tonemap nodes.
- `RHI` declares the device, adapter, swap chain, command list, fence, texture, sampler, shader, pipeline, descriptor, and buffer abstractions that backends implement. Vertex, constant, structured, storage (UAV), and meshlet buffers, sampled textures, and samplers addressed by descriptor indices are in use. Mesh groups are drawn with indirect `DispatchMesh` (`DrawMeshletsIndirect`) after compute culling and buffer barriers/transitions. Compute passes use `CreateComputePipeline` and `Dispatch`, and write structured, raw byte-address, or texture unordered-access views in the same shader-visible heap.
- `Shader` holds shader handles and the shader manager. It declares `IShaderCompiler` but does not know about materials. `ShaderManager::Register` deduplicates the vertex, fragment, material, and light paths together with that binding's scalar and texture field names. `LoadShaders` compiles `VertexMain` from the vertex file so the constant layout can be reflected. The section is drawn by a mesh shader in `Shaders/Mesh`, which emits the same vertex output. When the binding has a material file, the pixel compile first emits `MaterialSurfaceData` and `MaterialDescriptorIndices` from those field names. It then includes `Common/ForwardConstants.slang` or `Common/ForwardTexturedConstants.slang` for `ForwardFragment`, and `Common/PrincipledConstants.slang` or `Common/PrincipledTexturedConstants.slang` for `GBufferFragment` and the cutout shadow fragments. The material file, the light file when the binding has one, and the fragment file follow, and the compile looks up `PixelMain`. The Principled prefix is per-object data plus the surface parameters, so the shared vertex still matches. Forward constants add the point lights, area lights, sky light, and shadow indices after that prefix. Directional lights are a structured buffer. Per-object data stores that buffer's descriptor index and the light count. Slang reflection of that compile is the parameter layout. Bytecode stays in memory. There is no shader cache on disk.
- `UI` owns the interface data. `UIManager::Initialize` creates the ImGui context for the renderer named in `Renderer.json` and keeps a separate parameter block for that pipeline. Deferred and Forward each have Post, Light, and Insight. BlinnPhong and Debug have Insight only. The values live in `UIConfigManager` for the session and are not written back to JSON. `BeginFrame` always builds the frame-rate window when its switch is on. The settings panel starts hidden and is built only while it is visible. The Light page keeps Normal Bias. Whether a directional, point, or area light casts is `CastShadow` on that light. Normal Bias stays global. The panel order is Insight, then Light, then Post. `GetState` copies the active Deferred or Forward block into the snapshot that shadows, the sky, image-based lighting, and post read. BlinnPhong and Debug leave that snapshot at its defaults because those passes do not read it. This module does not create pipelines or submit GPU work.

`BaseApplication` lives in `Engine` and loads configuration before the selected platform continues initialization.

### RHI Backends

Each backend is a separate static library. It implements `Framework/RHI` and owns the graphics API it needs. The interface is drawn by `UIRender` in `Framework`, and the Win32 input backend stays in `WindowsPlatform`.

| Module | Host | Links | Status |
| --- | --- | --- | --- |
| `RHID3D12` | Windows | `d3d12`, `dxgi`, `dxguid` | Device, swap chain, command list, fence, pipeline, vertex, constant, structured, storage (DEFAULT+UAV), and meshlet buffers, direct and indirect mesh-shader `DispatchMesh`, compute pipelines and `Dispatch`, texture and buffer (structured/raw) unordered-access views, buffer transitions and UAV barriers, texture copies, RGBA8, RGBA8 sRGB, and RGBA32-float sampled textures, RGBA8 and RGBA16-float color targets, up to eight render targets, directly indexed descriptor heaps, depth, cube color targets, clamp and point-clamp samplers, per-frame RGBA8 texture upload, render target clear and present |
| `RHIVulkan` | Every host | Nothing yet | Empty implementation, not registered, no Vulkan SDK required |

Each backend exposes one registration function, such as `RegisterD3D12RHI()`, which `main` calls before the application starts. The D3D12 backend requires feature level 12_0, Shader Model 6.8, and mesh shaders. A device without mesh-shader support stops startup. The executable exports `D3D12SDKVersion` (`619`) and `D3D12SDKPath` (`.\D3D12\`) from `Source/Launch/D3D12/Private/D3D12Agility.cpp`, so the loader uses the Agility SDK runtime copied to `build/bin/D3D12/` (`D3D12Core.dll` and `d3d12SDKLayers.dll`) instead of the inbox `d3d12.dll`. It picks the high-performance hardware adapter that supports feature level 12_0, then checks the shader model. If either requirement fails, the engine logs the reason and the process exits. Sampled textures and samplers live in two shader-visible descriptor heaps. A non-mesh root signature is a single `b0` constant buffer, with `CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED` and `SAMPLER_HEAP_DIRECTLY_INDEXED`. A mesh-shader root signature keeps that constant buffer and adds five shader-resource views (`t0`–`t4`) for the vertex buffer, the three meshlet buffers, and the visible instance buffer. The descriptor heaps are set before the root signature. A draw indexes the heaps from the constant buffer. Each instance group is recorded with `ExecuteIndirect` using a `D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_MESH` command signature (12-byte stride), with `SV_GroupID.x` selecting the meshlet and `SV_GroupID.y` selecting the visible instance. Sky, fullscreen, ImGui, and compute dispatches do not use the mesh-shader resource views. A compute dispatch indexes the same heaps from `b0`, including the unordered-access views it writes. The backend consumes DXIL bytecode:

```text
.slang -> Slang -> DXIL (SM 6.8) -> D3D12
```

The engine requests `SLANG_DXIL` directly from the Slang API and passes the returned
bytecode to D3D12. It does not ask Slang for HLSL and does not invoke DXC itself.

The swap chain follows the window size. When the window is resized, the engine waits for the GPU and resizes the back buffers. While the window is minimized, rendering pauses and the application sleeps until the next window message.

When `DebugLayer` is enabled, the backend enables the D3D12 debug layer and forwards its warnings and errors to the engine log. Frames are fully synchronized: the CPU waits for the GPU after every present.

### ShaderCompiler

Compiles Slang shaders from `Shaders/` when a mesh or the sky is uploaded, and on the first frame when `UIRender` loads `Shaders/ImGui/ImGui.slang`. It uses only the Slang headers and loads `slang-compiler.dll` at runtime, so the engine has no link-time dependency on Slang. There is no shader cache: each launch reads the `.slang` sources again, and the bytecode is not written to disk. The compile roots are the vertex and fragment files named by the active renderer binding. Before the pixel includes, the compiler emits `MaterialSurfaceData` from the binding's `float`, `float2`, `float3`, and `float4` keys, and `MaterialDescriptorIndices` from its `texture` keys plus one shared `Sampler`. The pixel compile then includes the material file, the light file when the binding has one, and the fragment file, so `PixelMain` can call `EvaluateMaterial` and `EvaluateLight`. A material shader reads scalars as `Surface.<JsonKey>` and textures as `Descriptors.<JsonKey>`. A local `MaterialSurfaceData` in a material file is only there so the editor can resolve those names; the compile uses the struct generated from JSON. `ShadowSample.slang` keeps a local constant buffer for the same reason. `ForwardConstants.slang`, `ForwardTexturedConstants.slang`, and `DeferredLightConstants.slang` define `SHADOW_CONSTANTS_DEFINED`, so the runtime compile uses their buffers. Cube, sphere, and Suzanne share one Blinn-Phong path when their parameter names match. Principled uses `PureMaterial` for Plane, Sphere, Suzanne, and the default material, `TranslucentMaterial` for Cube, and `TextureMaterial` for the table. Forward and Deferred both compile those materials. The textured material samples the textures named in its JSON through `LoadResourceDescriptor` and `LoadSamplerDescriptor` in `Shaders/Common/DescriptorHeap.slang`. Those helpers emit `ResourceDescriptorHeap` and `SamplerDescriptorHeap`. The indices live in the `b0` constant buffer. `Shaders/Material` evaluates the surface into a `MaterialSample`. `GBufferFragment` calls `EvaluateMaterial` and packs that sample into the G-buffer. It does not call `EvaluateLight`. Opaque and cutout lighting is the later fullscreen pass in `Light/DeferredLight.slang`. `Shaders/Light` evaluates lighting for Blinn-Phong, Forward, and that fullscreen pass. `Shaders/BlinnPhong`, `Shaders/Principled`, `Shaders/Forward`, and `Shaders/Deferred` are the entry points. `Shaders/DebugRenderer` maps the world normal into color, and can also read `Surface` and `Descriptors` when that debug binding declares parameters. `Shaders/Sky` draws the environment map as the background. A mesh section whose material has no binding for the renderer selected in `Renderer.json` is not uploaded and is not drawn. A binding whose shader fails to compile, or whose reflected resources are missing, is replaced by `DefaultMaterial`.

The module implements `IShaderCompiler` and registers it with `RegisterSlangShaderCompiler()`. It resolves `slang_createGlobalSession` from the library and reaches everything else through Slang's COM interfaces. A vertex compile loads the module named after the vertex file. A pixel compile builds one source that prepends the generated parameter structs, then includes the material file, the light file when the binding has one, and the fragment file, loads that as a module, finds `PixelMain`, links it, and returns the bytecode. The sky shaders load as ordinary vertex and fragment modules. Post compute shaders load as standalone modules and look up `ComputeMain`. Slang diagnostics are included in the error message or logged as warnings.

`ShaderCompiler` is the only module that owns shader compiler runtimes. It declares the Slang DLLs and Slang's Windows DXIL backend dependencies in its `SHADOW_RUNTIME_DLLS` target property, and the executable copies whatever that property lists. The RHI backends never see compiler implementation details. They only report the bytecode format they consume through `RHIDevice::GetShaderFormat()`, such as DXIL for D3D12.

### Platform

Exactly one platform library is built.

| Host | Module | Responsibility |
| --- | --- | --- |
| Windows | `WindowsPlatform` | Creates and runs the Win32 window |
| Other systems | `EmptyPlatform` | Reports that the platform is unsupported |

Both modules supply the global application object consumed by Launch. Launch does not depend on a concrete platform type.

`WindowsApplication` uses the viewport configuration for the initial window client size and passes the window to the engine. Each tick it processes window messages first, measures the frame time, and renders only while the window is open. It forwards `WM_SIZE` to the engine and renders a frame for each one, so the image stays correct while the window is dragged. It ends the main loop when the window closes, and it releases the engine before destroying the window. `EmptyApplication` reports `Platform Unsupported` and then quits.

The camera is a fly camera. It starts at `(0, 4, 14)`, looking at the origin. **W** and **S** move along the view, **A** and **D** strafe, **E** moves up along world Y, and **Q** moves down. The mouse changes yaw and pitch. Speeds come from `MovementSetting` in `Engine.json`. The settings panel starts hidden, so the cursor is captured at startup. **Esc** releases the cursor and does not change the panel. A click captures it again only while the panel is hidden. **U** shows or hides the panel. Showing it releases the cursor and ignores camera movement until **U** hides it again. The panel lists Insight, then Light, then Post. Debug and BlinnPhong list Insight only. Insight's frame-rate switch draws the number at the top left through `UIRender`, including while the panel is hidden.

### Launch

Owns the process entry point. It initializes the application, ticks it until it quits, and then finalizes it. The executable links the platform library, the RHI backends, and `ShaderCompiler`.

### Config

`Config` holds runtime settings loaded at startup from `Config/`.

| File | Contents |
| --- | --- |
| `Engine.json` | `ViewportSetting`: resolution, aspect ratio, field of view, clip planes, background color, and clear mode. The window uses the resolution. The camera matrix is `Camera::Projection`: a 45 degree vertical field of view, near 0.1, and far 100. The JSON field of view and clip planes are parsed and are not read by that matrix. `MovementSetting`: forward, right, up, down, yaw, and pitch speeds |
| `Renderer.json` | `Renderer`: `BlinnPhongRenderer`, `DebugRenderer`, `ForwardRenderer`, or `DeferredRenderer`. `DefaultMaterial`: the `.material.json` used when a mesh material is missing or its binding does not match the shader. `RHISetting`: backend name (`D3D12`), VSync, debug layer, and back buffer count (2 to 8) |
| `Scene.json` | Scene meshes. Each mesh key is an `.asset.json` path. Each instance stores translation, rotation in radians as pitch, yaw and roll, and scale |
| `Light.json` | Lights. Each entry has a `Type` of `DirectLight`, `PointLight`, `AreaLight`, or `SkyLight`. `DirectLight`, `PointLight`, and `AreaLight` each require an integer `Index` starting at 0 within that type, plus `CastShadow`. `DirectLight` also requires `Atmosphere`. `SkyLight` has neither field. Positions, radii, and area width and height are meters |
| `Environment.json` | `Sky`, `Atmosphere`, `Cloud`, and `Fog`. `Sky.Mode` is `Hdr` or `Procedural`. `Hdr` turns `Sky.EnvironmentMap` into the cubemap, then releases the source texture, and the sky background samples that cubemap. `Procedural` does not decode `Sky.EnvironmentMap`. It dispatches one compute shader from the atmosphere fields for the image-based-lighting cubemap, and each frame traces the atmosphere and clouds at quarter resolution before the fullscreen pass samples that target. After that composite, exponential height fog uses `Atmosphere.ViewerHeight` and the view distance to fade the horizon sky and distant clouds. `Fog.Density` of 0 turns the fog off. The image-based-lighting cubemap does not include this fog. That cubemap feeds image-based lighting in both modes. `Cloud.Coverage` above 0 loads `Shape`, `Pattern`, and `Profile` as uncompressed DDS and marches the shell. Lengths in `Atmosphere`, `Cloud`, and `Fog.Height` are meters. `Cloud.Density` and `Fog.Density` are extinction per meter. BlinnPhong and Debug do not build the cubemap |

`JsonConfigParser` reads the five startup files and validates them before they enter `ConfigManager`. `ConfigManager` is the single store for those settings. Mesh and material description files are not cached there. `DescriptionParser` lives in `Asset` and parses them on demand into the data types declared in `AssetCore/Description.h`. Handles such as `MeshHandle` live in `AssetCore/AssetHandle.h`. Later changes to startup settings go through `ConfigManager` rather than through another copy of the settings.

Interface parameters are a separate runtime store, `UIConfigManager`, forwarded by `ConfigManager` without the JSON mutex. `UIConfigSetting` holds `DeferredUIParameter`, `ForwardUIParameter`, `BlinnPhongUIParameter`, and `DebugUIParameter`. Deferred and Forward each contain `InsightUIParameter`, a light parameter block, and a post parameter block. BlinnPhong and Debug contain `InsightUIParameter` only. Nothing in this store is read from or written to `Config/`.

## Third-Party Libraries

Each library is a separate CMake target. A module links only the libraries it uses.

| Library | Version | Target | Used by |
| --- | --- | --- | --- |
| RapidJSON | 1.1.0 | `RapidJSON` (header-only) | `ThirdPartyAdapter`, private. `Framework` calls `RapidJSONAdapter` |
| stb | see below | `Stb` (header-only) | `ThirdPartyAdapter`, private. `AssetCook` calls `STBAdapter` |
| cgltf | 1.15 | `Cgltf` (header-only) | `ThirdPartyAdapter`, private. `AssetCook` calls `CGLTFAdapter` |
| GLM | 1.0.3 | `GLM` (header-only) | `ThirdPartyAdapter`, private. Engine code uses `Mathematics` |
| meshoptimizer | 1.3 | `MeshOptimizer` (static) | `ThirdPartyAdapter`, private. `AssetCook` calls `MeshOptimizerAdapter` |
| Dear ImGui | 1.92.9b | `ImGui` (static, core only) | `ThirdPartyAdapter` and `Framework`, both private. `ImGuiAdapter.h` includes `imgui.h`, and `Framework` links `ImGui` so `UIRender` can include that header. `WindowsPlatform` reaches it through `ImGuiWin32` |
| | | `ImGuiWin32` (static) | `WindowsPlatform` |
| Slang | 2026.18.3 | `SlangHeaders` (headers only) | `ShaderCompiler` |
| ddspp | 1.13 | `DDSpp` (header-only) | `ThirdPartyAdapter`, private. `DDSAdapter` parses uncompressed DDS headers |
| DXC | 1.9.2609.5 | runtime DLLs only, Windows | `ShaderCompiler`, loaded by Slang |
| DirectX 12 Agility SDK | 1.619.6 | runtime DLLs, Windows | `ShadowEngine`, loaded by the D3D12 loader |

stb is compiled in `STBAdapter.cpp`, and cgltf is compiled in `CGLTFAdapter.cpp`. GLM is included only by `GLMAdapter.cpp`. `AssetCook` imports glTF and material images. A static mesh applies the glTF node transform. A skeletal mesh keeps bind-pose vertices, requires one skin, and writes the joints with the mesh. Both build missing normals, derives vertex color from position, then runs vertex-cache, overdraw, and vertex-fetch optimization, then builds meshlets of at most 64 vertices and 124 triangles with cone weight 0. Each meshlet is optimized locally. Its 8-bit triangle indices are expanded back to 32-bit vertex indices and concatenated in meshlet order. The record stores the index range, vertex count, bounding sphere, and normal cone. The expanded index count must match the source, or the cook fails. The 8-bit buffer is not written to disk. Texture mips are generated there. The cooked mesh is little-endian, magic `SEMS`. Static meshes are version 2. Skeletal meshes are version 3 and also store joints, inverse bind matrices, and four weights per vertex. Version 1 still loads with an empty meshlet list. The cooked texture is little-endian, magic `SETX`, version 1. The runtime decodes the environment HDR through `STBAdapter` only when `Sky.Mode` is `Hdr`, and does not cook it. `Procedural` skips that decode. `SlangAdapter.cpp` is compiled into `ShaderCompiler`. The ImGui Vulkan backend is not built while the Vulkan RHI is empty.

Slang ships only MSVC-built binaries. They work with the UCRT64 toolchain because Slang exposes a C entry point and COM-style interfaces, and its DLLs depend only on system libraries.

The engine uses neither the DXC API, headers, nor import libraries, and there is no engine-level HLSL compilation stage. DXC lives in `Source/ThirdParty/DXC/Windows` solely as Slang's downstream implementation dependency for its `SLANG_DXIL` target. The build copies `dxcompiler.dll` and `dxil.dll` for the target architecture from `bin/<arch>` next to the executable, and configuration fails if either file is missing. Slang may load `dxcompiler.dll` internally when it emits DXIL, and `dxcompiler.dll` loads `dxil.dll` to sign the result. Without them, shader compilation fails and the engine exits with a Slang diagnostic.

## Third-Party Notices

Vendored libraries remain under their own licenses. Their copyright notices stay with the files in `Source/ThirdParty`.

### RapidJSON

```text
Copyright (C) 2015 THL A29 Limited, a Tencent company, and Milo Yip.
```

RapidJSON is under the MIT License. The vendored tree also contains `msinttypes` r29, Copyright (c) 2006-2013 Alexander Chemeris, under the BSD License, and JSON.org data, Copyright (c) 2002 JSON.org, under the JSON License. Those extra components are not part of the engine build.

### stb

```text
stb_image         v2.30   Sean Barrett                        Public Domain
stb_image_write   v1.16   Sean Barrett                        Public Domain
stb_image_resize2 v2.18   Jeff Roberts and Jorge L Rodriguez  Public Domain
```

The upstream snapshot also includes a dual MIT / Unlicense text. These headers are provided with no warranty.

### cgltf

```text
Copyright (c) 2018-2021 Johannes Kuhlmann
```

cgltf is under the MIT License.

### GLM

```text
Copyright (c) 2005 - G-Truc Creation
```

GLM is under the Happy Bunny License or the MIT License.

### meshoptimizer

```text
Copyright (c) 2016-2026 Arseny Kapoulkine
```

meshoptimizer is under the MIT License.

### Dear ImGui

```text
Copyright (c) 2014-2026 Omar Cornut
```

Dear ImGui is under the MIT License.

### Slang

Slang is under the Apache License 2.0 with LLVM Exception. Its binaries bundle further components, such as glslang, SPIRV-Tools, LZ4, miniz, and mimalloc, whose licenses are in `Source/ThirdParty/Slang/LICENSES` and `Source/ThirdParty/Slang/third-party-notices`. Ship those notices with any build that includes the Slang DLLs.

### ddspp

```text
Copyright (c) 2018-2023 Emilio López
```

ddspp is under the MIT License. The engine vendors `ddspp.h` and that license. It reads the DDS header only. `DDSAdapter` turns the supported uncompressed formats into RGBA8. The cloud shape, pattern, and profile use that path and are not cooked to `.setex`.

### DirectX Shader Compiler

```text
(c) Microsoft Corporation
```

The DXC source is under the University of Illinois/NCSA Open Source License (`LICENSE-LLVM.txt`) and the MIT License (`LICENCE-MIT.txt`). The prebuilt release is also covered by the Microsoft Software License Terms for the DirectX Shader Compiler (`LICENSE-MS.txt`), which limit use to Windows and define which files may be redistributed. All three files are in `Source/ThirdParty/DXC/Windows`. Ship them with any build that includes `dxcompiler.dll` and `dxil.dll`.

### DirectX 12 Agility SDK

```text
(c) Microsoft Corporation
```

The Agility SDK is under the Microsoft Software License Terms for Microsoft DirectX, in `Source/ThirdParty/DirectX/AgilitySDK/LICENSE.txt`. The runtime redistributables are `D3D12Core.dll` and `d3d12SDKLayers.dll`. Ship that license with any build that includes them.
