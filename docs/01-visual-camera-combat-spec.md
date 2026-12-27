# 视觉风格、相机架构与核心战斗设计文档（V1.1）

> **文档状态**：方向已通过概念图与实时 3D 像素化原型验证（V1.1 正式锁定角色为「实时 3D 低模像素化 · Stepped 12fps」）  
> **适用范围**：前期立项定调、美术风格约束（Style Bible）、相机与角色控制器原型开发、后续概念图批量生成

---

## 0. 项目核心定位（Elevator Pitch）

一款**明朗魔导奇幻题材的开放世界动作 RPG（Open-World Magitech ACT）**，用一句话概括其视觉与玩法底座：

> **60/70 版本经典 DNF 手绘像素质感 × 明朗阳光“剑与魔法 + 机械科技”开放世界 × 低俯角 3D 像素化场景 + 实时 3D 低模像素化 5 头身换装角色（Stepped 12fps）+ 纯 2D 像素战斗特效。**

核心设计目标同时守住三件事：
1. **一眼辨识的像素精致感**：保留粗犷清晰的方形像素颗粒与 60/70 老 DNF 的爽朗日韩像素工艺，拒绝糊成插画的“伪像素”与廉价柔光。
2. **真开放世界的空间纵深**：拥有自然高低差、楼梯、桥梁、城镇集市与远景巨型天空奇观，支持 360° 自由探索与立体交互。
3. **纯正 DNF 动作打击感与换装扩展性**：在 3D 开放空间内还原横扫清屏、上挑浮空、空中连段与银光落刃，同时将未来 5 头身纸娃娃换装的美术工作量控制在可落地范围。

---

## 1. 视觉风格与世界观基准（Art Direction）

### 1.1 世界观与色调锚点
- **题材融合**：古代奇幻遗迹、魔法符文水晶、剑士/法师职业体系，与黄铜齿轮、蒸汽管道、浮游枪械无人机、机械义肢等**魔导工业科技（Magitech）**自然混搭（整体气质对标老 DNF 的格兰之森、天空之城与天界根特的明朗交汇）。
- **主基调**：**明朗鲜艳的晴朗日光冒险氛围**（参考《远星物语 CrossCode》《星之海 Sea of Stars》的室外通透感）——翠绿草地、白石古迹、湛蓝晴空与清澈水流构成底色，暖黄铜机械与高亮青/金色魔导能量作为视觉焦点。

### 1.2 已验证的视觉基准图（Style Anchors）

#### 正面基准 ①：野外即时战斗与开放地形
![野外即时战斗基准](assets/style-ref-01-outdoor-combat.jpg)

- **锁定特征**：16:9 宽屏、真实可见的方形像素网格、清晰的 1px 深色角色描边、5 头身白发红巾剑士、纯像素阶梯状青色刀光与方形爆裂受击星芒；画面同时具备前/中景溪流齿轮桥、石阶高台、白石魔法遗迹、巨型黄铜齿轮与顶部远山瀑布蓝天。

#### 正面基准 ②：魔导奇幻主城与建筑纵深
![魔导冒险主城基准](assets/style-ref-02-magitech-town.jpg)

- **锁定特征**：中世纪木石武器/药水铺与黄铜管道铁匠工坊无缝并存；地面石砖、运河齿轮桥、中央石阶形成清晰立体动线；顶部留出约 35%～40% 空间展示湛蓝晴空与远方浮空魔导高架奇观；近大远小透视自然，多职业 5 头身主角穿戴部件清晰可辨。

#### 反面参照（红线禁止项）
![反面参照示例](assets/style-ref-anti-example.jpg)

- **明确禁止**：
  - ❌ 线条平滑抗锯齿、靠贴图噪点假装像素的“伪像素插画”；
  - ❌ 空气笔高斯模糊柔光刀气 / 3D 柔光 Bloom 破坏像素边界；
  - ❌ 灰黄沉闷的低饱和泥巴色调与封闭 1:1 坑道箱庭；
  - ❌ 人物退化成 3 头身通用 Q 版小人，失去 60/70 DNF 英雄张力。

### 1.3 硬性像素工艺规范（Pixel Craft Rules）

