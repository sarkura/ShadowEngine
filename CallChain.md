# 调用链

模型和着色器都在初始化里完成。着色器在启动时从 `Shaders/` 编译进内存，没有磁盘缓存，下次启动会重新编译。`ShaderManager::Register` 按顶点、片元、材质、光照路径，以及这份绑定声明的标量和贴图字段一起去重。模型段的绘制管线另外使用 `Shaders/Mesh` 里的网格着色器。`Renderer.json` 的 `Renderer` 选择 `BlinnPhongRenderer`、`DebugRenderer`、`ForwardRenderer` 或 `DeferredRenderer`。材质没有当前渲染器的绑定时，这一块在上传和收集队列时跳过。绑定编译失败，或反射出的资源对不上参数时，记一条警告，改用 `DefaultMaterial`，并改写对应模型资产里的材质路径。`Tick` 每帧更新摄像机，场景提供实体、材质实例和灯光，`Renderer::Sync` 用这些状态同步渲染代理。`Renderer::RenderFrame` 先调用 `UIManager::BeginFrame`，再调用 `CollectVisibleItems` 把代理收成 `RenderItem`，按网格段的世界 AABB 做视锥剔除，然后调用 `PrepareFrame`、`UIRender::Ensure`、`PopulateContext`，执行对应的 `RenderPass`，最后调用 `StoreFrameHistory`。网格着色器在这次 CPU 剔除之后，再按 meshlet 包围球对当前绘制的视图做一次测试。BlinnPhong 和 Debug 使用这三个钩子的空实现。Forward 在 `PrepareFrame` 里调用 `Renderer::SelectVisiblePointLights`，按球体测试点光并最多保留 4 盏，再调用 `SelectVisibleAreaLights`，保留视锥内的前两盏面光。方向光不做视锥测试，数量不限。天光仍只有一盏。`GlobalTexture.json` 里的环境 HDR 给 Forward 和 Deferred 用。运行时通过 `STBAdapter` 解码这张图。第一帧把它写成六个面的立方体贴图，天空和 IBL 卷积都采这张立方体贴图，然后释放全景。BlinnPhong 和 Debug 没有天空，也没有 IBL。Forward 和 Deferred 始终使用 `VirtualShadows`。方向光、点光和面光共用一张会按行变高的 D32 页图集，起步 2048×2048，最多 2048 页。BlinnPhong 和 Debug 不画阴影。四条渲染器都带 `UIRender`。`UIManager` 只保存界面数据并生成 ImGui 绘制列表。左上角的帧率数字和设置面板都由 `UIRender` 画进后缓冲。Deferred 和 Forward 的面板从上到下是 Insight、Light、Post。BlinnPhong 和 Debug 只有 Insight。设置面板默认隐藏，启动时锁定光标，按 U 切换。Light 里只留法线偏移。方向光、点光和面光是否投射阴影读各自的 `CastShadow`。这些参数只活在本次运行里，不写回 JSON。

## 主要模块

`Framework` 不依赖具体图形 API、着色器编译器或操作系统。Vulkan 仍是空壳。`UI` 提供数据，`Render/UIRender` 负责绘制。

| 模块 | 职责 | 边界 |
| --- | --- | --- |
| Config | `ConfigManager` 缓存 `Engine.json`、`Renderer.json`、`Scene.json`、`Environment.json` 和 `GlobalTexture.json`。`JsonConfigParser` 解析这五份启动配置。`DescriptionParser` 用 `LoadMeshDescription` 和 `LoadMaterialDescription` 把资产描述填进 `Description` | 不创建网格、贴图、材质或着色器。描述数据的类型在 `Asset/Description.h` |
| Asset | 用 `MeshHandle`、`TextureAssetHandle`、`SamplerHandle` 对外。`AssetRegistry` 按路径拥有网格、贴图和 `MaterialAsset`。`AssetManager` 读取已经 Cook 的 `.semesh` 和 `.setex`。环境 HDR 在运行时通过 `STBAdapter` 解码。不调用 cgltf 或 meshoptimizer。`.asset.json` 的 `source` 仍是导出时的 glTF 路径，加载时把扩展名换成 `.semesh`。每个网格段保存由顶点算出的本地 AABB，以及 `.semesh` 里的 meshlet。没有 meshlet 的段加载失败。`.texture.json` 在导入后把 `Source` 指向 `.setex`，`Encoding` 仍是 `sRGB` 或 `Linear`，编码记在 `TextureAsset` 上。sRGB 的 mip 在导入时于线性空间平均后再编码回去。环境贴图按 `GlobalTexture.json` 的 HDR 路径读成一张线性 RGBA32 浮点，不生成 mip。并登记着色器路径、创建 `Material` 和 `MaterialInstance`。参数是带类型的键值：`float`、`float2`、`float3`、`float4` 或 `texture`，键名就是着色器字段名 | 不解释材质参数含义，交给 `MaterialParameter`。编译由 `ShaderManager` 完成。不绘制。绑定失败时改用 `Renderer.json` 的 `DefaultMaterial`，并写回模型资产 |
| Material | `Material` 按渲染器名字保存 `ShaderHandle` 和反射出的 `MaterialParameterLayout`，不保存参数值。`MaterialInstance` 保存 `MaterialHandle` 和合并后的 `MaterialParameterBlock`，并保存 Forward 与 Deferred 绑定上的 `Surface`。绘制只读取当前渲染器的那一份。`Surface` 决定走哪一条通道，不是着色器常量。标量按 JSON 键放在参数块里。贴图是 `TextureAssetHandle`，所有贴图共用一个 `SamplerHandle`。`MaterialParameter` 从描述构建参数块，再从着色器反射构建 `MaterialParameterLayout`。`MaterialAsset` 拥有 `Material` | 不解析 JSON，不编译着色器，不上传 GPU 资源。运行时没有父实例链 |
| Shader | `ShaderHandle` 是索引。`ShaderManager::Register` 按顶点、片元、材质、光照路径，以及标量和贴图字段去重。`LoadShaders` 编译顶点文件里的 `VertexMain`。片元编译先按这些字段生成 `MaterialSurfaceData` 和 `MaterialDescriptorIndices`。`ForwardFragment` 接着包含 `ForwardConstants` 或 `ForwardTexturedConstants`，`GBufferFragment` 和镂空阴影包含 `PrincipledConstants` 或 `PrincipledTexturedConstants`。然后再包含材质文件、光照文件（如果有）和片元文件，然后找 `PixelMain` | 不知道材质参数的含义。材质按渲染器名字保存 `ShaderHandle` |
| Scene | 保存实体、材质实例句柄、变换、方向光、点光源、面光源和天光。实体提供 `MeshHandle` 和各材质槽的 `MaterialInstanceHandle`。方向光可以有多盏，每盏提供方向、颜色、强度、`Atmosphere`、`CastShadow` 和该类从 0 开始的 `Index`。同一类里 `Index` 不能重复。点光源可以有多盏，另外提供位置、半径、`CastShadow` 和自己的 `Index`。Forward 和 Deferred 在半径内的衰减是 `saturate(1 - (d²/r²)²)² / (d² + 1)`，`d` 是到光源的距离，`r` 是半径。到达半径及更远处为 0。面光源是单面矩形，提供位置、发光方向、宽、高、颜色、强度、半径、`CastShadow` 和自己的 `Index`。接收点在发光平面背面时贡献为 0，正面取矩形上最近点，再用同一套衰减和朝向该点的 GGX。场景有一盏天光，提供颜色和强度，没有 `Index`，再放一盏会加载失败 | 不构建渲染代理，不加载资产，不绘制。不依赖 `Render` |
| UI | `UIManager` 为 `Renderer.json` 选中的渲染器创建 ImGui 上下文，并保存那一条管线的参数。Deferred 和 Forward 各有 Post、Light 和 Insight。BlinnPhong 和 Debug 只有 Insight。设置面板默认隐藏。`BeginFrame` 在面板可见时生成设置窗口，帧率开关打开时始终生成左上角数字。`GetState` 把当前 Deferred 或 Forward 参数抄成阴影、天空、IBL 和后处理读取的快照。BlinnPhong 和 Debug 不读这份快照 | 不创建管线，不上传顶点，不提交命令列表 |
| Render | `Renderer` 是基类，负责上传、摄像机、同步、天空背景、`UIRender` 和 `RenderFrame`。`PrepareFrame`、`PopulateContext` 和 `StoreFrameHistory` 是三个虚函数。BlinnPhong 和 Debug 使用空实现，不准备天空、阴影、IBL 或后处理。Forward 和 Deferred 都重写这三个钩子。Deferred 另外创建 G-buffer 和全屏光照管线。`SyncRenderProxy` 读取场景状态，构建并同步 `RenderProxy`。`FillRenderQueue` 从代理生成 `RenderItem` 并放入 `RenderQueue`。`RenderItemFilter::Accept` 目前一律接受。没有当前渲染器绑定的材质在这里跳过。`CollectVisibleItems` 再用无抖动视锥测试网格段的世界 AABB，四个渲染器都走这一步。视锥外的网格段不进入后续绘制。meshlet 的包围球由网格着色器按当前绘制的视图测试，法线锥不参与剔除。`SelectVisiblePointLights` 测试点光球体。Forward 和 Deferred 各请求最多 4 盏。`SelectVisibleAreaLights` 保留视锥内的前两盏面光。方向光不参与视锥测试。天光仍只有一盏。上一帧世界矩阵按场景实体下标保存。`BlinnPhongRenderPass`、`DebugRenderPass`、`ForwardRenderPass` 和 `DeferredRenderPass` 消费队列。四条 Pass 都按反射偏移写入标量和描述符下标。`ForwardRenderPass` 再写入方向光结构化缓冲的下标和数量、视锥内最多 4 盏点光源、前两盏面光、那一盏天光、IBL 下标和阴影下标，并在共用物体数据里写入上一帧矩阵。第一帧把全景写成立方体贴图，再从这张立方体贴图卷积 IBL，然后释放全景。命令列表开始后先画阴影。Forward 再对不透明和镂空做深度预通道，半透明不进预通道。Deferred 把不透明和镂空写入 G-buffer，不做深度预通道。半透明不进阴影图，着色时不接收阴影。然后由 `DrawSkyBackground` 采样立方体贴图。Forward 的不透明和镂空用相等深度着色。Deferred 在天空之后做全屏光照，读取 G-buffer，不清除场景颜色，也不写深度。半透明排在着色之后，由远到近混合。阴影只有虚拟页这一套。产生阴影的方向光各有 4 级裁剪图，按 `Light` 数组顺序保留前 2 盏，更后面的仍然照亮但不占页。点光最多 4 盏、每盏 6 个 90 度面。面光最多 2 盏，各沿发光方向打一张 120 度透视。`CastShadow` 为假的点光和面光仍参与着色，不标记页。每级都是 8×8 张 128 的页。页级数是方向光裁剪级数加上固定的 24 个点光面和 2 个面光面。物理页放进一张起步 2048×2048 的 D32 图集，只按行增高，不缩小，最多 2048 页。方向光的标记停在 1792 页，最后 256 页留给点光和面光。页表宽 8，每个虚拟级占 8 行，每帧上传。着色按页内硬件深度做 3×3。天光和 IBL 不乘阴影。Forward 和 Deferred 都画进 HDR 场景颜色，再由同一套 Post 做 TAA、Bloom、曝光和 Tonemap。相机速度、TAA 解析、曝光、Bloom 和色调映射是计算着色器，网格速度仍是网格着色器。色调映射用 ACES 拟合曲线，结果先写入 RGBA8 的 UAV，再拷到后缓冲。BlinnPhong 与 Debug 直接画进后缓冲，再由 `UIRender::Draw` 把界面画进同一张后缓冲。Forward 和 Deferred 在 Post 之后调用同一次绘制。贴图和采样器放进两张可直接索引的描述符堆，下标写在 `b0`。模型段用 `DispatchMesh` 一次提交全部 meshlet | 不解析 JSON，不决定材质字段的含义。场景不读取渲染器 |
| RHI | 设备、交换链、缓冲、纹理、采样器、描述符堆、管线和命令列表。当前实现是 D3D12，要求 Shader Model 6.8 和网格着色器。采样贴图可以是 RGBA8、RGBA8 sRGB 或 RGBA32 浮点。sRGB 视图在采样时解码成线性颜色。Forward 和 Deferred 的场景颜色、运动向量、TAA 历史和 Bloom 目标是 RGBA16 浮点。G-buffer 的反照率和粗糙度目标是 RGBA8，法线目标是 RGBA16 浮点。颜色目标可以一次绑定最多八张。阴影深度是 D32。方向光、点光和面光共用一张起步 2048×2048、只按行增高的页图集，最多 2048 页。页表每帧用 `UploadTexture` 上传，宽 8，每个虚拟级占 8 行。方向光数组使用结构化缓冲和缓冲着色器资源视图。页表使用点钳制采样器。贴图和采样器放进两张可直接索引的描述符堆，着色器用常量槽里的下标访问。非网格根签名只有 `b0`。网格着色器的根签名在 `b0` 之后再绑定顶点缓冲和三份 meshlet 缓冲。网格段用 `DispatchMesh`，每个 meshlet 一组。后处理计算通道用 `Dispatch` 写入 UAV，采样状态同时包含像素和非像素着色器资源。天空、环境立方体、IBL、全屏光照和全屏三角形仍使用 `Draw`，ImGui 使用 `DrawIndexed` | `Framework` 的 RHI 头文件不出现 D3D12 或 Slang 的名字 |
| Engine | 按顺序创建上面的模块，加载场景和灯光，载入环境贴图，按渲染器名字初始化 `UIManager`，每帧驱动摄像机、渲染代理和绘制。关闭时先销毁 ImGui 上下文，再释放渲染器 | 不自己解析描述文件，也不自己打包材质参数 |

