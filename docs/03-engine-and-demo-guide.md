# PixelArad 自研引擎与 Demo 使用手册（人类 & AI Agent 双控指南）

> **实现状态**：已基于 C++20 + 原生 D3D12（RTX 3060 + D3D12 Debug Layer 零报错验证）落地引擎底座与「阳光魔导遗迹」完整可玩 Demo。

---

## 1. 实机渲染效果展示（D3D12 GPU 实机回读截图）

| 阳光魔导遗迹主广场（640×360 → 1280×720） | 空中连段浮空与纯 2D 像素刀光 |
| :---: | :---: |
| ![阳光魔导遗迹](assets/demo/01_sunlit_vista_overview.png) | ![空中连段](assets/demo/03_midair_juggle_slash.png) |

| 石柱硬件深度遮挡 + 2×2 Bayer 青色透视 | 9 槽位换装（符文剑士 · 齿轮木桥与药水铺） |
| :---: | :---: |
| ![石柱遮挡透视](assets/demo/06_pillar_occlusion_xray.png) | ![药水铺与齿轮桥](assets/demo/09_medieval_shop_and_bridge.png) |

| 9 槽位换装（蒸汽枪手 · 熔炉动态点光） | 9 槽位换装 + 金铜染色 LUT（魔导战法 · 上层遗迹） |
| :---: | :---: |
| ![蒸汽枪手](assets/demo/07_steam_gunner_forge_light.png) | ![魔导战法](assets/demo/08_arcane_mage_upper_ruins.png) |

---

## 2. 编译与运行

### 2.1 一键生成程序化 3D 模型与像素贴图
```powershell
python tools\generate_demo_assets.py
```
产出目录：
- `demo/assets/textures/*.png`：手绘风格程序化像素贴图（含 `640×180` 蓝天/云海/浮空魔导高架全景、阳光草地小花、青苔石砖广场、岩层悬崖、大理石阶梯、动态水流、黄铜符文齿轮、红瓦屋顶、紫色条纹雨棚、药水铺木墙、哥布林与主角像素动漫脸、以及纯 2D 阶梯像素刀光/受击星芒/冲击波）。
- `demo/assets/meshes/*.glb`：标准二进制 glTF 2.0 低模网格（15 骨 5 头身骨架与 3 套完整 9 槽位换装低模、护目镜哥布林、浮空魔导哨兵、拱形齿轮木桥、8 级石阶、古白石魔导拱门、12 齿旋转大齿轮、铁匠铺与熔炉、药水铺、风格化大树与前景遮挡石柱）。

### 2.2 构建 C++20 + D3D12 引擎与 Demo（VS2022 + CMake + Ninja）
```powershell
$vcvars = 'C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat'
$ninja  = 'C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
cmd.exe /c "`"$vcvars`" && cmake -S . -B build -G Ninja -DCMAKE_MAKE_PROGRAM=`"$ninja`" -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel"
```

### 2.3 启动 Demo（人类游玩模式）
```powershell
.\build\PixelAradDemo.exe
```
启动后会同时打开 1280×720（支持 `Alt+Enter` 全屏与任意缩放）D3D12 游戏窗口，并默认在 `http://127.0.0.1:17777` 监听 AI Agent 控制接口（加 `--agent-port 0` 可关闭）。

---

## 3. 人类操作与内置编辑器指南

| 按键 / 手柄 | 功能说明 |
| :--- | :--- |
| `WASD` / 方向键 / 左摇杆 | 360° 开放世界移动（角色朝向自动 8 向离散 Snap，上下石阶、过齿轮桥、绕石柱） |
| `Shift` / `RB` | 冲刺（带青色像素残影） |
| `J` / 鼠标左键 / `X` | 地面三段横扫（附带 Z 轴聚怪吸附）/ 空中连续追打（Air Juggle） |
| `K` / 鼠标右键 / `Y` | 地面 **上挑浮空（Uppercut Launcher）** / 空中 **银光落刃（Dive Slam 砸地冲击波）** |
| `Space` / `A` | 跳跃 |
| `L` / `B` | **拔刀斩（Draw Sword Slash）**——大范围横扫 + 强顿帧 + 震屏 + 受击闪白 |
| `1` / `2` / `3` | 一键热切换 3 套 9 槽位 3D 换装：**符文剑士 / 蒸汽枪手 / 魔导战法** |
| `4` | 循环切换 6 套时装染色 Palette LUT（原色 / 皇家蓝 / 绯红 / 翡翠 / 金铜 / 虚空紫） |
| `T` | 播放 DNF 完整自动浮空连招演示（3 只 Z 轴错位怪 → 横扫聚拢 → 上挑 → 空连 → 落刃 → 拔刀斩） |
| `R` | 重置战场 |
| `F1` | 呼出 / 隐藏 **Dear ImGui 嵌入式编辑器**（调相机俯角、12fps/60fps 开关、8 向 Snap、描边/X-Ray、逻辑分辨率 `480×270`/`640×360`、实时编辑技能帧表与 Hitbox、摆放场景道具、查看实时日志） |
| `F2` | 开关 3D Hitbox（红）/ Hurtbox（黄绿）线框调试视图 |
| `F5` | 手动立即热重载全部 HLSL Shader（引擎也自动监听 `engine/shaders/`、`demo/assets/`、`demo/data/` 改动自动热更） |
| `F12` | 抓取当前 D3D12 画面保存至 `captures/` |
| `H` | 隐藏 / 显示像素 HUD（便于拍纯净无 UI 效果图） |

