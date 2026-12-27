# 自研引擎技术架构设计文档（V1.1）

> **前置文档**：[01 - 视觉风格、相机架构与核心战斗设计文档（V1.1）](01-visual-camera-combat-spec.md)  
> **技术栈锁定**：`C++20` + 原生 `D3D12`（Windows PC 优先）  
> **设计哲学**：**Game-Driven Bespoke Engine（游戏驱动的专用引擎）**——不为虚幻的“跨平台通用引擎”写过度抽象，每一层设计直接服务于「18° 低俯角像素化 3D 开放世界 + 实时 3D 低模像素化 5 头身换装角色（Stepped 12fps）+ 60Hz DNF 动作内核 + 纯 2D 像素 VFX」。

---

## 1. 架构设计原则与红线

自研引擎最容易死在“半年还在重构通用 RHI / 反射 / 脚本虚拟机，屏幕连个小人都没跑起来”。本项目立项之初先定死四条工程铁律：

1. **单后端直通 D3D12，不做重型跨平台 RHI 抽象**：只封轻薄的 RAII 资源句柄、帧环形上传缓冲（Ring-Buffer）、Bindless 描述符管理与显式 Barrier 工具；把省下的精力全部砸在像素化画质、渲染调试与动作手感上。
2. **像素原生一等公民 & 资产管线高度统一**：引擎默认围绕 `640×360` 低分辨率逻辑画布设计；场景、道具与角色统一走 **低模 3D `.glb` + 像素色块贴图** 路线（不引入离线烘焙图集或 Sprite Stacking 旁路），战斗刀光/星芒走纯 2D 像素 VFX，全部在同一低分 RT 内完成渲染与深度合成，彻底杜绝抗锯齿糊边与 Mixel 违和感。
3. **逻辑与渲染严格解耦（60Hz 确定性内核）**：无论玩家显示器是 60Hz、144Hz 还是 240Hz，物理、打击盒、浮空重力曲线、顿帧（Hitstop）和取消窗口一律以 **固定 60Hz 逻辑帧（Tick）** 推进，渲染端通过 `alpha` 插值平滑呈现。
4. **编辑器与游戏同进程共生**：不单独写一套独立 GUI 编辑器软件；直接内嵌 Dear ImGui，按 `F1` 在游玩与编辑态无缝切换，所见即所得调整相机俯角、3D 地形块、技能帧数据与 Hitbox，配合文件监听热重载（Shader / 贴图 / JSON 帧表保存即生效）。

---

## 2. 技术栈与极简第三方依赖选型

保持第三方依赖极小、编译快、无重型框架绑架（推荐全部以 CMake `FetchContent` 或 `third_party/` 源码子模块管理）：

| 层次 | 选型 | 职责与选用理由 |
| :--- | :--- | :--- |
| **构建与编译** | `CMake` + `Ninja` + `MSVC (C++20)` | Windows 原生工具链，PDB 调试与 PIX / RenderDoc 抓取零阻力 |
| **窗口与输入** | `SDL3`（仅窗口/输入/手柄）或原生 `Win32` | 推荐优先用 `SDL3` 处理键鼠、手柄震动、高 DPI 与窗口事件（D3D12 Swapchain 直接接其 HWND），省去大量 Win32 样板代码 |
| **图形 API** | 原生 `D3D12`（Agility SDK + SM 6.6） | 启用 `ResourceDescriptorHeap` 原生 Bindless，大幅简化根签名与材质绑定 |
| **显存分配** | `D3D12MA`（AMD D3D12 Memory Allocator） | 工业级显存子分配与池化，避免手写 Heap 碎片管理踩坑 |
| **Shader 编译** | `DXC`（`dxcompiler.dll`） | 支持 HLSL SM 6.6、运行时热重载重编与 PIX 符号调试 |
| **图形调试** | `WinPixEventRuntime` + `PIX` / `RenderDoc` | 第一天即接入 `PIXScopedEvent` 标记每个 Pass，方便逐像素检查防抖与合批 |
| **数学库** | `DirectXMath`（或 `glm`） | 零依赖 SIMD 向量矩阵运算（或用 `glm` 获得更直观的语法，内部封装统一 `math.h`） |
| **内置编辑器** | `Dear ImGui`（`imgui_impl_dx12`） | 实时调参、技能帧与 Hitbox 编辑器、性能 Profiler 面板 |
| **资产解析** | `cgltf` + `stb_image` + `nlohmann/json` | 解析 Blender 导出的极简 `.glb`、PNG 像素图集（后续可补极简 `.aseprite` 直读）与 JSON 帧数据 |
| **音频** | `miniaudio`（单头文件） | 零依赖低延迟音效播放（挥剑/受击/顿帧音效）与 BGM 混音 |