对象关系：

```text
Material
├── BlinnPhongRenderer -> ShaderHandle
├── DebugRenderer -> ShaderHandle
├── ForwardRenderer -> ShaderHandle
├── DeferredRenderer -> ShaderHandle
└── MaterialParameterLayout
MaterialInstance
├── BaseMaterial
└── MaterialParameterBlock
MaterialAsset
└── Material
RenderProxy
├── MeshHandle
├── MaterialInstanceHandle
├── DirectLight
├── PointLight
├── AreaLight
└── SkyLight
RenderItem
├── MeshHandle
├── MaterialInstanceHandle
└── World / NormalMatrix
MeshBatch
├── VertexBuffer / MeshletVertexIds / MeshletIndices / Meshlets
└── Pipeline
RenderQueue
└── RenderItem
```

没有写进材质描述的渲染器不会有对应的 `ShaderHandle`。`MeshBatch` 是初始化时上传的 GPU 网格。`RenderItem` 是这一帧要画的一份记录。

## 初始化

```text
main
  -> RegisterEngineModules
       -> RegisterD3D12RHI
       -> RegisterSlangShaderCompiler
  -> WindowsApplication::Initialize
       -> BaseApplication::Initialize
            -> ConfigManager::Initialize
       -> Engine::Initialize
            -> Engine::InitializeRHI
                 -> EngineModules::CreateRHIDevice
                 -> D3D12Device::Initialize
                 -> D3D12Device::CreateSwapChain
            -> ShaderManager::Initialize
                 -> EngineModules::CreateShaderCompiler
                 -> SlangShaderCompiler::Initialize
            -> AssetManager::LoadMesh
                 -> DescriptionParser::LoadMeshDescription
                 -> DescriptionParser::LoadMaterialDescription
                 -> MaterialParameter::BuildBlock
                 -> ShaderManager::Register
                 -> ShaderManager::Compile
                 -> MaterialParameter::BuildLayout
                 -> LoadCookedMesh
                 -> AssetManager::LoadTexture
                      -> DescriptionParser::LoadTextureDescription
                      -> LoadCookedTexture
            -> Scene::CreateEntity
            -> Scene::CreateDirectLight
            -> Scene::CreatePointLight
            -> Scene::CreateAreaLight
            -> Scene::CreateSkyLight
            -> AssetManager::LoadEnvironmentMap
                 -> STBAdapter::LoadImageFloat
            -> BlinnPhongRenderer、DebugRenderer、ForwardRenderer 或 DeferredRenderer
                 -> CreateShadowTechnique          仅 Forward 与 Deferred
                 -> Renderer::Initialize
                 -> Renderer::Sync
                      -> SyncRenderProxy
                 -> Renderer::UploadMesh
                      -> AssetManager::ResolveMesh
                      -> AssetManager::ResolveMaterialInstance
                      -> AssetManager::ResolveMaterial
                      -> ShaderManager::LoadShaders
                           -> ShaderManager::LoadShader
                                -> SlangShaderCompiler::Compile
                                -> D3D12Device::CreateShader
                      -> D3D12Device::CreateVertexBuffer
                      -> D3D12Device::CreateVertexBuffer   meshlet 顶点下标、图元索引和 meshlet 记录
                      -> D3D12Device::CreateGraphicsPipeline
                      -> MaterialParameter::GetTextureBinding
                      -> AssetManager::ResolveTexture
                      -> D3D12Device::CreateTexture
                      -> D3D12Device::CreateShaderResourceView
                      -> Renderer::UploadSampler
                           -> D3D12Device::CreateSampler
                 -> D3D12Device::CreateConstantBuffer
                 -> Renderer::Resize
                      -> D3D12Device::CreateDepthTexture
                 -> Renderer::UploadEnvironment   ForwardRenderer 与 DeferredRenderer
                      -> D3D12Device::CreateTexture
                      -> D3D12Device::CreateShaderResourceView
                      -> ShaderManager::LoadShaders
                      -> D3D12Device::CreateGraphicsPipeline
                      -> D3D12Device::CreateConstantBuffer
                 -> D3D12Device::CreateCommandList
            -> Renderer::SetCameraMoveSpeed
            -> UIManager::Initialize
       -> ImGui_ImplWin32_Init
```

`ConfigManager::Initialize` 读取 `Engine.json`、`Renderer.json`、`Scene.json`、`Environment.json` 和 `GlobalTexture.json`。`Renderer` 决定创建哪一个渲染器。Forward 和 Deferred 在构造时创建 `VirtualShadows`。`DefaultMaterial` 是材质绑定失败时的替换材质。`AssetManager::LoadMesh` 对场景里每个网格描述调用一次，并读取对应的 `.semesh`。同一份材质描述和同一张贴图只加载一次。材质描述里的每个渲染器绑定都会 `Register` 并编译一次。字段名不同的绑定不会共用一份字节码。`Scene::CreateEntity` 对每个实例调用一次。`Environment.json` 的 `Light` 按 `Type` 创建方向光、点光源、面光源或天光。`AssetManager::LoadEnvironmentMap` 通过 `STBAdapter` 解码环境 HDR。`Renderer::UploadMesh` 对每种网格调用一次，并跳过没有当前渲染器绑定的材质块。`ShaderManager::LoadShaders` 对实际上传的材质块调用一次。带贴图的材质才会创建纹理、在全局描述符堆里分配下标，并按共用的 `SamplerHandle` 创建采样器。`Renderer::UploadEnvironment` 在 Forward 和 Deferred 初始化时把读入的环境贴图上传成 RGBA32 浮点全景，并创建天空管线和天空常量缓冲。第一帧再写成立方体贴图并释放这张全景。`UIManager::Initialize` 按渲染器名字创建 ImGui 上下文，四条管线都会创建。`ImGui_ImplWin32_Init` 在这之后绑定窗口。面板默认隐藏，所以启动时锁定光标。