| 规范项 | 标准约束 | 说明 |
| :--- | :--- | :--- |
| **逻辑画布分辨率** | `640×360`（默认推荐），16:9（兼容 `480×270`） | 渲染至低分辨率 RenderTarget 后按 **Nearest/Point 最近邻整数放大**（`640×360` 可被 720p/1080p/1440p/4K 全整数整除），确保像素颗粒锐利统一 |
| **描线规则** | 角色/怪物：**深度感知 1px 深色外轮廓 + 轻微内折线** | 由后处理基于 `ActorID + Depth + Normal` 统一生成，外圈严格 1px 不穿透前方遮挡物，内部仅在大幅深度/法线跳变处补细暗线 |
| **环境着色** | 手绘阶梯色块 + 经典像素抖动（Dithering） | 场景降低内部描线对比度，避免与角色粘连；禁用平滑渐变与写实 PBR 柔光 |
| **战斗特效（VFX）** | **100% 硬边缘像素点阵** | 刀光弧线、受击爆裂星芒、魔法阵、残影均为纯像素绘制，禁用高斯模糊与柔和发光贴图 |

---

## 2. 视角与空间架构方案（Camera & World Architecture）

### 2.1 方案选型：锁定「方案 A（全实时 3D 像素化进化版）」
经过交互原型对三种视角与三种角色管线的横向实机对比，正式选定 **方案 A（真 3D 像素化场景 + 实时 3D 低模像素化角色 + 锁朝向低俯角透视相机 + 纯 2D 像素 VFX）**：

| 对比维度 | 方案 A（选定）：低俯角 3D 像素化（含角色） | 方案 B：纯 2D 正交 3/4 俯视 | 方案 C：宽域 2.5D DNF 视差 |
| :--- | :--- | :--- | :--- |
| **还原主城近大远小与蓝天奇观** | **100% 原生实现** | 平时看不到天空，无近大远小 | 顶部有视差天空，但无纵向街道纵深 |
| **真开放世界 360° 探索与高低差** | **原生支持**（楼梯/桥梁/悬崖硬件 Z 缓冲精准遮挡） | 支持（需伪高度层管理） | 本质为超宽横版走廊互联 |
| **DNF 浮空连招视觉可读性** | **极佳**（俯角锁在 `15°～22°`） | 一般（高俯视压缩高度感） | 极佳 |
| **动态法线光照与 9 槽位换装** | **最优**（原生真 3D 法线 + 共享骨架模块化低模，零穿帮、零组合爆炸） | 换装需画 4 向图集，成本极高 | 仅需 2 向但缺 3D 法线与空间遮挡 |

### 2.2 场景层级与投影结构

```mermaid
flowchart TB
    L1["天空与远景奇观层<br/>(蓝天色带 / 像素云 / 浮空高架与瀑布 / 低速视差)"]
    L2["3D 像素化开放世界场景层<br/>(低模 .glb + Point采样像素贴图 / 地形高低差 / 建筑 / 石阶 / 桥梁 / 动态点光源)"]
    L3["地面投影锚点层<br/>(角色与怪物正下方 GroundY 实心像素椭圆阴影)"]
    L4["实时 3D 低模像素化角色层 (Stepped 12fps)<br/>(5头身模块化换装骨骼网格 / 阶梯色相偏移光照 / 写 Color+Depth+Normal+ActorID)"]
    L4B["像素轮廓与遮挡透视后处理层<br/>(深度感知 1px 外描边 + 内折线 + 遮挡后 2×2 Bayer 棋盘格青色 X-Ray 剪影)"]
    L5["纯 2D 像素战斗特效层 (Pixel VFX)<br/>(硬边缘阶梯刀光 / 爆裂星芒 / 冲击波 / 像素残影，读 Depth 遮挡)"]
    RT["低分辨率 RenderTarget (640×360)<br/>Point 整数放大输出至屏幕"]

    L1 --> L2 --> L3 --> L4 --> L4B --> L5 --> RT
```

### 2.3 相机参数与运动规则