---

## 3. 总体系统分层架构

```mermaid
flowchart TB
    subgraph App["应用与开发工具层"]
        Game["游戏玩法模块<br/>(角色技能 / 怪物AI / 换装逻辑 / 关卡触发)"]
        Editor["嵌入式 ImGui 编辑器 (F1 切换)<br/>(相机调参 / 3D关卡白盒 / 技能帧&Hitbox编辑器 / 热重载面板)"]
    end

    subgraph Core["引擎核心层"]
        Sim["60Hz 确定性仿真与战斗内核<br/>(帧数据状态机 / Hitstop / Z轴吸附 / 浮空重力 / 地形高度碰撞)"]
        Anim["Stepped 12fps 骨骼与换装系统<br/>(离散帧采样 / 8向探索×2向战斗 / 9槽位模块化Skinned Mesh)"]
        World["开放世界分块管理<br/>(Chunk 32m×32m 九宫格流式调度 / 异步加载)"]
        Asset["资产与热重载管线<br/>(glTF低模&骨骼 / 像素贴图 / 2D像素VFX / HLSL热编)"]
    end

    subgraph Render["D3D12 像素化 3D 渲染引擎"]
        Pass["像素化 G-Buffer 渲染管线<br/>(天空视差 → 3D世界 → 阴影 → 3D像素角色 → 描边&遮挡X-Ray → 2D像素VFX → 整数Blit)"]
        RHI["轻薄 D3D12 底层封装<br/>(Bindless Heap / Frame RingBuffer / PSO热缓存 / D3D12MA / CopyQueue)"]
    end

    subgraph Platform["Windows 平台层"]
        OS["Win32 / SDL3 (窗口/键鼠/手柄) · FileWatcher · miniaudio · PIX"]
    end

    Game --> Sim
    Game --> Anim
    Game --> World
    Editor --> Sim
    Editor --> Pass
    Sim --> Anim
    Sim --> Asset
    Anim --> Pass
    World --> Asset
    Sim --> Pass
    Asset --> RHI
    Pass --> RHI
    RHI --> OS
```

---

## 4. D3D12 像素化 3D 渲染管线设计

### 4.1 现代精简 D3D12 架构策略
为了避免陷入繁琐的旧式 D3D12 描述符表泥潭，渲染底层直接采用 **SM 6.6 Bindless + 极简显式 Pass 架构**：

- **统一全局 Root Signature**：仅包含：
  1. `Root Constants`（32-bit 常量：Per-Draw 的模型/骨骼偏移、纹理与调色板 Bindless Index、ActorID、受击闪白标志）；
  2. `FrameCB`（Root CBV：相机 View/Proj 矩阵、时间、主日光方向、动态点光源列表、逻辑画布分辨率）；
  3. `GlobalSRVs`（Bindless `ResourceDescriptorHeap` 直接索引全部贴图、色板 LUT、骨骼矩阵 Buffer、VFX Instance Buffer）；
  4. `Static Samplers`（全局仅需极少采样器，核心为 **`Point-Clamp` 与 `Point-Wrap`**）。
- **三帧并行（`FramesInFlight = 2` 或 `3`）**：每帧独立 `CommandAllocator` + 线性 Ring-Buffer Upload Heap（每帧 reset，用于 Per-Frame 常量、骨骼蒙皮矩阵与 2D 像素 VFX Instance 列表零分配上传）。
- **PSO 静态表 + 运行时热重载**：整个游戏需要的渲染状态极少（总计约 12～15 个 PSO：天空、3D 静态像素场景、3D 骨骼像素角色、遮挡反向深度 X-Ray、地面阴影、深度感知 1px 描边、纯 2D 像素 VFX、整数放大 Blit），集中登记在一张表里，监听到 `.hlsl` 文件改动时由 `DXC` 后台重编并安全替换旧 PSO。