| 函数 | 调用方 | 作用 |
| --- | --- | --- |
| `RegisterEngineModules` | `main` | 登记 D3D12 后端和 Slang 编译器，后面按名字创建它们 |
| `RegisterD3D12RHI` | `RegisterEngineModules` | 注册 D3D12 设备工厂。此时还不创建设备 |
| `RegisterSlangShaderCompiler` | `RegisterEngineModules` | 注册 Slang 着色器编译器工厂。此时还不加载 DLL |
| `WindowsApplication::Initialize` | `main` | 读视口配置，创建 Win32 窗口，再启动引擎 |
| `BaseApplication::Initialize` | `WindowsApplication::Initialize` | 读取 `Config/` |
| `ConfigManager::Initialize` | `BaseApplication::Initialize` | 解析 `Engine.json`、`Renderer.json`、`Scene.json`、`Environment.json` 和 `GlobalTexture.json` |
| `Engine::Initialize` | `WindowsApplication::Initialize` | 创建图形设备、着色器管理、网格、场景、灯光、环境贴图和渲染器 |
| `Engine::InitializeRHI` | `Engine::Initialize` | 按 `Renderer.json` 创建 D3D12 设备和交换链 |
| `EngineModules::CreateRHIDevice` | `Engine::InitializeRHI` | 用前面注册的 D3D12 工厂创建出 `D3D12Device` |
| `D3D12Device::Initialize` | `Engine::InitializeRHI` | 选择显卡，创建设备和命令队列。进程导出 `D3D12SDKVersion` 与 `D3D12SDKPath`，从而加载 `D3D12/D3D12Core.dll`。设备要求 Shader Model 6.8 |
| `D3D12Device::CreateSwapChain` | `Engine::InitializeRHI` | 按窗口大小创建交换链和后缓冲 |
| `ShaderManager::Initialize` | `Engine::Initialize` | 创建 Slang 编译器，并指定 `Shaders/` 为着色器目录 |
| `EngineModules::CreateShaderCompiler` | `ShaderManager::Initialize` | 用前面注册的工厂创建出 `SlangShaderCompiler` |
| `SlangShaderCompiler::Initialize` | `ShaderManager::Initialize` | 加载 `slang-compiler.dll`，建立 Slang 会话 |
| `AssetManager::LoadMesh` | `Engine::Initialize` | 解析网格描述，读取 `.semesh`，为每个材质槽创建材质实例，记下该段顶点的本地 AABB 和 meshlet，返回 `MeshHandle`。meshlet 为空时失败 |
| `DescriptionParser::LoadMeshDescription` | `AssetManager::LoadMesh` | 读取 `.asset.json`，得到导出时的 glTF 路径和材质槽。加载把扩展名换成 `.semesh` |
| `DescriptionParser::LoadMaterialDescription` | `AssetManager::LoadMesh` | 读取 `.material.json`。`Type` 必须是 `Material`。表面键是 `Principled`、`BlinnPhong` 或 `Debug`。BlinnPhong 和 Debug 含 `Vertex`、`Fragment`、`Material`、`Parameters`，光照管线还可以含 `Light`。`Principled` 含 `Vertex`、`Material`、`Surface`（`Opaque`、`Cutout` 或 `Translucent`）和 `TwoSided`，不写片元和光照。加载后 `Principled` 展开成 `ForwardRenderer` 和 `DeferredRenderer`。`TwoSided` 为 false 时剔除背面，为 true 时保留两面，片元在背面翻转法线。BlinnPhong 和 Debug 不读这两个字段，网格管线同样剔除背面。每个参数声明一种类型：`float`、`float2`、`float3`、`float4` 或 `texture` |
| `MaterialParameter::BuildBlock` | `AssetManager::LoadMesh` | 按渲染器名字把 JSON 键值写入参数块。绘制时只读取当前渲染器那一份 |
| `ShaderManager::Register` | `AssetManager::LoadMesh` | 按顶点、片元、材质、光照路径和参数字段登记 `ShaderHandle`。相同的一组复用已有句柄 |
| `ShaderManager::Compile` | `AssetManager::LoadMesh` | 编译这份绑定，并用 Slang 反射得到参数布局。片元编译会先插入 JSON 生成的 `MaterialSurfaceData` 和 `MaterialDescriptorIndices`，再按片元路径包含 Forward 或 Principled 常量头 |
| `MaterialParameter::BuildLayout` | `AssetManager::LoadMesh` | 把反射结果收成 `MaterialParameterLayout`，再核对参数块里的标量和贴图 |
| `DescriptionParser::LoadTextureDescription` | `AssetManager::LoadTexture` | 读取 `.texture.json`。`Type` 必须是 `Texture`，另外含 `Source` 和 `Encoding`（`sRGB` 或 `Linear`）。导入后的 `Source` 指向 `.setex` |
| `AssetManager::LoadTexture` | `AssetManager::LoadMesh` | 按描述读取 `.setex`，把编码记到 `TextureAsset`，返回 `TextureAssetHandle`。同一份描述只加载一次。mip 已在文件里 |
| `Scene::CreateEntity` | `Engine::Initialize` | 按实例的平移、旋转和缩放放入场景，并记下网格句柄和材质实例句柄。同一网格可以有多份 |
| `Scene::CreateDirectLight` | `Engine::Initialize` | 放入一盏方向光。方向是光线前进的方向，另外保存颜色、强度、`Atmosphere`、`CastShadow` 和从 0 开始的 `Index`。可以继续放 |
| `Scene::CreatePointLight` | `Engine::Initialize` | 放入点光源。保存位置、颜色、强度、半径、`CastShadow` 和从 0 开始的 `Index` |
| `Scene::CreateAreaLight` | `Engine::Initialize` | 放入面光源。保存位置、发光方向、宽、高、颜色、强度、半径、`CastShadow` 和从 0 开始的 `Index` |
| `Scene::CreateSkyLight` | `Engine::Initialize` | 放入唯一的天光。保存颜色和强度。已经有一盏时失败。Forward 和 Deferred 用它缩放从环境 HDR 卷积出的 IBL |
| `AssetManager::LoadEnvironmentMap` | `Engine::Initialize` | 通过 `STBAdapter` 解码 `EnvironmentMap` 指向的 HDR，保存为 RGBA32 浮点贴图 |
| `Renderer::Sync` | `Engine::Initialize`、`Engine::Tick` | 让渲染器按当前场景同步渲染代理 |
| `SyncRenderProxy` | `Renderer::Sync` | 读取实体的网格句柄、材质实例句柄和变换，以及四种灯光，写入 `RenderProxy`。面光的切线由发光方向和世界上方向生成 |
| `CreateShadowTechnique` | Forward 与 Deferred 的构造 | 创建 `VirtualShadows` |
| `Renderer::Initialize` | `Engine::Initialize` | 先同步渲染代理，再解析网格句柄并上传，准备深度和常量缓冲。只有声明绘制天空的渲染器才上传环境贴图并创建天空管线，当前是 Forward 和 Deferred |
| `Renderer::UploadMesh` | `Renderer::Initialize` | 当前渲染器有绑定的材质槽才上传顶点、meshlet 缓冲和网格着色器管线。有贴图时把纹理和采样器写入全局描述符堆 |
| `ShaderManager::LoadShaders` | `Renderer::UploadMesh`、`Renderer::UploadEnvironment` | 按 `ShaderHandle` 编译 `VertexMain` 和 `PixelMain`。已经编译过则直接返回 |
| `ShaderManager::LoadShader` | `ShaderManager::LoadShaders` | 顶点编译顶点文件。片元先插入由参数生成的结构，再包含材质文件、光照文件（如果有）和片元文件，编译成 DXIL。结果只留在内存里 |
| `SlangShaderCompiler::Compile` | `ShaderManager::LoadShader` | 调用 Slang，直接输出 DXIL |
| `D3D12Device::CreateShader` | `ShaderManager::LoadShader` | 把 DXIL 包成 D3D12 着色器 |
| `MaterialParameter::GetTextureBinding` | `Renderer::UploadMesh` | 从参数块取出全部贴图句柄和共用的 `SamplerHandle` |
| `AssetManager::ResolveTexture` | `Renderer::UploadMesh` | 用贴图句柄取回 `TextureAsset` |
| `D3D12Device::CreateTexture` | `Renderer::UploadMesh`、`Renderer::UploadEnvironment` | 把贴图上传到 GPU。sRGB 材质贴图用 `R8G8B8A8_UNORM_SRGB`，线性材质贴图用 `R8G8B8A8_UNORM`，环境全景是一张 RGBA32 浮点，Forward 和 Deferred 随后写成六个面的 RGBA32 立方体贴图 |
| `D3D12Device::CreateShaderResourceView` | `Renderer::UploadMesh`、`Renderer::UploadEnvironment`、`PostProcess::Ensure` | 在同一张 CBV/SRV/UAV 堆里为这张贴图分配一个着色器资源下标 |
| `D3D12Device::CreateUnorderedAccessView` | `PostProcess::Ensure` | 在同一张堆里为后处理写入目标分配 UAV 下标。运动缓冲同时保留渲染目标视图 |
| `D3D12Device::CreateComputePipeline` | `PostProcess::Ensure` | 用 `ComputeMain` 的 DXIL 创建计算管线。根签名仍是 `b0`，并直接索引两张描述符堆，不带输入装配标志 |
| `Renderer::UploadSampler` | `Renderer::UploadMesh` | 按参数块里的 `SamplerHandle` 创建或复用 GPU 采样器 |
| `D3D12Device::CreateSampler` | `Renderer::UploadSampler`、`Renderer::UploadEnvironment` | 在全局采样器堆里创建线性过滤、重复寻址的采样器。同一个句柄只创建一次 |
| `D3D12Device::CreateVertexBuffer` | `Renderer::UploadMesh` | 上传顶点，以及 meshlet 顶点下标、展开后的图元索引和 meshlet 记录。顶点含位置、法线、由位置生成的颜色和纹理坐标。记录含索引范围、顶点数量和包围球 |
| `D3D12Device::CreateGraphicsPipeline` | `Renderer::UploadMesh`、`Renderer::UploadEnvironment`、`ForwardRenderer::PrepareFrame` | 网格管线打开深度测试，正面按逆时针。Forward 的不透明和镂空使用相等比较且不写深度，深度预通道单独写深度并关掉颜色写入，半透明使用小于等于、不写深度并混合。Deferred 的不透明和镂空写三张颜色目标和深度，半透明使用小于等于、不写深度并混合。BlinnPhong 和 Debug 仍是小于比较并写深度。Forward 和 Deferred 的天空和半透明画进 RGBA16 场景颜色。后处理计算目标另建 UAV：运动、历史、Bloom 和曝光是 RGBA16 浮点，色调映射是与交换链相同的 RGBA8。BlinnPhong 和 Debug 画进交换链格式。天空管线不写深度，深度格式仍是 `D32_Float`。阴影管线不绑定颜色目标，只写 `D32_Float` |
| `D3D12Device::CreateDepthTexture` | `Renderer::Resize` | 创建与窗口同尺寸的深度纹理。资源是 `R32` 无类型，深度视图仍是 `D32_Float`。同一张资源还有 `R32_Float` 的着色器资源视图，Forward 和 Deferred 的光照与后处理按这个视图采样 |
| `D3D12Device::CreateConstantBuffer` | `Renderer::Initialize`、`Renderer::UploadEnvironment` | 物体常量按绘制数量创建，每个材质块占 1024 字节。Forward 的天空另有 256 字节常量缓冲。Deferred 全屏光照另有 480 字节常量缓冲 |
| `D3D12Device::CreateStructuredBuffer` | `Renderer::UploadDirectLights` | 方向光数组。上传堆上的结构化缓冲，每元素 304 字节，含方向、颜色、`Atmosphere`、`CastShadow` 和四级裁剪行。缓冲着色器资源视图给出描述符下标 |
| `Renderer::Resize` | `Renderer::Initialize` | 按窗口大小创建深度缓冲 |
| `Renderer::UploadEnvironment` | Forward 与 Deferred 的 `Renderer::Initialize` | 上传环境贴图，编译 `Sky/SkyVertex.slang` 和 `Sky/SkyFragment.slang`，创建天空管线 |
| `D3D12Device::CreateCommandList` | `Renderer::Initialize` | 创建用来记录绘制命令的命令列表。网格段通过 `DispatchMesh` 提交，不使用间接绘制命令签名 |
| `Renderer::SetCameraMoveSpeed` | `Engine::Initialize` | 把 `Engine.json` 里的前后、左右、上升、下降速度交给摄像机 |
| `UIManager::Initialize` | `Engine::Initialize` | 为当前渲染器创建 ImGui 上下文。四条渲染器都会初始化。面板默认隐藏 |
| `ImGui_ImplWin32_Init` | `WindowsApplication::Initialize` | 引擎创建上下文之后绑定 Win32 窗口。关闭时先解除这个绑定，再由 `UIManager::Shutdown` 销毁上下文，然后才释放渲染器 |
| `WindowsApplication::CaptureMouse` | `WindowsApplication::Initialize`、`OnKey` | 面板隐藏时锁定光标。启动时面板隐藏，所以在这里锁定。U 显示面板或 Esc 时释放，U 再次隐藏后重新锁定 |