---

## 4. AI Agent 操控接口指南（三种原生模式）

引擎在设计上将 **AI Agent 作为一等操控者**，所有指令均通过同一套自描述 JSON 命令路由器执行，支持确定性 60Hz 步进与 GPU 硬件级 PNG 截图回读：

### 模式 1：确定性批处理脚本（适合自动化测试、回归验证、视觉自检）
```powershell
.\build\PixelAradDemo.exe --headless --d3d12-debug --script demo\scripts\agent_verify.json
```
执行完所有步骤并输出结构化 JSON 结果数组到 `stdout`，适合 CI 与视觉 Agent 自主调优。

### 模式 2：零端口 Stdio JSONL 交互会话（适合 MCP / Python 编排）
```python
from tools.agent_client import PixelAradStdioSession

sess = PixelAradStdioSession("build/PixelAradDemo.exe", headless=True)
print(sess.cmd("get_state"))
sess.cmd("equip_loadout", loadout="arcane_mage", dyePalette=4)
sess.cmd("set_input", moveX=1.0, attack=True, ticks=10)
sess.cmd("capture_screenshot", path="captures/agent_shot.png", mode="pixel")  # 640x360 原生像素图
sess.close()
```

### 模式 3：实时 Loopback HTTP JSON API（适合人类边玩边让 AI Agent 实时调参/刷怪/拍图）
在游戏正常运行时，直接通过命令行或 Python SDK 操控 `http://127.0.0.1:17777`：
```powershell
python tools\agent_client.py health
python tools\agent_client.py schema
python tools\agent_client.py state
python tools\agent_client.py cmd equip_loadout --args '{"loadout":"steam_gunner","dyePalette":2}'
python tools\agent_client.py cmd set_camera --args '{"pitchDeg":20.0,"distance":9.5}'
python tools\agent_client.py cmd trigger_auto_combo
python tools\agent_client.py cmd capture_screenshot --args '{"path":"captures/live.png","mode":"swapchain"}'
```

### 支持的 17 条结构化命令一览（也可随时 `GET /schema` 自发现）
- **状态与自发现**：`get_schema`、`get_state`
- **镜头与渲染管线**：`set_camera`、`set_render_flags`、`reload_assets`、`capture_screenshot`（支持 `mode: "pixel"` 原生 `640×360` 与 `"swapchain"` 整数放大版）
- **确定性输入与步进**：`set_input`（注入移动/普攻/上挑/跳跃/拔刀/冲刺并保持 `N` 个 60Hz Tick）、`step_ticks`
- **玩法与场景操控**：`equip_loadout`、`teleport_player`、`spawn_entity`、`despawn_entity`、`trigger_auto_combo`、`set_combat_flags`、`reset_arena`、`load_scene`、`save_scene`、`quit`

---

## 5. 引擎与 Demo 代码结构总览

- **引擎底座库（`PixelAradEngine.lib`）**：
  - `engine/include/pa/rhi/` & `engine/src/rhi/`：原生 D3D12 设备、D3D12MA 显存分配、SM 6.0 Unbounded Bindless 堆、DXC 热编译、Ring-Buffer 帧上传与 GPU PNG Readback。
  - `engine/include/pa/renderer/` & `engine/src/renderer/`：`640×360` 低分 G-Buffer 渲染器、Texel-Snapped 18° 相机、`cgltf` `.glb` 静态/蒙皮网格加载器与内置 5×7 像素字体。
  - `engine/shaders/`：9 个 SM 6.0 HLSL Shader（视差天空、色相偏移阶梯光照、12fps 骨骼蒙皮与染色 LUT、反向深度 2×2 Bayer 遮挡透视、深度感知 1px 外描边与内折线、纯 2D 像素 VFX、线框调试、Point 整数放大 Blit）。
  - `engine/include/pa/anim/` & `engine/src/anim/`：15 骨 5 头身骨架、Stepped 12fps 步进求值器、8 向探索/2 向战斗朝向控制与 9 槽位换装结构。
  - `engine/include/pa/sim/` & `engine/src/sim/`：60Hz 固定帧 DNF 战斗内核、JSON 帧表状态机、多层级高度体地形碰撞（平原/斜坡石阶/拱桥/悬崖）。
  - `engine/include/pa/agent/` & `engine/include/pa/editor/`：WinSock2 非阻塞 HTTP JSON 服务与 `F1` Dear ImGui 嵌入式编辑器。
- **Demo 游戏（`PixelAradDemo.exe`）**：
  - `demo/src/main.cpp`、`demo/data/skills.json`、`demo/data/loadouts.json`、`demo/data/scenes/sunlit_ruins.json`、`demo/scripts/agent_verify.json`。
- **工具链（`tools/`）**：
  - `tools/generate_demo_assets.py`（程序化 3D `.glb` + 像素 `.png` 生成器）、`tools/agent_client.py`（AI Agent Python SDK & CLI）。