### 4.2 核心 Render Pass 与低分辨率 G-Buffer

所有游戏世界画面统一渲染至 **低分辨率离屏目标**（默认 **`640×360`**，运行时可切 `480×270` 对比颗粒粗细）：
- `SceneColorRT`：`R8G8B8A8_UNORM`（主像素颜色缓冲，关闭模糊 Bloom）
- `SceneDepthDSV`：`D32_FLOAT`（统一硬件深度缓冲，场景与角色共享，彻底解决楼梯/拱桥/石柱/披风/大剑全链路遮挡）
- `SceneNormalRT`：`R10G10B10A2_UNORM`（低分世界/视角空间法线缓冲，用于描边 Pass 识别角色内部法线锐利折角）
- `ActorIdMaskRT`：`R8_UINT`（`0` = 场景地面/建筑，`1..254` = 角色/怪物唯一 ActorID，供后处理精确区分外轮廓与内部折线）

```mermaid
flowchart LR
    P1["Pass 1: 天空与视差远景<br/>(写Color, 关深度)"] --> P2["Pass 2: 3D像素世界<br/>(建筑/地形/石阶/动态点光源<br/>阶梯色相偏移光照, 读写Depth)"]
    P2 --> P3["Pass 3: 地面阴影锚点<br/>(贴紧GroundY<br/>读Depth, 关写Depth)"]
    P3 --> P4["Pass 4: 3D像素化角色<br/>(Stepped 12fps 骨骼换装<br/>真法线动态光照<br/>写 Color+Depth+Normal+ActorID)"]
    P4 --> P4A["Pass 4.5: 遮挡透视X-Ray<br/>(主角 DepthFunc=GREATER<br/>2×2 Bayer 棋盘格青色剪影)"]
    P4A --> P4B["Pass 4.6: 深度感知1px描边<br/>(读 ActorID+Depth+Normal<br/>补1px外轮廓+轻微内折线)"]
    P4B --> P5["Pass 5: 纯2D像素VFX<br/>(刀光/星芒/冲击波/残影<br/>读Depth遮挡, 零模糊)"]
    P5 --> P6["Pass 6: Present & UI<br/>(Nearest整数放大至Swapchain<br/>+ 高分ImGui/游戏HUD)"]
```

各 Pass 关键技术细节：
1. **Pass 1（天空与视差奇观）**：纯 2D 分层像素图块（蓝天色带、像素云、远山、浮空魔导高架与瀑布动画帧），随相机 `X` 坐标按 `0.05x～0.25x` 视差滚动，垂直方向锁在透视地平线高度。
2. **Pass 2（3D 像素世界）**：
   - 使用 Blender 制作的简模 `.glb`（斜坡、石阶、拱桥、武器铺、铁匠工坊、旋转齿轮等），贴手绘低分辨率像素贴图（统一 Texel Density，如 `1 米 = 32 像素`）；
   - **光照模型（非 PBR！）**：采用**定向主日光 + 动态局部点光源（熔炉橙火、发光蓝水晶、路灯）+ 3～4 阶硬边缘量化（Stepped Toon Shading）**，并配合**色相偏移（Hue Shifting）**——亮部暖黄偏、暗部冷蓝紫偏；
   - 水流、瀑布、熔炉火光、旋转齿轮采用步进动画（12fps 同步步进）或像素 UV 阶梯偏移，禁用平滑插值。