## 渲染

```text
main 循环
  -> WindowsApplication::Tick
       -> WindowsApplication::AdvanceTime
       -> Engine::SetCameraMotion
       -> BaseApplication::Tick
            -> Engine::Tick
                 -> Renderer::UpdateCamera
                      -> Camera::AddLook
                      -> Camera::Move
                 -> Renderer::Sync
                      -> SyncRenderProxy
                 -> Renderer::RenderFrame
                      -> UIManager::BeginFrame
                           -> 平台帧回调              Windows 上是 ImGui_ImplWin32_NewFrame
                           -> ImGui::NewFrame
                           -> BuildRenderSettingsPanel   面板可见时。顺序是 Insight、Light、Post
                           -> BuildFrameRateReadout      Insight 的帧率开关打开时，面板隐藏也生成
                           -> ImGui::Render
                      -> Renderer::CollectVisibleItems
                           -> FillRenderQueue
                                -> RenderQueue::Clear
                                -> RenderQueue::Add
                           -> 网格段世界 AABB 视锥剔除
                      -> Renderer::PrepareFrame
                           -> Renderer::SelectVisiblePointLights   Forward 与 Deferred。点光球体测试后最多 4 盏
                           -> Renderer::SelectVisibleAreaLights    Forward 与 Deferred。面光按作用范围测试后保留前两盏
                           -> ImageBasedLighting::Ensure   Forward 与 Deferred，第一次绘制前卷积环境贴图
                           -> ShadowTechnique::Ensure       Forward 与 Deferred。创建起步 2048×2048 的页图集、按级数变高的页表和点钳制采样器
                           -> ShadowTechnique::Prepare      Forward 与 Deferred。摆四级方向光裁剪、点光的六个面和面光的一张透视，并分配物理页
                      -> UIRender::Ensure
                      -> Renderer::PopulateContext
                      -> D3D12CommandList::Begin
                      -> BlinnPhongRenderPass::Execute
                         或 DebugRenderPass::Execute
                         或 ForwardRenderPass::Execute
                         或 DeferredRenderPass::Execute
                           -> RHIBuffer::Update
                           -> RenderGraph::AddPass
                                -> Scene / UI                         BlinnPhong 与 Debug
                                -> Shadows / DepthPrepass / Scene     Forward
                                -> Shadows / GBuffer / Sky / Lighting / Translucency  Deferred
                                -> PostProcess::Draw
                                     -> RenderGraph::AddPass
                                          -> CameraVelocity / MeshVelocity / TAAResolve
                                          -> ExposureLuminance / ExposureReduce / ExposureAdapt
                                          -> BloomExtract / BloomDownsample / BloomUpsample
                                          -> Tonemap                 Dispatch 后 CopyTexture 到后缓冲
                           -> RenderGraph::Compile
                           -> RenderGraph::Execute
                           -> ShadowTechnique::Record       Forward 与 Deferred。先上传页表，再按 128 的页视口绘制方向光、点光面和面光
                           -> 深度预通道                仅 Forward，只清深度、不写颜色
                           -> G-buffer                  仅 Deferred，不透明和镂空写入三张颜色目标和深度
                           -> D3D12CommandList::BeginRenderPass
                           -> D3D12CommandList::SetViewport
                           -> D3D12CommandList::SetScissor
                           -> DrawSkyBackground          Forward 与 Deferred
                                -> D3D12CommandList::SetPipeline
                                -> D3D12CommandList::BindShaderResources
                                -> D3D12CommandList::SetConstantBuffer
                                -> D3D12CommandList::Draw
                           -> D3D12CommandList::SetPipeline
                           -> D3D12CommandList::BindShaderResources
                           -> D3D12CommandList::SetVertexBuffer
                           -> D3D12CommandList::SetConstantBuffer
                           -> D3D12CommandList::DrawMeshlets
                           -> D3D12CommandList::EndRenderPass
                           -> Deferred 全屏光照         仅 DeferredRenderPass，天空之后读取 G-buffer，不清除场景颜色，不写深度
                           -> UIRender::Draw                四条 Pass。Forward 和 Deferred 在 Post 之后，BlinnPhong 和 Debug 在网格之后
                      -> D3D12CommandList::End
                      -> D3D12Device::SubmitCommandList
                      -> D3D12SwapChain::Present
                      -> D3D12Device::WaitIdle
                      -> Renderer::StoreFrameHistory   Forward 与 Deferred 重写，按场景实体下标保存世界矩阵
```

`RenderGraph` 是帧内调度器。`ImportResource` 表示已有外部资源，`CreateResource` 表示这一帧由某个节点产生的逻辑版本。节点声明读写后，`Compile` 检查无效句柄、同一节点重复读写、未产生就读取和依赖环，并用稳定拓扑排序生成执行顺序。`Execute` 依次调用节点回调，任一节点失败就停止本帧。当前版本不创建物理纹理，不回收描述符，不做内存别名，也不插入 Barrier；`BeginRenderPass`、`UseAsShaderResource`、`UseAsUnorderedAccess` 和 `CopyTexture` 等现有 RHI 调用继续负责资源状态。

`Tick` 先处理窗口消息，再计这一帧的时间。`Renderer::CollectVisibleItems` 先调用 `FillRenderQueue`。它丢掉没有当前渲染器绑定的材质块，并给每个条目记下场景实体下标。`RenderItemFilter` 目前不另外剔除。然后用无抖动视锥测试网格段：本地 AABB 乘上世界矩阵得到世界 AABB。四个渲染器都走这一步，视锥外的网格段不进入后续绘制。网格着色器再按 meshlet 包围球测试这次绘制的视图，法线锥不参与。Forward 和 Deferred 的 `PrepareFrame` 再调用 `Renderer::SelectVisiblePointLights`，点光按球体测试，视锥内按场景顺序最多保留 4 盏，然后 `SelectVisibleAreaLights` 保留前两盏面光。方向光不做这个测试，天光仍只有一盏。留下的每一块使用自己的常量槽，并各调用一次 `DrawMeshlets`，用 `DispatchMesh` 画出这一段的 meshlet。Forward 在深度预通道之前先画阴影。产生阴影的方向光各是以摄像机为中心的 4 级裁剪图，世界范围是 8、16、32、64，并对齐到页。点光每盏 6 个 90 度面，顺序是 +X、-X、+Y、-Y、+Z、-Z。面光最多两盏，各沿矩形法线打一张 120 度透视。每级都是 8×8 张 128 纹素的虚拟页。页级数是产生阴影的方向光裁剪级数加上 24 个点光面和 2 个面光面。CPU 按投射物包围盒分配物理页，方向光在前，然后是点光，最后是面光。图集起步是 16×16 页，也就是 2048×2048 的 D32，只按行增高，不缩小，最多 2048 页。方向光标记停在 1792 页。`CastShadow` 为真的方向光按数组顺序保留前两套裁剪，其余方向光仍然照亮。点光和面光的 `CastShadow` 为假时不标记页。超出盏数或页数时，日志按类型和 `Index` 指出是哪一盏。页表宽 8，每个虚拟级 8 行，每帧上传。页内深度用 Load 读取，接收点深度小于等于阴影深度时记为受光，3×3 的每一脚重新解析所在虚拟页。页表用点钳制采样。点光和面光的投影矩阵在着色器里按光源重建，不写入 1024 字节的物体常量槽。没有被标记的页保持全亮。半透明不写入阴影图，着色时把阴影图下标写成无效值，方向光、点光和面光因此保持全亮。镂空在阴影图里使用和着色相同的 `Opacity`、`CutoutThreshold` 裁剪。单面投射物剔除背面，双面保留两面。采样点沿法线往光源挪一段，避免平面把自己的轮廓采成阴影边。没有阴影图的光保持全亮。天光和 IBL 不乘阴影。BlinnPhong 和 Debug 不画这些图。Forward 和 Deferred 在第一帧先把全景画成六个面的 RGBA32 立方体贴图，面宽是全景宽度的四分之一，然后释放全景。辐照度、四张预滤波环境和一张 BRDF 查找表从这张立方体贴图卷积，结果仍是小尺寸等距柱状图。卷积时把采样亮度压到 16，避免太阳像素在半精度 IBL 里饱和成亮块。天空背景采样立方体贴图，保留原始 HDR。BlinnPhong 和 Debug 不执行这一步。`ForwardRenderPass` 在深度预通道之前已经画完阴影图。不透明和镂空进入深度预通道，只写深度，不写颜色，常量槽与后面的着色相同。镂空的预通道和着色都走这份材质的片元着色器：`CutoutThreshold` 大于 0 时，`Opacity` 低于阈值的像素被丢掉。半透明不进预通道。接着只清场景颜色，不清深度。天空是一个覆盖全屏的三角形，不写深度。不透明和镂空用相等深度测试盖在天空前面，并且不再写深度。半透明排在它们后面，按离摄像机由远到近排序，用小于等于的深度测试、不写深度，并按 `Opacity` 做透明度混合。`EvaluateMaterial` 写出这两个数。不透明材质保持 `Opacity` 为 1、`CutoutThreshold` 为 0。`DeferredRenderPass` 不做深度预通道。不透明和镂空调用同一个 `EvaluateMaterial`，把 `MaterialSample` 打包进 G-buffer：A 是线性反照率和金属度，B 是世界空间法线，C 是粗糙度和遮蔽。`Opacity` 和 `CutoutThreshold` 只用于裁剪，不写入。自发光保持 0，也不写入。天空仍画进场景颜色且不读 G-buffer。全屏光照从深度和逆视图投影还原世界坐标，深度仍为清除值的像素直接丢弃，方向光、点光、面光和 `EvaluateIBL` 写入场景颜色，不清除颜色也不写深度。半透明在这之后用 Forward 片元绘制，不投射也不接收阴影。天空和几何体都画进 RGBA16 场景颜色，投影带有 TAA 抖动。方向光、点光和面光使用 GGX。点光在半径内的衰减是 `saturate(1 - (d²/r²)²)² / (d² + 1)`，到达半径及更远处为 0。天光的颜色和强度缩放 `EvaluateIBL`，遮蔽只乘在漫反射环境光上。画完后 `PostProcess::Draw` 先用计算着色器按深度写满相机运动，再用网格着色器按上一帧世界矩阵覆盖物体像素，然后用计算着色器做 TAA、按画面平均对数亮度适配曝光，并做四层 Bloom。色调映射仍用该曝光做 ACES 拟合，压到 0 到 1，再编码成 sRGB，写入 RGBA8 UAV 后拷进 UNORM 后缓冲。`BlinnPhongRenderPass` 和 `DebugRenderPass` 清屏后直接画进后缓冲，没有天空，没有深度预通道，也没有 Post。`SetPipeline` 在设置根签名之前绑定两张描述符堆。天空、全屏和计算管线的根签名只有 `b0`。网格着色器管线在 `b0` 之后绑定顶点缓冲和三份 meshlet 缓冲。四条 Pass 都先写入 368 字节的物体数据，里面包含上一帧视图投影和上一帧世界矩阵。`BlinnPhongRenderPass` 和 `DebugRenderPass` 把当前矩阵填进上一帧字段，不再另开 Post。`BlinnPhongRenderPass` 的这段数据里有视图投影、世界矩阵、法线矩阵、摄像机位置和那一盏方向光，再按反射偏移写入标量和描述符下标。`DebugRenderPass` 写入视图投影、世界矩阵和法线矩阵，同样按反射偏移写入这份调试材质声明的标量和描述符。`ForwardRenderPass` 和 `DeferredRenderPass` 把真实的上一帧矩阵写进同一段前缀。Deferred 的不透明和镂空只写这段前缀和材质参数。布局里有 `ForwardDirectLight.Direction` 的半透明绑定才继续写灯光、IBL 和阴影，并把阴影图下标写成无效。全屏光照另用 704 字节常量，含一盏面光、四级裁剪矩阵和 VirtualInfo，下标指向三张 G-buffer 和深度。上一帧世界矩阵按场景实体下标读取。这一帧绘制成功后，每个实体的当前世界矩阵都存下来，不按留下的绘制顺序压缩。第一帧把当前矩阵填进上一帧字段。接着按反射出的字段名写入那一盏方向光、视锥内最多 4 盏点光源、第一盏面光、那一盏天光、IBL 贴图和采样器下标，以及四级裁剪矩阵、VirtualInfo、阴影图、页表和采样器下标。四条 Pass 在提交前调用 `UIRender::Draw`。Forward 和 Deferred 排在 Post 之后，BlinnPhong 和 Debug 排在网格之后。字体贴图画成 RGBA8，顶点缓冲保持映射，每个 ImGui 命令使用一个 256 字节常量槽。TAA、曝光和 Bloom 的数值来自当前管线的界面参数，上面列出的是默认值。

