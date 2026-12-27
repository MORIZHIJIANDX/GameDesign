# GameDesign

明朗魔导奇幻开放世界像素 ACT 游戏设计 & 自研 C++20 + D3D12 引擎仓库。

## 快速开始

```powershell
# 1. 生成程序化 3D (.glb) 与像素贴图 (.png) 资源
python tools\generate_demo_assets.py

# 2. 启动 Demo（人类游玩 + 127.0.0.1:17777 AI Agent 控制接口）
.\build\PixelAradDemo.exe

# 3. AI Agent 无头确定性验证与自动截图
.\build\PixelAradDemo.exe --headless --d3d12-debug --script demo\scripts\agent_verify.json
```

## 文档索引

- [01 - 视觉风格、相机架构与核心战斗设计文档（V1.1）](docs/01-visual-camera-combat-spec.md)
  - 风格锚点与像素工艺规范（60/70 DNF 像素质感 × 阳光魔导世界观）
  - 方案 A 相机架构（15°～22° 低俯角 3D 像素化场景 + 实时 3D 低模像素化角色 + 纯 2D 像素 VFX）
  - Stepped 12fps 5 头身角色规格、8 向探索/2 向战斗双态朝向与 9 槽位模块化骨骼换装
  - DNF 横扫、Z 轴聚拢、浮空连招与顿帧手感规范
- [02 - 自研引擎技术架构设计文档（V1.1）](docs/02-custom-engine-architecture.md)
  - C++20 + 原生 D3D12（Windows PC）专用引擎设计哲学与极简依赖栈
  - SM 6.0 Bindless + 像素化 G-Buffer 渲染管线（`640×360` 整数倍放大、真法线阶梯色相偏移光照、深度感知 1px 外描边、2×2 Bayer 遮挡透视、Texel Snapping 防抖）
  - 60Hz 确定性动作内核、Stepped 12fps 骨骼换装与嵌入式 Dear ImGui 工具链
- [03 - 自研引擎与 Demo 使用手册（人类 & AI Agent 双控指南）](docs/03-engine-and-demo-guide.md)
  - 实机 D3D12 截图展示、编译运行指南、人类键鼠/手柄/`F1` 编辑器说明
  - AI Agent 三种控制模式（`--script` 批处理、`--agent-stdio` JSONL、`127.0.0.1:17777` HTTP API）与 17 条结构化命令