3. **Pass 3（地面阴影锚点）**：针对每个角色/怪物，在正下方真实地形 `(X, GroundY(X,Z), Z)` 上绘制深色像素椭圆阴影（小幅抬高 `Y + 0.02m` 防 Z-Fighting），浮空越高阴影略微缩小但绝不消失。
4. **Pass 4（实时 3D 低模像素化角色 Pass）**：
   - 渲染主角、NPC、怪物及模块化 9 槽位低模装备（Vertex Shader 中执行 `12fps` 量化后的骨骼蒙皮矩阵变换）；
   - Pixel Shader 使用**真 3D 表面法线**实时计算主日光与周围动态点光源（如铁匠铺熔炉火光、蓝水晶、主角手中发光武器点光），按 **3～4 阶色相偏移 LUT** 硬量化着色，保证角色和场景光影 100% 融为一体且保留鲜明像素色块；
   - 同时输出 `SceneColorRT`、`SceneNormalRT`、`ActorIdMaskRT`，并写入 `SceneDepthDSV` 实现角色自遮挡（大剑/披风/手臂）及与 3D 场景的物理级精确遮挡；
   - **受击闪白（Hit Flash）**：通过 Per-Actor 常量 `flashWhite`，受击后 2 帧直接覆盖为纯白像素。
5. **Pass 4.5（遮挡 X-Ray 透视 Pass）**：
   - 仅对主角执行一次极轻量的反向深度测试绘制（`DepthFunc = D3D12_COMPARISON_FUNC_GREATER`，关闭深度写入）；
   - 当主角躲在前方大树、石柱或屋顶后方时，Shader 通过 `((pixelPos.x + pixelPos.y) & 1) == 0` 绘制 **2×2 Bayer 棋盘格青色像素剪影**（边缘略深一档），确保开放世界探索绝不丢视野。
6. **Pass 4.6（深度感知 1px 外描边 + 内折线 Pass）**：
   - 全屏 4 邻域采样 `ActorIdMaskRT`、`SceneDepthDSV` 与 `SceneNormalRT`：
     - **外轮廓（1px 深色 `#161624`）**：仅当当前像素非角色且 4 邻域存在角色像素，**并且该角色像素深度小于当前像素深度（`actorDepth < curDepth + bias`）**时才描边——彻底防止角色被石柱遮挡时黑边“穿透”到石柱正面！
     - **内部折线（柔暗一档）**：同一角色内部仅当相邻像素深度跳变大于阈值（如手臂/大剑划过胸前）或法线夹角锐利时，将较远侧像素压暗 `45%`，复刻老 DNF 的精致内描线层次。
7. **Pass 5（纯 2D 像素 VFX）**：刀光弧线、受击星芒、地面冲击波、像素火花和冲刺残影（可将角色上一关键帧缓存或低开销重绘为半透明青色剪影）全部在同一个 `640×360` 低分 RT 中渲染，读取 `SceneDepthDSV` 参与真实遮挡，零模糊柔光。
8. **Pass 6（整数放大 Blit + 调试/UI 叠加）**：
   - 将 `640×360` 画面以 `Point` 采样整数放大至 Swapchain：**`640×360` 恰好能被 `1280×720 (2×)`、`1920×1080 (3×)`、`2560×1440 (4×)`、`3840×2160 (6×)` 四大主流 PC 分辨率全部整数整除**，彻底消灭非整数缩放导致的像素行宽窄不一；
   - Dear ImGui 调试编辑器直接以原生窗口分辨率叠画在 Swapchain 上，游戏正式像素 HUD 可按整数倍率渲染。

### 4.3 3D 像素防抖（Anti-Shimmering）专项策略
在低分 3D 透视相机中，相机平移与模型慢转容易导致斜边与纹素闪烁。本引擎通过四层机制联合治理，并在 ImGui 中提供实时切换开关用于实机对比：

1. **锁角 + 基准平面 Texel Snapping**：
   - 由于方案 A 锁死了 `Yaw = 0°` 且 `Pitch = 18°` 恒定，相机在主角基准深度上 `1 个逻辑像素` 对应的世界空间步长 `worldUnitsPerPixel` 是确定常量；
   - 渲染 3D 场景前将相机渲染位置按该步长对齐到像素网格，截断的**亚像素残差 `(subPixelOffsetX, subPixelOffsetY)`** 留到 Pass 6 Blit 至高分 Swapchain 时做微平移补偿，兼顾滚动丝滑与像素稳态。
2. **角色 8 向离散 Snap + 12fps 硬步进**：消除 3D 模型连续微旋转与 60fps 骨骼插值导致的边缘像素抖动。
3. **美术材质源头降噪**：3D 场景与角色低模避免 1px 高频杂点噪波，优先用 `2px～4px` 色块簇表达材质纹理。
4. **轮廓深度防穿透**：描边 Pass 强制校验深度，杜绝前景建筑边缘处的描边闪跳。