| 函数 | 调用方 | 作用 |
| --- | --- | --- |
| `WindowsApplication::Tick` | `main` 循环 | 处理窗口消息。面板隐藏时采样鼠标、WASD、E 和 Q，再进入这一帧。U 只切换面板，Esc 只释放光标 |
| `WindowsApplication::AdvanceTime` | `WindowsApplication::Tick` | 用性能计数器得到帧间隔 |
| `Engine::SetCameraMotion` | `WindowsApplication::Tick` | 把本帧的移动和转向交给引擎。面板可见时这三个轴和转向都是 0 |
| `BaseApplication::Tick` | `WindowsApplication::Tick` | 把这一帧转给 `Engine::Tick` |
| `Engine::Tick` | `BaseApplication::Tick` | 渲染没有暂停时更新摄像机，写出渲染代理，并调用 `RenderFrame` |
| `Renderer::UpdateCamera` | `Engine::Tick` | 按本帧输入转向并移动摄像机 |
| `Camera::AddLook` | `Renderer::UpdateCamera` | 用鼠标增量改变偏航和俯仰。增量已乘过 `YawSpeed` 和 `PitchSpeed` |
| `Camera::Move` | `Renderer::UpdateCamera` | W/S 沿视线移动，A/D 沿右方向平移，E 沿世界上方向上升，Q 下降 |
| `Renderer::Sync` | `Engine::Tick` | 用这一帧的实体、材质实例和灯光同步渲染代理 |
| `Renderer::RenderFrame` | `Engine::Tick` | 四个渲染器共用。准备 UI、队列和上下文后打开命令列表，调用当前 Pass 注册并执行 RenderGraph；成功后关闭、提交、Present、等待空闲、保存帧历史并递增帧号 |
| `RenderGraph::ImportResource` / `CreateResource` | 各条 `Execute`、`PostProcess::Draw` | 建立只用于依赖描述的逻辑资源；前者表示已有外部资源，后者表示帧内产物 |
| `RenderGraph::AddPass` | 各条 `Execute`、`PostProcess::Draw` | 注册节点名称、读写集合和执行回调 |
| `RenderGraph::Compile` | `RenderGraph::Execute` | 校验声明，建立 RAW、WAR、WAW 依赖并做稳定拓扑排序 |
| `RenderGraph::Execute` | 各条 `Execute`、`PostProcess::Draw` | 按编译顺序执行节点；失败时返回带节点名的诊断 |
| `UIManager::BeginFrame` | `Renderer::RenderFrame` | 上下文有效时先调用平台注册的帧回调，再调用 `ImGui::NewFrame`。Windows 的回调是 `ImGui_ImplWin32_NewFrame`，由 `WindowsApplication` 在初始化 Win32 后端之后注册。面板可见时画设置窗口，帧率开关打开时画左上角数字，然后 `ImGui::Render` |
| `UIRender::Ensure` | `Renderer::RenderFrame` | 第一次创建 `Shaders/ImGui/ImGui.slang` 的管线、钳制采样器、点钳制采样器，以及 256 个 256 字节的常量槽。之后直接返回 |
| `UIRender::Draw` | `Execute` | 上传字体贴图，把 ImGui 顶点写入保持映射的上传缓冲，每个绘制命令占一个常量槽，写入投影、贴图下标和采样器下标。不写深度，开启透明度混合，画进当前后缓冲 |
| `Renderer::PrepareFrame` | `Renderer::RenderFrame` | 默认返回真。Forward 在这里创建深度预通道管线。Forward 和 Deferred 都生成环境立方体贴图和 IBL，准备阴影与后处理，选出点光和面光，并计算 TAA 抖动。Deferred 另外准备 G-buffer 和全屏光照管线 |
| `Renderer::PopulateContext` | `Renderer::RenderFrame` | 填入设备、交换链、常量、深度、相机和方向光数组。Forward 和 Deferred 再填入点光、面光、天光、阴影、IBL、场景颜色、抖动和上一帧矩阵。Deferred 再填入三张 G-buffer 和全屏光照管线 |
| `Renderer::StoreFrameHistory` | `Renderer::RenderFrame` | 默认空。Forward 和 Deferred 按场景实体下标保存这一帧的世界矩阵 |
| `Renderer::CollectVisibleItems` | `Renderer::RenderFrame` | 收集队列，再用无抖动视锥剔除世界 AABB 在视锥外的网格段 |
| `Renderer::SelectVisiblePointLights` | Forward 与 Deferred 的 `PrepareFrame` | 按球体保留视锥内的点光，再按调用方给出的上限截断。两边都传入 4。方向光和天光不进入这里 |
| `Renderer::SelectVisibleAreaLights` | Forward 与 Deferred 的 `PrepareFrame` | 按作用范围保留视锥内的面光，再截到 2 盏 |
| `FillRenderQueue` | `Renderer::CollectVisibleItems` | 从 `RenderProxy` 构建 `RenderItem`，并记下场景实体下标。材质没有当前渲染器的 `ShaderHandle` 时跳过这一块 |
| `RenderQueue::Clear` | `FillRenderQueue` | 清空上一帧的条目 |
| `RenderQueue::Add` | `FillRenderQueue` | 保存这一帧的 `RenderItem` |
| `RenderQueue::Assign` | `Renderer::CollectVisibleItems` | 用通过世界 AABB 测试的网格段替换队列 |
| `BlinnPhongRenderPass::Execute` | `Renderer::RenderFrame` | 注册并执行 `BlinnPhong.Scene -> BlinnPhong.UI`；场景节点写常量并遍历队列 |
| `DebugRenderPass::Execute` | `Renderer::RenderFrame` | 注册并执行 `Debug.Scene -> Debug.UI`；场景节点写调试材质常量并遍历队列 |
| `ForwardRenderPass::Execute` | `Renderer::RenderFrame` | 注册并执行阴影、深度预通道、场景、后处理和 UI 节点；节点内部保留原有资源状态切换 |
| `DeferredRenderPass::Execute` | `Renderer::RenderFrame` | 注册并执行阴影、G-buffer、天空、全屏光照、半透明、后处理和 UI 节点 |
| `DrawSkyBackground` | `ForwardRenderPass::Execute`、`DeferredRenderPass::Execute` | 用带抖动的逆视图投影把全屏像素还原成方向，采样环境立方体贴图。颜色保持线性。Deferred 在 G-buffer 之后、全屏光照之前调用，不读取 G-buffer |
| `PostProcess::Draw` | `Forward.Post`、`Deferred.Post` | 建立并执行嵌套 RenderGraph。按 UI 开关用 `Dispatch` 跑相机速度、TAA 解析、曝光和 Bloom，线程组是 8×8。网格速度在相机速度写满运动缓冲之后绘制，不清运动缓冲。色调映射是 ACES 拟合曲线，`Dispatch` 写入 RGBA8 UAV，再 `CopyTexture` 到后缓冲 |
| `RHIPipelineLayout::WriteScalars` | `Execute` | 按反射偏移把参数块里的 `float`、`float2`、`float3`、`float4` 写入这一块的常量槽 |
| `RHIPipelineLayout::WriteDescriptors` | `Execute` | 按反射偏移写入贴图下标和共用采样器下标。没有贴图的绑定不写这一段 |
| `RHIPipelineLayout::WriteUniform` | `ForwardRenderPass::Execute`、`DeferredRenderPass::Execute` | 按反射出的字段名写入 `ForwardPointLight[n]`、`ForwardAreaLight[n]`、`ForwardSkyLight` 和阴影下标。方向光不在这份常量里，物体常量写入结构化缓冲下标和数量。点光按槽位写入，面光写入前两盏。Deferred 只在布局含有这些字段时写入，也就是半透明 |
| `RHIPipelineLayout::WriteDescriptorIndex` | `ForwardRenderPass::Execute`、`DeferredRenderPass::Execute` | 按反射偏移写入辐照度、四张预滤波环境、BRDF 查找表、环境采样器、BRDF 采样器、阴影图、页表和页采样器下标。半透明把阴影图和页表下标写成无效 |
| `VirtualShadows::Ensure` | Forward 与 Deferred 的 `PrepareFrame` | 创建起步 2048×2048 的页图集、按级数变高的页表和点钳制采样器。图集只加行，不缩小，最多 2048 页 |
| `VirtualShadows::Prepare` | Forward 与 Deferred 的 `PrepareFrame` | 以摄像机为中心，为 `CastShadow` 为真的前两盏方向光各摆 4 级裁剪，世界范围 8、16、32、64。再为最多 4 盏点光各标 6 个面，并为最多两盏面光各标一张 120 度透视。`CastShadow` 为假的灯不标记页。方向光标记停在 1792 页。按投射物包围盒分配物理页，并写入页表 |
| `VirtualShadows::Record` | `ForwardRenderPass::Execute`、`DeferredRenderPass::Execute` | 先 `UploadTexture` 上传页表，清一次图集，再把重叠的不透明和镂空画进每个 128 的页视口。方向光、点光面和面光都写硬件深度。半透明不画 |
| `RHIBuffer::Update` | `Execute`、`DrawSkyBackground` | 写入这一帧的物体常量或天空常量 |
| `D3D12CommandList::Begin` | `Renderer::RenderFrame` | 开始记录本帧命令 |
| `D3D12CommandList::BeginRenderPass` | `Execute`、`PostProcess::Draw`、`ImageBasedLighting::Ensure` | 颜色和深度可以分开清除。一次可以绑定最多八张颜色目标。BlinnPhong 和 Debug 把后缓冲转到渲染目标，并同时清颜色和深度。Forward 的深度预通道只清深度。Deferred 的 G-buffer 同时清三张颜色目标和深度。天空清除场景颜色。全屏光照不清除场景颜色，也不绑定深度。网格运动向量不清运动缓冲，也不清深度。曝光、Bloom、相机速度、TAA 解析和色调映射不走渲染通道。`UseAsUnorderedAccess` 把目标转到无序访问，写完后 `UseAsShaderResource` 转到像素与非像素着色器资源。色调映射再拷到后缓冲，并把后缓冲恢复到拷贝前的状态。同一张纹理可以同时持有渲染目标视图、着色器资源视图和无序访问视图，使用前按这一份状态切换 |
| `D3D12CommandList::BeginDepthPass` | `VirtualShadows::Record` | 只绑深度，不绑颜色。图集清一次。阴影管线不输出颜色 |
| `D3D12CommandList::SetViewport` | `Execute` | 设置视口为整个窗口 |
| `D3D12CommandList::SetScissor` | `Execute` | 设置裁剪矩形为整个窗口 |
| `D3D12CommandList::SetPipeline` | `DrawSkyBackground`、`Execute`、`PostProcess::Draw` | 先绑定两张描述符堆。图形管线绑定图形根签名；计算管线绑定计算根签名，不设置输入装配拓扑 |
| `D3D12CommandList::SetConstantBuffer` | `DrawSkyBackground`、`Execute`、`PostProcess::Draw` | 天空绑定自己的常量缓冲。网格绑定这一块自己的 1024 字节常量槽。计算着色器仍绑定 `b0`，走计算根常量视图。后处理常量是 240 字节，其中 `Output` 是写入用的 UAV 下标 |
| `D3D12CommandList::BindShaderResources` | `DrawSkyBackground`、`Execute` | 再次绑定全局 SRV 堆和采样器堆。着色器用 `ResourceDescriptorHeap` 和 `SamplerDescriptorHeap` 按下标访问 |
| `D3D12CommandList::Draw` | `DrawSkyBackground` | 用 `SV_VertexID` 画三个顶点，覆盖整个窗口 |
| `D3D12CommandList::DrawIndexed` | `UIRender::Draw` | 按 ImGui 命令的索引范围画出界面。网格段不再走这里 |
| `D3D12CommandList::DrawMeshlets` | `Execute` | 绑定顶点缓冲和三份 meshlet 缓冲，再 `DispatchMesh`。深度预通道、着色、G-buffer、半透明、阴影和网格运动向量都走这一次调用。1024 字节常量槽仍按段绑定 |
| `D3D12CommandList::Dispatch` | `PostProcess::Draw` | 按目标尺寸向上取整到 8×8 线程组。相机速度、TAA、曝光、Bloom 和色调映射走这里 |
| `D3D12CommandList::CopyTexture` | `PostProcess::Draw` | 把色调映射的 RGBA8 目标拷到当前后缓冲，然后把后缓冲转回拷贝前的状态。界面仍画在后缓冲上 |
| `D3D12CommandList::EndRenderPass` | `Execute`、`PostProcess::Draw` | 把当前颜色目标转回这一趟开始前的状态 |
| `D3D12CommandList::End` | `Renderer::RenderFrame` | 结束命令记录 |
| `D3D12Device::SubmitCommandList` | `Renderer::RenderFrame` | 把命令提交给 GPU |
| `D3D12SwapChain::Present` | `Renderer::RenderFrame` | 把后缓冲显示到窗口 |
| `D3D12Device::WaitIdle` | `Renderer::RenderFrame` | 等 GPU 完成本帧后再进入下一帧 |