1. **投影与角度约束**：
   - **投影类型**：真 3D 透视投影（Perspective），垂直 FOV `42°～48°`。
   - **俯角（Pitch）**：**严格控制在 `15°～22°` 黄金区间（默认 `18°`）**。
     - *原型验证结论*：俯角高于 `30°` 后，怪物被挑飞时画面垂直位移被严重压缩，失去浮空爽感，且天空奇观被压出画外；低于 `14°` 则前后地面深度难以分辨。
   - **水平旋转（Yaw）**：**锁死正北方向**，不提供玩家自由旋转视角，集中美术资源打磨朝向镜头的构图美感与像素防抖稳态。
2. **动态跟随策略**：
   - **平滑弹簧跟随**：以主角 `(X, Y, Z)` 为锚点阻尼跟随；走上石阶或高台时随地面基准高度平滑抬升（跳跃瞬时仅微幅跟随 `20%～25%` 高度，防止镜头上下剧烈颠簸）。
   - **战斗前瞻（Look-ahead）**：沿主角水平面朝方向偏移 `1.0m～1.5m`，保证出招前方视野充裕。
   - **区域景别演出**：进入城镇广场或高崖观景台时，允许脚本平滑拉远景距或压低 `2°～3°` 俯角展示建筑奇观；进入密集战斗区则平滑恢复标准战斗景距。
3. **3D 像素化防闪烁（Anti-Shimmering）技术约束**：
   - 所有 3D 场景材质关闭双线性过滤与 Mipmap 模糊，强制使用 **Point / Nearest 采样**；
   - 关闭 TAA / FXAA 等时序与模糊抗锯齿；
   - 结合低分辨率像素缓冲区输出与 **Texel Snapping（相机与纹理像素网格对齐）**，最大程度抑制 3D 相机平移时的边缘像素游动（Shimmering）。

---

## 3. 角色管线与 5 头身模块化换装规格（实时 3D 低模像素化）

### 3.1 角色呈现路线锁定：实时 3D 低模像素化（Stepped 12fps）
经对比纯 2D 纸娃娃、《死亡细胞》离线 3D 烘 2D 法线图集与实时 3D 低模像素化后，正式锁定 **实时 3D 低模像素化**（放弃离线烘焙与 Sprite Stacking，保持资产管线高度统一），并通过以下 **5 条核心工艺规则** 彻底消灭“3D 马赛克廉价感”、还原 60/70 DNF 纯正像素质感：

1. **骨骼动画强制 10～12fps 硬步进（Stepped Animation）**：禁用 60fps 丝滑骨骼插值，按离散关键帧跳变，呈现经典 2D 像素精灵的干脆帧感。
2. **大块面 5 头身卡通低模**：单角色约 `400～1000` 三角面，发刺、肩甲、红围巾、大剑刻意做厚实；禁止细碎薄片（低分下易断成噪点）；贴图采用纯手绘平坦色块，不画写实杂点。
3. **3～4 阶色相偏移光照（Hue-Shifted Stepped Shading）**：利用真 3D 法线实时接收主日光、熔炉火光、蓝水晶与武器点光源，并将光照强度强行量化为硬边缘色阶（亮部暖偏、暗部冷蓝紫偏）。
4. **深度感知 1px 外描边 + 内折线 + 遮挡 X-Ray**：外圈恒定 1px 深色轮廓且不穿透前方遮挡物；角色被树冠/高墙/石柱遮挡时，硬件深度反向测试自动透出 **2×2 Bayer 棋盘格青色像素剪影**。
5. **纯 2D 手绘像素战斗特效混搭**：角色与装备走实时 3D 像素化解决遮挡/法线/换装，刀光弧线、受击爆裂星芒与残影坚持用纯 2D 阶梯像素特效。

### 3.2 基础比例与双态朝向规则
- **角色头身比与像素高度**：**5 头身**经典 DNF 英雄动漫比例；标准相机景距下，主角在 `640×360` 画布中的站立高度约 **`72px～84px`**，随 3D 纵深自然近大远小。
- **双态朝向规则（探索 8 向 × 战斗 2 向）**：
  - **开放世界跑图探索**：角色朝向**量化锁定到 8 个离散方向角（每 `45°` 一档）**，禁用 360° 慢速连续旋转以消除像素边缘抖动；往北走可自然看到披风与背剑，往南走可看清胸甲与表情。
  - **进入战斗出招瞬间**：按下普攻或技能键，角色朝向自动吸附到**左侧或右侧主轴（允许 `±15°` 微偏适配斜向目标）**，瞬间切回最具张力的 DNF 侧面大剑横扫剪影。