---

## 5. 60Hz 确定性动作与战斗内核

### 5.1 固定步长主循环（Fixed-Timestep Loop）
- 逻辑步长恒定 `FIXED_DT = 1.0 / 60.0`（`16.6667ms`），使用 `accumulator` 累加真实帧耗时（设置 `maxFrameTime = 0.1s` 防止窗口拖动或断点恢复后螺旋死亡）；
- 所有技能前后摇、判定帧、无敌帧、顿帧、输入缓冲均用 **整数帧数（`uint16_t ticks`）** 定义，而非浮点秒数——彻底杜绝浮点误差与不同帧率下连招手感漂移。

### 5.2 轻量数据导向实体管理（拒绝过度 ECS）
对于开放世界 ACT，不引入复杂的模板化泛型 Archetype ECS；采用**强类型紧凑数组 + 句柄池（SlotMap / Dense Pool）**：
- `ActorPool`（主角、NPC、怪物：约 64～256 个活跃实例）
- `ProjectilePool`（浮游炮激光、法球、远程弹幕）
- `VfxPool`（刀光、火花、残影、伤害跳字）
- 内存连续、断点调试极度直观，每帧更新耗时 `< 0.2ms`。

### 5.3 帧数据驱动战斗状态机（Frame-Data Driven Combat）

每个招式由一份可读可热重载的 JSON 帧数据描述：

```json
{
  "id": "sword_uppercut",
  "totalTicks": 18,
  "cancelableFromTick": 11,
  "hitstopTicks": 4,
  "selfVelocity": { "tick": 2, "vx": 2.5, "vy": 0.0 },
  "hitbox": {
    "activeTicks": [4, 9],
    "offsetX": 1.3, "halfX": 1.25,
    "halfZ": 1.65,
    "yMin": -0.4, "yMax": 2.4
  },
  "onHit": {
    "damage": 120,
    "launchVy": 7.4,
    "knockbackX": 1.1,
    "zMagnetPull": 0.65,
    "hitstunTicks": 32,
    "whiteFlashTicks": 2,
    "cameraShake": 3.0
  }
}
```

核心手感子系统清单：
- **输入缓冲（Input Buffer）**：按键指令保留 `6～8 Tick`（约 `100ms～133ms`），玩家在上一刀收招前略早按下“上挑”或“跳跃”，到达 `cancelableFromTick` 瞬间立刻无缝触发，消除“按了没反应”的迟滞感。
- **Per-Actor 局部顿帧（Hitstop）**：每个 Actor 维护独立 `hitstopTicks`；攻击命中时仅将攻击者与受击者置入顿帧冻结，其动作帧、物理位移暂停，而相机震动、像素星芒粒子、背景旋转齿轮与流水正常推进。
- **Z 轴聚拢与软吸附（Z-Magnetism）**：
  - 起手吸附：在 `tick == 0` 时检索面朝方向 `±35°`、距离 `< 3.5m` 内最近目标，微调主角 `Z` 坐标向目标靠拢 `20%～25%`；
  - 受击收拢：命中瞬间对受击怪物执行 `target.z += (attacker.z - target.z) * onHit.zMagnetPull`，自动将前后错位的怪收成一排，保障后续浮空连段全中。
- **DNF 分段浮空重力曲线与保护**：
  - 空中处于顶点速度区间 `|vy| < 1.8` 时重力降至 `0.6×`，制造经典滞空粘滞感；
  - 每次空中追打累计 `juggleCount`，上浮速度按 `max(0.55, 1.0 - juggleCount * 0.06)` 衰减，落地时若 `|vy| > 4.2` 触发一次低弹地（`vy = |vy| * 0.34`）供扫地追击，随后进入短暂倒地无敌起身保护。