## 着色器

`.material.json` 的键用大写开头。`Type` 是 `Material`。`Parent` 写在每个渲染器对象里，是一条母材质路径，只表示描述文件之间的继承。`AssetManager::LoadMaterialInstance` 按这个渲染器解析对应母材质，再叠上当前对象的参数。名称或类型不在母材质参数表里的值会加载失败，然后按着色器布局校验并创建 `MaterialInstance`。实例只保存 `MaterialHandle` 和合并后的参数块。母材质文件提供 `Vertex`、`Fragment`、`Material`，`Parameters` 只写名称和类型，例如 `"BaseColor": "float3"`、`"BaseColorTexture": "texture"`。`Principled` 再提供 `Surface` 和 `TwoSided`，不写片元和光照。加载时展开成 `ForwardRenderer` 和 `DeferredRenderer`：不透明和镂空的 Deferred 使用 `Deferred/GBufferFragment.slang`，半透明以及 Forward 使用 `Forward/ForwardFragment.slang` 和 `Light/ForwardLight.slang`。母材质是 `Assets/BaseMaterial/Pure.material.json`、`Texture.material.json`、`Translucent.material.json`、`BlinnPhongPure.material.json`、`BlinnPhongTexture.material.json` 和 `Debug.material.json`。`Debug` 没有参数。某个渲染器对象没有 `Parent` 时，仍然自己写着色器路径。表面名字是对象键，例如 `Principled`、`BlinnPhong` 和 `Debug`。`Principled` 展开成 Forward 和 Deferred，`BlinnPhong` 对应 `BlinnPhongRenderer`，`Debug` 对应 `DebugRenderer`。定义该渲染器的对象含 `Vertex`、`Fragment`、`Material` 和 `Parameters`。光照管线还可以含 `Light`。实例的 `Parameters` 里每个键带类型和值，例如 `"BaseColor": {"float3": [1, 1, 1]}`、`"Roughness": {"float": 0.5}`、`"OcclusionTexture": {"texture": "Assets/Mesh/Table/Texture/AO.texture.json"}`。支持的类型是 `float`、`float2`、`float3`、`float4` 和 `texture`。键名就是着色器字段名，实例只能写母材质参数表里的名字。一张材质最多 7 张贴图，采样器不写在 JSON 里，所有贴图共用 `Descriptors.Sampler`。

编译入口固定是顶点文件和片元文件。片元编译先按这些键生成 `MaterialSurfaceData` 和 `MaterialDescriptorIndices`，再包含对应的常量头，然后把材质文件、光照文件和片元文件放进同一个编译单元。`MaterialSurfaceData` 是 JSON 标量输入。`EvaluateMaterial` 返回 `MaterialSample`，贴图在这一步采样并转换成统一结果，法线已经在世界空间。G-buffer 只打包这份结果。材质里用 `Surface.<键名>` 读标量，用 `Descriptors.<键名>` 读贴图下标。材质文件里可以自己写一份 `MaterialSurfaceData`，只给编辑器解析名字；编译已经定义过这份结构时，文件里的声明不会生效。`ShadowSample.slang` 在没有 `SHADOW_CONSTANTS_DEFINED` 时声明一份本地常量缓冲，让编辑器识别 `Shadow`。`ForwardConstants.slang`、`ForwardTexturedConstants.slang` 和 `DeferredLightConstants.slang` 会定义这个宏，运行时仍用它们的缓冲。Forward 片元里的 `PixelMain` 调用 `EvaluateMaterial`，再调用 `EvaluateLight`。`GBufferFragment` 只调用 `EvaluateMaterial`，不调用 `EvaluateLight`。新材质是新的材质文件，新光照是新的光照文件，不用改片元入口。着色器里用到、JSON 里没有的字段会导致编译失败，引擎记日志并改用 `DefaultMaterial`。

Cube、Plane、Sphere、Suzanne 和默认材质的 `BlinnPhong` 继承 `BlinnPhongPure`，参数名相同，只编译一次。桌子继承 `BlinnPhongTexture`，贴图字段不同，再编译一次。`Principled` 里 Cube 继承 `Translucent`，`Opacity` 读取 `Alpha`。Plane、Sphere、Suzanne 和默认材质继承 `Pure`。桌子继承 `Texture`，再单独编译一次。Sphere 和默认材质另外继承 `Debug`。Cube、Plane、Suzanne 和桌子没有这份绑定，选择 `DebugRenderer` 时这几块不上传、不绘制。场景材质的光照表面都写在 `Principled`，Forward 和 Deferred 都会编译它。