### 3.3 9 槽位模块化 3D 骨骼换装规范
所有 5 头身人形职业共享同一套精简骨架（约 `24～28` 根骨骼，含披风/发尾/武器挂载骨），9 个自由混搭换装槽位通过硬件 `D32_FLOAT` Z-Buffer 自动实现零穿帮自遮挡：

| 槽位编号 | 槽位名称 | 挂载方式 | 换装与防穿模说明 |
| :--- | :--- | :--- | :--- |
| Slot 0 | 素体底层 | Skinned Mesh | 含分区隐藏 Mask（穿长风衣/重甲时自动隐藏被覆盖的躯干与小臂三角面防穿模） |
| Slot 1 | 下装与战靴 | Skinned Mesh | 裤装、长袍下摆、护膝、战靴 |
| Slot 2 | 上衣 / 风衣 / 胸甲 | Skinned Mesh | 决定职业核心轮廓的主视觉低模 |
| Slot 3 | 肩甲（Pauldrons） | Skinned Mesh | 大块面强剪影部件，凸显魔导骑士/蒸汽朋克/法师差异 |
| Slot 4 | 披风 / 围巾 / 背部挂件 | Skinned Mesh（独立飘动骨） | 如红围巾、法师长披风、喷气背包，同步按 12fps 步进飘动 |
| Slot 5 | 头部、发型与头饰 | Socket Rigid（挂头部骨） | 刺头、双马尾、黄铜护目镜、蓝头带、法师尖帽 |
| Slot 6 | 腰带与挂饰 | Socket Rigid（挂骨盆骨） | 腰带扣、红腰巾、弹药袋、魔导瓶 |
| Slot 7 | 主武器 | Socket Rigid（挂右手骨） | 大剑、太刀、蒸汽重炮、蓝晶法杖，自带发光自发光面与动态点光锚点 |
| Slot 8 | 伴生浮游机械 | 独立程序悬浮子物体 | 如悬浮黄铜无人机、浮空魔导环，跟随肩侧独立上下浮动与开火 |

- **时装染色支持**：装备贴图采用索引色/色板通道，运行时通过 Palette LUT 即可零成本支持老 DNF 式的自由染色。

---

## 4. 移动与 DNF 动作战斗手感设计（Movement & Combat）

### 4.1 角色移动系统
- **360° 开放世界移动**：支持 `WASD` / 摇杆全向移动，平滑适配斜坡、石阶、桥梁弧面与多级高台。
- **真实高度轴（Y 轴）**：支持自由跳跃、跃下高崖、空中二段/技能微滞空；移动与冲刺触发半透明青色像素残影。

### 4.2 方案 A 还原 DNF 横扫与浮空连招的 5 大核心规则

以下五条规则已通过低俯角 3D 战斗原型验证，是解决“3D 开放空间打空”并还原 60/70 DNF 爽感的关键：

1. **宽容 Z 轴打击盒（Generous Z-Thickness）**
   - 横扫类攻击在 `X`（左右）上贴合武器长度，但在 `Z`（前后深度）上刻意加宽判定厚度（例如：常规普攻横扫 `±1.5m`，大范围拔刀斩 `±2.2m`），视觉上通过大弧面像素刀光合理化厚度覆盖。
2. **起手软吸附 + 受击 Z 轴聚拢（Z-Magnetism，核心爽点）**
   - **起手微调**：按下攻击键时，若前方扇形（如 `±35°`）存在敌人，起手前 2 帧对主角施加轻微 Z 轴平滑贴近；
   - **受击收拢**：普攻或上挑命中时，强制将略微偏前/偏后的受击怪物向**主角当前的 `Z` 平面拉近 `40%～60%`**。第一刀将错位怪物聚拢到同一条水平打击线上，后续浮空连招即可稳定全中。
3. **探索离散 8 向 × 出招锁定左右 2 向**
   - 探索走位支持 360° 移动（角色朝向 Snap 至 8 个离散方向），但出招瞬间角色自动吸附至左或右主轴出刀（对斜向目标允许微偏 `15°` 并配合刀光弧面覆盖），在开放世界里原汁原味保住 DNF 侧面大剑横扫张力。