### 5.4 极简专用地形与碰撞系统（零通用物理引擎）
抛弃重型刚体物理库，将空间碰撞拆分为两个极简、绝对稳定的独立模块：
1. **地形高度与可走性查询（Terrain & Walkable Volumes）**：
   - 每个场景由一组**可走表面体（Walkable Surface）**组成：水平草地/石砖台面、斜坡/石阶线性斜面、拱桥抛物曲面；
   - 提供 `QueryGround(x, z, currentY)`：只检索 `surfaceY <= currentY + stepUpHeight`（如 `0.45m`）中的最高表面——**天然支持拱桥上下双层、立交通道与高台坠崖**，同时不会出现走在桥下突然瞬移到桥面的 Bug；
   - 墙体与建筑阻挡用 2D 凸多边形/AABB 轮廓表示，移动碰撞采用经典投影滑行（Slide Resolution），绝不卡角。
2. **战斗判定碰撞（Combat Volumes）**：
   - 纯 3D AABB 轴对齐相交测试（`Hitbox` vs `Hurtbox`），单次攻击记录 `alreadyHitActorIds` 防止同一招式在多个 Active Tick 重复结算多段伤害（多段技能按配置显式按间隔清空命中表）。

---

## 6. 实时 3D 步进骨骼动画与 9 槽位换装架构

### 6.1 Stepped 12fps 骨骼动画与双态朝向
- **统一精简 5 头身骨架**：所有人型主角与同类人形 NPC 共享一套 `24～28` 根骨骼的标准骨架（含骨盆、脊柱、头、四肢、2 节披风飘动骨、发尾骨与左右手武器 Socket），动画资产直接从 Blender `.glb` 导出，支持动作复用。
- **离散帧步进求值（Stepped Evaluation）**：
  - 逻辑与战斗仍运行在 `60Hz`，但动画采样器在求值骨骼局部变换前，强制按关键帧节奏量化：`sampleFrame = floor(animTicks / 5)`（即 `60Hz / 5 = 12fps`，重点打击帧可在 JSON 中指定停留帧数实现精准顿帧与夸张停顿）；
  - **严格关闭关键帧间线性/球面插值**，确保每一帧肢体姿态利落定格，呈现经典 2D 像素动作的节奏张力。
- **探索 8 向 × 战斗 2 向朝向控制器**：
  - 探索跑图时，渲染朝向 `renderYaw = round(moveYaw / 45°) * 45°`，彻底避免 3D 角色慢转引发的像素抖动；
  - 触发攻击/技能状态瞬间，强制切换至左（`-90°`）或右（`+90°`）战斗主轴（微调上限 `±15°`）。

### 6.2 9 槽位模块化 3D 装备与 GPU 提交设计
每个角色运行时持有一份轻量的 `EquipmentLoadout`（9 个槽位句柄）：
- **蒙皮槽位（Skinned）**：素体、下装鞋靴、上衣风衣、肩甲、披风围巾——共享同一份 `BonePalette`（`float4x4[32]`，每帧写入环形 Upload Buffer，经 Bindless `boneOffset` 索引）；
- **挂点槽位（Rigid Socket）**：头饰/发型、腰带挂件、主武器、悬浮无人机——直接乘对应父骨骼的世界矩阵即可，无需蒙皮计算；
- **素体隐面 Mask（防穿模）**：素体网格按躯干/上臂/小臂/大腿/小腿划分 Submesh Bitmask，装备 JSON 声明 `hideBodyMask`（如穿重甲长风衣隐藏躯干与手臂 Submesh），提交 Draw 时跳过被遮盖的子网格，零穿模且减少无效像素；
- **时装染色（Palette LUT）**：装备 Shader 支持传入 `paletteIndex`，通过索引贴图/调色板 LUT 实现零额外贴图内存的自由染色。

```cpp
struct CharacterDrawConstants {
    uint32_t boneMatrixOffset; // 全局骨骼 StructuredBuffer 偏移
    uint32_t albedoTexIndex;   // SM 6.6 Bindless 贴图索引
    uint32_t paletteLutIndex;  // 0 表示原色，>0 表示时装染色调色板
    uint32_t actorId;          // 写入 ActorIdMaskRT (1..254)
    float    flashWhite;       // 受击纯白闪光 (0.0 ~ 1.0)
    uint32_t emissiveMask;     // 武器/护目镜发光通道控制
};
```