```text
Common/PerObject.slang                      视图投影、世界矩阵、法线矩阵、摄像机，以及方向光缓冲下标和数量
Common/SceneConstants.slang                 顶点输入和输出
Common/MaterialSurface.slang                没有生成结构时的占位 Surface
Common/BlinnPhongConstants.slang            Blinn-Phong 的 register(b0)
Common/BlinnPhongTexturedConstants.slang    带描述符下标的 Blinn-Phong 常量
Common/ForwardConstants.slang               前向管线的物体、表面、点光源、面光、天光和阴影。方向光在结构化缓冲里
Common/ForwardTexturedConstants.slang       带描述符下标的前向常量
Common/PrincipledConstants.slang            Principled 的物体前缀和表面参数，不含灯光。G-buffer 和镂空阴影使用
Common/PrincipledTexturedConstants.slang    带描述符下标的 Principled 常量
Common/DeferredLightConstants.slang         全屏延迟光照的 480 字节常量，含 G-buffer 下标、四盏点光、两盏面光、天光、IBL、阴影设置和 VirtualInfo。方向光不在这份常量里
Common/ForwardShadow.slang                  VirtualInfo，以及阴影图、页表、采样器和方向光缓冲下标
Common/DebugConstants.slang                 调试管线的物体、表面和描述符
Common/DescriptorHeap.slang                 LoadResourceDescriptor、LoadSamplerDescriptor
Common/ColorSpace.slang                     sRGB 传递函数。Tonemap 用它编码，材质采样不再解码
Common/PostConstants.slang                  后处理 240 字节常量。`Output` 是 UAV 下标，另有自动曝光、Bloom 和抖动三个开关
Common/IblConstants.slang                   辐照度、预滤波和 BRDF 查找表的目标尺寸、粗糙度和源下标
Common/ShadowConstants.slang                阴影顶点输入，以及视图投影和世界矩阵
Common/NormalMapping.slang                  切线空间法线
Material/BlinnPhongMaterialSample.slang     材质结果：反照率、粗糙度、高光颜色、法线
Material/BlinnPhongPureMaterial.slang       EvaluateMaterial，读取 Surface
Material/BlinnPhongTextureMaterial.slang    EvaluateMaterial，采样 BaseColor、Roughness 与 Normal
Material/MaterialSample.slang               材质结果：反照率、金属度、粗糙度、遮蔽、自发光、法线、Opacity、CutoutThreshold
Material/PureMaterial.slang                 EvaluateMaterial，读取 Surface。Opacity 为 1，CutoutThreshold 为 0
Material/TranslucentMaterial.slang          EvaluateMaterial，读取 Surface。Opacity 使用 Alpha
Depth/CutoutDirectionalShadow.slang         镂空阴影，按 Opacity 和 CutoutThreshold 裁剪后写硬件深度。方向光、点光和面光共用
Material/TextureMaterial.slang              EvaluateMaterial，采样已经是线性颜色。BaseColor 的 sRGB 解码在贴图视图里完成
Material/DebugRendererMaterial.slang        EvaluateMaterial，把世界法线映射成颜色
Light/BlinnPhongLightSample.slang           光照结果：Ambient、Diffuse、Specular
Light/BlinnPhongLight.slang                 EvaluateLight，遍历方向光结构化缓冲。`Atmosphere` 为真时带高光，否则只剩余弦漫反射
Light/ForwardLightSample.slang              光照结果：Direct、Point、Area、Sky
Light/ForwardLight.slang                    EvaluateLight。方向光在 `Atmosphere` 为真时用 GGX，否则只算余弦。点光源和面光用 GGX。天光缩放 EvaluateIBL。三种直接光都按虚拟页做 3×3
Light/ShadowSample.slang                    方向光、点光面和面光都按页表定位物理页，Load 页内硬件深度后再做 3×3。点光和面光的投影在这里重建
Light/ImageBasedLighting.slang              EvaluateIBL，GGX 分布和 Smith 可见性。Forward 和 Deferred 都调用它
Common/ImageBasedLightIndices.slang         前向常量末尾的 IBL 描述符下标
Mesh/MeshletCommon.slang                    meshlet 记录、顶点读取和包围球视锥测试
Mesh/PositionMesh.slang                     深度预通道和全部阴影页的网格着色器。只输出裁剪位置
Mesh/SurfaceMesh.slang                      着色和镂空阴影的网格着色器。输出与顶点着色器相同的插值
Mesh/VelocityMesh.slang                     网格运动向量的网格着色器
Depth/DepthPrepass.slang                    共用深度预通道片元。不写颜色
Depth/DirectionalShadow.slang               阴影深度片元。方向光、点光和面光都只写硬件深度
ImageBasedLighting/Irradiance.slang         从环境立方体贴图卷积辐照度。采样先把亮度压到 16
ImageBasedLighting/Prefilter.slang          按粗糙度预滤波环境贴图。采样先把亮度压到 16
ImageBasedLighting/BRDFLUT.slang            生成 BRDF 查找表
BlinnPhong/BlinnPhongVertex.slang           VertexMain
BlinnPhong/BlinnPhongFragment.slang         PixelMain，把光照结果加在一起
Principled/PrincipledVertex.slang               VertexMain
Forward/ForwardFragment.slang               PixelMain，把方向光、点光、面光、天光和自发光加在一起
Deferred/GBufferFragment.slang              PixelMain，调用 EvaluateMaterial 并写入三张 G-buffer，不调用 EvaluateLight
Light/DeferredLight.slang                   PixelMain，G-buffer 之后的全屏光照，读取三张目标和深度，计算方向光、点光、面光并调用 EvaluateIBL。方向光在 `Atmosphere` 为真时用 GGX，否则只算余弦。面光最多两盏
DebugRenderer/DebugRendererVertex.slang     VertexMain
DebugRenderer/DebugRendererFragment.slang   PixelMain，可读取 Surface 和 Descriptors
Sky/SkyVertex.slang                         VertexMain，用 SV_VertexID 覆盖全屏
Sky/SkyFragment.slang                       PixelMain，按方向采样环境立方体贴图，输出线性颜色
PostProcess/Fullscreen.slang                VertexMain，全屏三角形。天空、环境立方体和 IBL 仍用它
PostProcess/CameraVelocity.slang            ComputeMain，用深度还原相机运动并写满运动缓冲
PostProcess/MeshVelocity.slang              片元配合网格着色器，用上一帧矩阵覆盖物体运动。不清运动缓冲，也不清深度。不调用 EvaluateMaterial，所以镂空孔洞不会在速度里被裁掉
PostProcess/TAA.slang                       ComputeMain，邻域钳制后混合历史颜色
PostProcess/BloomExtract.slang              ComputeMain，按阈值提取高光
PostProcess/BloomDownsample.slang           ComputeMain，四次采样降分辨率
PostProcess/BloomUpsample.slang             ComputeMain，把低分辨率叠回上一层
PostProcess/ExposureLuminance.slang         ComputeMain，把 TAA 结果按 16×16 分块，每块 4×4 采样的对数亮度，单次亮度上限 8
PostProcess/ExposureReduce.slang            ComputeMain，把 16×16 对数亮度平均成一个值
PostProcess/ExposureAdapt.slang             ComputeMain，中间灰 0.18 除以平均亮度得到目标曝光，再按时间跟上，范围 0.05 到 8
PostProcess/Tonemap.slang                   ComputeMain，乘上曝光，加上 Bloom 后做 ACES 拟合，编码成 sRGB，再加半个色阶的抖动。写入 RGBA8 UAV 后拷到后缓冲
ImGui/ImGui.slang                           VertexMain 与 PixelMain。b0 是投影、贴图下标和采样器下标。顶点是位置、纹理坐标和颜色
```

`Common` 按数据职能放声明。某条管线可以不包含其中的文件。`Material` 只做表面计算。`Light` 只做光照计算，返回自己的结果结构。桌子材质通过 `LoadResourceDescriptor` 和 `LoadSamplerDescriptor` 从直接索引的描述符堆采样。BaseColor 的 sRGB 视图在采样时给出线性颜色，粗糙度、金属度、法线和遮蔽保持线性存储。着色、天空、IBL、TAA 和 Bloom 都在线性场景颜色里计算。`DebugRenderer` 默认输出世界法线颜色；调试材质声明了参数时，片元可以直接读取这些标量和贴图。天空片元把线性 HDR 写入场景颜色。共用 Post 在 TAA 之后按画面平均对数亮度适配曝光。Tonemap 乘上这个曝光再做 ACES 拟合，按 sRGB 编码，再加半个色阶的抖动，写入 RGBA8 UAV 后拷进 UNORM 后缓冲。曝光、Bloom、TAA 解析和色调映射的常量在 `Common/PostConstants.slang`。IBL 贴图由引擎从同一张 HDR 生成一次，`EvaluateIBL` 是共用函数。Forward 在 `ForwardLight.slang` 里调用它，Deferred 在 `DeferredLight.slang` 里调用它。深度预通道只有 Forward 执行。方向光、点光和面光的阴影由 Forward 和 Deferred 画进同一套虚拟页，BlinnPhong 和 Debug 不进入这条路径。模型段由网格着色器提交。`DeferredRenderer` 先写 G-buffer，再由全屏光照读取，`Renderer.json` 可以选择它。后处理入口在 `Shaders/PostProcess`，常量在 `Common/PostConstants.slang`。界面只有 `Shaders/ImGui/ImGui.slang`，四条渲染器共用。Slang 目标是 DXIL，配置是 Shader Model 6.8。

## 坐标

世界坐标是右手系、Y 轴向上，和 glTF 一致。`+X` 向右，`+Y` 向上，`+Z` 朝向观察者。

摄像机从 `(0, 4, 14)` 看向原点，上方向是 `(0, 1, 0)`。观察空间里相机朝 `-Z` 看。W/S 沿当前视线移动，A/D 沿右方向平移，E 沿世界上方向上升，Q 下降，鼠标改变偏航和俯仰。面板可见时不应用这些输入。移动和转向速度来自 `Engine.json` 的 `MovementSetting`。每个实体有自己的世界矩阵和法线矩阵，写在渲染代理里，再和视图投影、摄像机位置、灯光、材质参数一起交给着色器。Forward 和 Deferred 的投影每帧按 Halton 序列抖动。G-buffer、天空、半透明和速度使用同一套抖动后的视图投影。天空用它的逆矩阵把屏幕像素还原成世界方向，再采样环境立方体贴图。

投影映射到 D3D12 裁剪空间：`X` 向右、`Y` 向上、近平面深度 `0`、远平面深度 `1`。矩阵按列主序上传，Slang 会话也使用列主序。

Blender 导出先把 Z 轴向上的变换换成这一套坐标。位置从 `(x, y, z)` 写成 `(x, z, -y)`。旋转取转换后的 ZXY 欧拉角，单位是弧度，按 pitch、yaw、roll 写入 `Scene.json`。Unreal 导出使用 `FGLTFCoreUtilities`，和它写出的 glTF 网格使用同一套轴向。位移乘 `0.01`，把厘米变成米。旋转同样按 pitch、yaw、roll 写入，单位是弧度。

## 场景导出

Blender 和 Unreal 都把结果写到各自工具目录下的 `ExportData`。导出资产清掉该目录里的 `Assets` 和 `Config/Scene.json`，留下已有的 `Environment.json` 和 `.gitkeep`。它写出 `Config/Scene.json`（只有 `Mesh`）、每个网格的 glb 和 `.asset.json`、匹配成功的 `Principled` 材质，以及 Texture 母材质用到的 `.texture.json`。导出环境只写 `Config/Environment.json` 的 `Light` 数组，不删除模型。导出不进入引擎初始化。`AssetManager::LoadMesh` 只加载 `.asset.json` 里写明的材质路径。同一目录里多出来的 `.material.json` 不会被扫描。