4. **地面实心投影锚点 + DNF 浮空重力曲线**
   - **高度标尺**：角色与怪物的地面阴影必须始终锁定在正下方真实地形高度 `(X, GroundY(X,Z), Z)` 上，浮空时阴影按高度轻微缩小但绝不消失，必要时可辅以微弱地面定位环；
   - **分段浮空曲线**：
     - 上挑（Launcher）给予高初速度，进入顶点附近时降低重力制造**滞空粘滞感（Hang-time）**；
     - 主角空中普攻附带小幅自身滞空托举 + 重置受击敌人小幅向上微弹（Juggle Pop-up）；
     - 随连击数增加逐步提高**重力缩放系数（Gravity Scaling）**防止无限连，坠地后触发一次低幅弹地（Floor Bounce）供扫地追击或触发起身保护。
5. **纯像素打击感三件套 + 开放世界立体连招**
   - **顿帧（Hitstop）**：仅冻结主角与受击目标动画帧（轻击 `30ms` / 重斩与上挑 `55ms～65ms` / 拔刀斩与银光落刃 `75ms～90ms`），同时保持震屏与像素火花迸发；
   - **视觉反馈**：受击 1～2 帧纯白闪光（White Flash）+ 硬边缘像素星芒 + 动作残影；
   - **高低差立体拓展**：利用方案 A 真实地形高度 `GroundY(X,Z)`，支持将高台/崖边怪物上挑劈飞坠崖产生额外跌落伤害，主角可纵身跳崖衔接**银光落刃（Aerial Dive Slam）**砸地冲击波收尾。

---

## 5. AI 概念图批量生成规范（Prompt Playbook）

### 5.1 模型与避坑结论
- **推荐主力生图模型**：**GPT Image 2.6**（实测在 16:9 构图、硬边缘方形像素网格、5 头身 DNF 英雄轮廓及明朗色板上稳定性显著优于 Nano Banana 3）。
- **核心正/负向词约束**：
  - **必带正向锁词**：`native low-resolution 512x288 pixel canvas scaled up with crisp nearest-neighbor square pixels`, `classic 60-cap/70-cap Dungeon Fighter Online pixel craftsmanship`, `5-head-tall anime proportions`, `crisp 1-pixel dark outlines around sprites`, `bright sunlit palette`, `hard-edged pixel shading and classic dithering`, `slightly lowered 3/4 open-world view`, `zero blur, zero smooth gradients, zero 3D lighting, no UI, no HUD, no text`。
  - **严格禁用词**：`HD-2D`, `ultra-refined`, `painterly`, `cinematic`, `volumetric lighting`, `bloom`, `depth of field`, `smooth`, `anti-aliased`（以上词汇极易诱发模型将像素磨平为普通插画）。

### 5.2 标准复用提示词模板

#### 模板 A：野外战斗与地貌拓展（替换生态描述即可扩展雪原/峡谷/森林）
```text
Authentic 16:9 retro-modern 2D pixel art game screenshot, rendered on a native low-resolution 512x288 pixel canvas and scaled up with crisp nearest-neighbor square pixels so every single pixel block is clearly visible. Classic 2008 Korean 2D arcade ARPG pixel art style inspired by 60-cap and 70-cap Dungeon Fighter Online, combined with a bright sunlit open-world adventure palette like CrossCode and Sea of Stars. Camera is a slightly lowered 3/4 open-world view showing layered grassy plateaus, rocky cliff faces, stone steps, a clear blue stream with a geared bridge, sunlit ancient white-stone magic ruins overgrown with vines, giant half-buried brass clockwork gears with glowing blue mana crystals, and distant mountains with a floating aqueduct under a bright blue sky. In an open grassy clearing, a 5-head-tall anime pixel hero (classic DNF proportions with spiky hair, distinct modular armor pieces, boots, and a glowing rune broadsword) fights wild steampunk-armored goblins and a floating ancient clockwork-magic sentinel, unleashing a bright stepped-pixel cyan sword slash wave and crisp square hit sparks while a small hovering brass gun-drone fires beside them. Crisp 1-pixel dark outlines around sprites, vibrant sunlit daylight colors, hard-edged pixel shading and classic dithering, zero blur, zero smooth gradients, zero 3D lighting filters, no UI, no HUD, no text.
```