### 6.3 统一精简的资产生产管线
全项目仅保留 **两条极其干净的美术工具流**（不引入额外 Sprite Stacking 或离线烘焙旁路）：
- **Blender（`.glb`）**：制作所有 3D 像素化模块建筑、地形块、道具以及 5 头身骨骼角色与 9 槽位低模装备，统一 Texel Density 与低面数大块面规范；
- **Aseprite（`.png` + `.json`）**：绘制低分辨率色块像素贴图（供 Blender 贴图用）以及纯 2D 像素战斗 VFX（刀光弧线、爆裂星芒、冲击波、魔法阵）与像素 UI。

---

## 7. 开放世界分块流式架构（Chunk Streaming）

即使早期只做单个演示区域，地图数据结构也提前按 **Chunk（区块）** 组织，避免后期扩展大世界时推倒重来：

- **区块粒度**：单个 Chunk 覆盖 **`32m × 32m`** 水平区域（`ChunkCoord(cx, cz)`），包含该区块的地形高度体、静态 3D 建筑实例列表、装饰道具（发光水晶、路灯、旋转齿轮）与怪物刷怪点。
- **九宫格活跃调度**：运行时维持主角所在区块及其周围 **`3×3`（或视距扩展至 `5×3` 偏北向，因相机朝北能看得更远！）** 的活跃 Chunk。
- **D3D12 异步流式上传**：利用独立的 `D3D12_COMMAND_LIST_TYPE_COPY`（Copy Queue）在后台线程完成新进入 Chunk 的顶点缓冲与贴图上传，上传 Fence 完成后主渲染线程原子切换为可见，实现开放世界无缝奔跑零卡顿。

---

## 8. 嵌入式工具链与热重载工作流

按 `F1` 在游戏运行窗口内直接呼出 Dear ImGui 面板，聚焦四个高杠杆内置工具：

1. **Camera & Pixelation Tuner**：实时调节 `Pitch (14°–42°)`、`FOV`、`Look-ahead`、逻辑画布分辨率（`480×270` / `640×360`）、Texel Snapping 开关、12fps 步进开关、8 向 Snap 开关、1px 外描边与遮挡 X-Ray 开关。
2. **Combat Frame-Data & Hitbox Editor**：
   - 暂停/逐帧单步播放角色任意招式；
   - 3D 视口内直接绘制半透明线框（红色 = Hitbox、绿色 = Hurtbox、青色 = Z-Magnetism 聚拢范围）；
   - 面板内直接拖动改数值并点 `Save JSON`，按 `F1` 关闭面板立刻 `J/K/L` 试打验证。
3. **3D Level Blockout Editor**：选中/摆放/旋转/缩放模块化 3D 像素建筑、石阶、拱桥与怪物点，直接写回当前 Chunk 的 JSON 描述文件。
4. **Live Asset Hot-Reload**：通过 Windows `ReadDirectoryChangesW` 后台监控 `assets/` 与 `shaders/` 目录：
   - 修改 `.hlsl` → 自动调用 `DXC` 重编并热替换对应 PSO（编译失败在屏幕左上角红字报错但不崩溃）；
   - 修改 `.png` 像素贴图/图集或 `.json` 帧表 → 自动重传 GPU 并秒级刷新画面。

---

## 9. 项目代码目录规划

建议代码仓库独立（或置于单独工程目录如 `g:\PixelAradEngine`，设计文档留在 `g:\GameDesign`），采用极简清晰的扁平模块结构：