导入由 `AssetImportTool.exe` 完成，默认构建和 `ShadowEngine.exe` 一起生成到 `build/bin`。`ImportScene.ps1` 填写导出目录和引擎目录，执行 `scene`。它清空引擎的 `Assets/Mesh`，把 glTF Cook 成同相对路径的 `.semesh`，把图片 Cook 成 `.setex`，不把原始 glb 和图片复制进引擎。导入后的 `.texture.json` 把 `Source` 改成 `.setex`。`.asset.json` 仍保留导出时的 glb 路径，运行时替换扩展名。导出目录里有的配置会覆盖引擎 `Config`。导出资产带上 `Scene.json`，导出环境带上 `Environment.json`。`Engine.json`、`Renderer.json` 和 `GlobalTexture.json` 保持原文件，除非导出目录里也有它们。

`ClearScene.ps1` 执行 `clear`。它清空 `Assets/Mesh`，把 `Config/Scene.json` 写成空的 `Mesh` 对象，并把 `Config/Environment.json` 写成空的 `Light` 数组。它不导入。环境 HDR 留在 `Assets/Environment`。

`AssetCook` 只处理网格和材质图片。网格通过 `ThirdPartyAdapter` 调用 cgltf 和 meshoptimizer，材质图片调用 stb。环境 HDR 不 Cook，运行时由 `AssetManager` 调用 `STBAdapter::LoadImageFloat` 解码。Cook 后的文件格式定义在 `Source/CookedAsset`。网格先应用 glTF 节点变换，补上缺失法线，用位置生成顶点色，再做顶点缓存、overdraw 和 vertex fetch，然后按最多 64 个顶点、124 个三角形、cone weight 0 切成 meshlet。每个 meshlet 再做局部重排。局部 `uint8` 三角形索引展开成原来的 `uint32` 顶点索引，并按 meshlet 顺序拼回去。展开后的索引数量必须和原来一致，否则 Cook 失败。`uint8` 缓冲不写入文件。每条记录保存索引范围、顶点数量、包围球和法线锥。贴图在这里生成 mip。网格文件是小端，魔数 `SEMS`，版本 2。版本 1 仍能读入，但 meshlet 列表为空，运行时会拒绝。`AssetImportTool meshlets <ProjectRoot>` 只遍历 `Assets/Mesh` 里 meshlet 为空的 `.semesh` 并原地写成版本 2，不清目录，也不重做贴图。贴图文件是小端，魔数 `SETX`，版本 1。引擎数学类型在 `Source/Mathematics`。GLM 只出现在 `GLMAdapter.cpp`。Direct3D 12 和 Vulkan 仍由各自的 RHI 直接调用。DXC 没有适配层。

材质描述只写 `Principled`。`Parent` 指向 `Assets/BaseMaterial/Pure.material.json`、`Texture.material.json` 或 `Translucent.material.json`。实例写 `Surface`、`TwoSided` 和带类型的 `Parameters`。着色器路径和参数名称、类型留在母材质上。Forward 和 Deferred 都读这份表面。`BlinnPhong` 和 `Debug` 不由导出器写出。`Surface` 和 `TwoSided` 来自母材质种类：Pure 和 Texture 是 `Opaque`，Translucent 是 `Translucent`，`TwoSided` 写成 false。对不上母材质，或缺少必需参数和贴图时，该槽写成 `Assets/EngineAsset/DefaultAsset.material.json`，并记一条警告。场景文件仍然写出。

Pure 写 `BaseColor` 和 `Roughness`。Texture 再写 `Metallic`、`BaseColorTexture`、`RoughnessTexture`、`MetallicTexture`、`NormalTexture` 和 `OcclusionTexture`。Translucent 再写 `Alpha`。`BaseColorTexture` 在源图标记为 sRGB 时编码是 `sRGB`，否则是 `Linear`。另外四张贴图编码是 `Linear`。`TextureMaterial` 里反照率是采样颜色乘 `BaseColor`，粗糙度是采样的 R 通道乘 `Roughness`，金属度是采样的 R 通道乘 `Metallic`。遮蔽单独写入，不乘进反照率。法线按切线空间读取，绿色通道朝上，切线由位置和纹理坐标重建。

每盏方向光写成 `DirectLight`，按该类写出的顺序从 0 编 `Index`。`Atmosphere` 在 Blender 里为真，在 Unreal 里复制 `bAtmosphereSunLight`。`CastShadow` 复制来源的阴影开关。强度按源数值写出。点光写成 `PointLight`，面光写成 `AreaLight`，各自从 0 编 `Index`，并带上 `CastShadow`。面光还有位置、发光方向、宽、高、颜色、强度和半径。点光和面光的强度都是源数值乘 `0.01`。半径优先用自定义属性 `Radius`，否则是 `10`。导出环境始终写一盏 `SkyLight`，没有 `Index`。它的颜色和强度缩放 IBL。天空背景仍采样运行时由 `GlobalTexture.json` 里的 HDR 写成的立方体贴图。这张 HDR 不写成 `.setex`。没有天空来源时颜色是 `(0.45, 0.55, 0.75)`，强度是 `0.25`。第二盏 `SkyLight` 会使加载失败。引擎对着色使用视锥内的前两盏面光。

### Blender

插件在 `Tools/Blender/ShadowEngineExporter`，面向 Blender 5.2。清单 id 是 `ShadowEngineExporter`，安装后的文件夹使用同一个名字。美术步骤写在同目录的 `Install.md`。`Content/ShadowEngineMaterials.blend` 里有节点组 `ShadowEngine_Pure`、`ShadowEngine_Texture` 和 `ShadowEngine_Translucent`。`Config/ParentMaterials.json` 把这三个名字映射到上面的母材质。`register` 调用 `ensure_parent_groups`，只把当前打开文件里缺少的节点组追加进来。其他 `.blend` 文件用 **File → Append → NodeTree** 引入。

`File → Export → ShadowEngine Assets (.glb)` 和三维视图 N 面板的 **ShadowEngine → Export Assets** 都调用 `export_scene.shadow_engine_assets`。`SHADOWENGINE_OT_export_assets.execute` 要求物体模式。导出范围是当前场景里的全部网格，包含仍在场景中的隐藏物体。相机、空物体、曲线、骨架和聚光灯跳过，结束时给出警告。同一菜单和面板的 **Export Environment** 调用 `export_scene.shadow_engine_environment`，写出方向光、点光、面光和天光。面光会写出。

网格按去掉末尾 `.001` 这类三位序号之后的名字分组。`Sphere` 和 `Sphere.001` 共用一份 glb、`.asset.json`，材质取名字不带序号的物体。每份物体仍写自己的 `Transform`。场景里只有带序号的物体时，用这一组的第一个。名字不同的物体各自导出，即使网格数据相同。同一网格上清理后重名的材质槽写成同一个材质文件，后写的覆盖先写的。空材质槽的文件名是 `模型名_槽号`，例如 `Cube_0`。glTF 从一份临时物体导出，它共用源网格，世界矩阵是单位矩阵，修改器由 `export_apply` 应用。顶点保持在模型空间，实例位置由 `Scene.json` 放置。

`parent_group` 只接受当前活动 Material Output 的 Surface 来自组节点，并且 `node_tree.name` 在 `ParentMaterials.json` 里。Blender 没有材质实例资产。节点组是母材质，每个材质在自己的组节点上保存参数。`BaseColor`、`Roughness`、`Metallic` 和 `Alpha` 只读取没有连线的插口。贴图必须是组外的 Image Texture，把它的 Color 接到组的 Color 插口。数值口有连线、贴图缺失，或组名对不上时，该槽使用默认材质。

每盏 Sun 写成 `DirectLight`。方向取灯光局部 -Z，再做上面的 Blender 坐标转换。`Index` 从 0 数已写出的太阳。`Atmosphere` 为真。`CastShadow` 复制 `use_shadow`。点光和区域光按同一规则编 `Index`，并把 `use_shadow` 写入 `CastShadow`。区域光沿同一条轴写成 `AreaLight`。方形和矩形保留尺寸，圆盘和椭圆写成包围它们的矩形。世界 Background 的颜色和 Strength 写成那一盏 `SkyLight`。没有世界时使用上面的默认天空。

### Unreal

插件在 `Tools/UnrealEngine/ShadowEngineExporter`，面向 Unreal Editor 5.8。美术步骤写在同目录的 `Install.md`。把它复制到目标项目的 `Plugins` 目录，由编辑器编译。插件 Content 里有母材质 `M_Pure`、`M_Texture` 和 `M_Translucent`。`UShadowEngineExporterSettings` 用三个 `TSoftObjectPtr<UMaterial>` 保存引用，入口是 **Edit → Project Settings → Plugins → ShadowEngine Exporter**，配置文件是 `Config/DefaultShadowEngineExporter.ini`。菜单是 **Tools → ShadowEngine → Export Assets** 和 **Export Environment**。`FShadowEngineSceneExporter::ExportAssets` 写网格，`ExportEnvironment` 写灯光。

导出范围是当前关卡里的 `StaticMeshActor`，包含隐藏的 Actor。蓝图上的静态网格和实例化静态网格不写出。分组键是静态网格路径加上每个槽的材质路径。同一网格、同一套材质的 Actor 共用一份 `.asset.json`，每个 Actor 仍写自己的 `Transform`。同一网格但材质不同时另写一份 `.asset.json`，glb 按 `UStaticMesh` 共用。材质取自 Actor 组件，包含覆盖材质。

槽位必须是 `UMaterialInstance`，并且 `GetBaseMaterial()` 等于设置里加载到的三个母材质之一。直接使用母材质、空槽，或其他材质，都写成默认材质路径。参数按上面的名字精确读取。贴图复制源图像，`BakeMaterialInputs` 关闭。GLTFExporter 关于 baking disabled 的输出是预期信息。警告写入 `LogShadowEngineExport`，完成提示在有警告时使用失败图标。场景文件仍然写出。

网格顶点按 glTF 导出选项 `ExportUniformScale = 0.01` 写成米。Actor 的平移、旋转和缩放走 `FGLTFCoreUtilities`。每盏方向光写成 `DirectLight`。`Index` 按该类从 0 计数。`Atmosphere` 复制 `bAtmosphereSunLight`。`CastShadow` 复制 `CastShadows`。第一盏 Sky Light 写成 `SkyLight`，没有 `Index`。没有 Sky Light 时写入默认天空。多余的天空光跳过。点光和矩形光按同一规则编 `Index` 并复制 `CastShadows`。矩形光沿前向写成 `AreaLight`，宽高按同一套厘米到米的比例换算。聚光灯跳过，并计入警告。