#### 模板 B：魔导奇幻城镇 / 据点
```text
Authentic 16:9 retro-modern 2D pixel art game screenshot matching classic 60-cap/70-cap Dungeon Fighter Online pixel craftsmanship, native low-resolution 512x288 pixel canvas scaled up with crisp nearest-neighbor square pixels so every pixel block is clearly visible. Same slightly lowered 3/4 open-world view with bright sunlit blue sky, fluffy pixel clouds, and a colossal distant floating magitech aqueduct on the horizon. A bustling sunlit fantasy-magitech frontier town plaza built atop ancient white stone ruins: half-timbered medieval weapon shops and potion stalls standing right beside brass steam-powered gear workshops, rotating clockwork windmills, glowing blue mana lamp posts, stone stairs, cobblestone terraces, and a canal with a geared iron bridge. Walking around the lively sunlit plaza are several 5-head-tall anime pixel adventurers and NPCs with crisp 1-pixel dark outlines and distinct colorful outfits—a swordsman with a rune blade, a steampunk gunner with goggles, a hooded mage, and a blacksmith beside a glowing forge. Vibrant sunlit daylight palette, crisp handcrafted pixel clusters and classic dithering, zero blur, zero smooth gradients, zero 3D lighting, no UI, no HUD, no text.
```

#### 模板 C：5 头身职业与纸娃娃换装对比设定
```text
Authentic 16:9 retro-modern 2D pixel art character design sheet in classic 60-cap/70-cap Dungeon Fighter Online sprite craftsmanship, native low-resolution pixel canvas scaled with sharp nearest-neighbor square pixels so every square pixel is clearly visible. Crisp 1-pixel dark outlines, vibrant sunlit colors, hard-edged pixel shading, zero blur, zero smooth illustration. Standing side by side on a simple sunlit grass-and-stone pixel tile strip are four variations of the exact same 5-head-tall anime adventurer body base wearing completely different swappable equipment sets (each sprite around 75 to 85 pixels tall with clearly separable modular slots for hair, headgear, shoulder armor, jacket/cloak, belt, pants, boots, and weapon): (1) beginner brown leather vest, bandana, and iron broadsword; (2) royal blue-and-silver rune knight coat, glowing crystal pauldrons, red scarf, and cyan energy greatsword; (3) brass steampunk magitech trenchcoat, brass goggles, mechanical right gauntlet, and rune-powered heavy hand cannon; (4) white-and-gold arcane battle-mage robes, floating shoulder halo, and glowing crystal staff-blade. Pure readable game sprites ready for paper-doll avatar swapping, no text, no UI.
```

---

## 6. 引擎路线与下一阶段推进清单（Next Steps）

- **引擎路线已锁定**：**自研 Windows PC 专用引擎（C++20 + 原生 D3D12）**，统一采用低模 3D 像素化管线（场景 + Stepped 12fps 骨骼换装角色）+ 纯 2D 像素战斗 VFX，不引入商业引擎与额外 Sprite Stacking 旁路。详见完整架构设计文档：[02 - 自研引擎技术架构设计文档（V1.1）](02-custom-engine-architecture.md)。

1. **M0～M1 技术白盒验证**：搭建 C++20 + D3D12 最小引擎骨架，跑通 `640×360` 低分 G-Buffer、18° 像素化 3D 地形白盒、Stepped 12fps 5 头身低模主角移动/跳跃、深度感知 1px 外描边与石柱遮挡 Bayer X-Ray。
2. **M2 DNF 动作内核与内置编辑器**：落地 60Hz 固定帧战斗系统（横扫、Z 轴聚拢、上挑浮空、银光落刃、局部顿帧）及 ImGui 技能帧与 Hitbox 实时编辑器。
3. **M3 模块化骨骼换装与资产闭环**：落地 9 槽位模块化 `.glb` 低模换装、素体遮挡隐面 Mask、Palette LUT 染色及 Blender / Aseprite 导出热重载闭环。
4. **M4 开放世界垂直切片（Vertical Slice）**：实现 Chunk 分块流式加载，串通首个“魔导边陲城镇 ↔ 阳光遗迹草原 ↔ 红岩机械峡谷”无缝可玩切片。