```text
PixelAradEngine/
├── CMakeLists.txt
├── third_party/               # SDL3, D3D12MA, imgui, cgltf, stb, nlohmann_json, miniaudio
├── shaders/                   # HLSL SM 6.6 (支持热重载)
│   ├── common.hlsli           # 全局 FrameCB, Bindless 宏, 阶梯色相偏移光照函数
│   ├── sky_parallax.hlsl
│   ├── world_3d_pixel.hlsl    # 3D 静态像素地形/建筑 + 动态点光源
│   ├── ground_shadow.hlsl
│   ├── char_3d_skinned.hlsl   # Stepped 12fps 骨骼低模角色 + 染色 LUT + 闪白 + 写 G-Buffer
│   ├── char_occluded_xray.hlsl# 反向深度测试 2×2 Bayer 棋盘格青色遮挡透视
│   ├── outline_1px.hlsl       # 基于 ActorID+Depth+Normal 的深度感知 1px 外描边与内折线
│   ├── vfx_pixel_2d.hlsl      # 纯 2D 阶梯像素刀光/星芒/残影
│   └── blit_present.hlsl      # Point 整数放大 + 亚像素防抖偏移补偿
├── src/
│   ├── main.cpp
│   ├── platform/              # Win32/SDL3 窗口, 键鼠手柄输入, FileWatcher, 计时器
│   ├── rhi_d3d12/             # Device, Swapchain, BindlessHeap, RingUpload, D3D12MA, PSO热管理, CopyQueue
│   ├── renderer/              # 像素化 G-Buffer 渲染管线, Camera(Texel Snapping), 角色与VFX提交器
│   ├── anim/                  # Stepped 12fps 骨骼采样器, 9槽位模块化换装, 8向/2向朝向控制
│   ├── sim/                   # 60Hz 主循环, 帧数据状态机, Hitstop, Z-Magnetism, 浮空曲线, 地形碰撞
│   ├── world/                 # Chunk 数据结构, 5×3 九宫格调度, JSON 序列化
│   ├── assets/                # cgltf (.glb骨骼/静态网格), PNG/JSON 加载与热重载缓存
│   ├── editor/                # Dear ImGui 嵌入式工具 (Camera / Hitbox帧编辑器 / 关卡白盒 / Profiler)
│   └── game/                  # 具体游戏内容 (剑士招式表, 哥布林/魔导哨兵AI, 9槽位装备表)
└── assets/                    # 像素色块贴图, 角色/装备/建筑.glb, 2D像素VFX图集, 技能帧.json, Chunk地图.json
```

---

## 10. 渐进式研发里程碑（M0 → M4）

严格贯彻“每一阶段都必须出可交互、可实测的画面”，拒绝无止境搭基建：

| 里程碑 | 周期估算 | 核心交付物与验收标准 |
| :--- | :--- | :--- |
| **M0 · D3D12 像素化地基** | 1～2 周 | CMake + C++20 + SDL3 + D3D12 + D3D12MA + DXC + ImGui 跑通；建立 `640×360` 离屏 RT 与 Swapchain `Point` 整数放大 Blit；HLSL Shader 保存即热重载；接入 PIX 调试标记。 |
| **M1 · 方案 A 像素 3D 白盒** | 2～3 周 | 跑通 `18°` 锁朝向透视相机、Texel Snapping 防抖、天空视差、3D 像素化草地/石阶/齿轮桥/熔炉点光；Stepped 12fps 5 头身低模主角可 8 向探索移动、爬楼梯、跳跃，硬件遮挡 + 深度感知 1px 外描边 + 石柱后 2×2 Bayer X-Ray 透视生效。 |
| **M2 · 60Hz DNF 动作内核** | 3～4 周 | 60Hz 固定帧仿真、JSON 帧数据驱动状态机、输入缓冲、Per-Actor 顿帧、出招自动切左右 2 向主轴；跑通三段横扫、Z 轴聚拢、上挑浮空、空中连段、银光落刃与拔刀斩 + 纯 2D 阶梯像素刀光/星芒；内置 ImGui Hitbox & 帧编辑器可直接调参开打。 |
| **M3 · 9 槽位模块化骨骼换装** | 2～3 周 | 共享 5 头身骨架 + 9 槽位模块化 `.glb` 换装 + 素体隐面防穿模 Mask + Palette LUT 染色；完成至少 3 套职业风格装备/武器（符文剑士/蒸汽枪手/魔导战法）实时热换装与 Blender/Aseprite 热重载闭环。 |
| **M4 · 开放世界垂直切片（Vertical Slice）** | 4～6 周 | Chunk 流式加载 + Copy Queue 异步上传；串联“魔导边陲主城广场 ↔ 阳光遗迹草原 ↔ 悬崖 Boss 战区”无缝探索体验，接入音效、基础像素 HUD 与完整一场 Boss 战。 |
