# 低恐后室 · Backrooms（计算机图形图像处理上机）

> 公开仓库：https://github.com/jiangnanqing188/backrooms-opengl

用 vibe coding 实现的 C++ / OpenGL 第一人称低恐后室场景。只使用 **GLAD + GLFW + GLM**：无游戏引擎、无渲染框架、无模型/场景加载库，无任何外部图片、模型、贴图或音频文件。

## 硬性约束对照

| 上机要求 | 本仓库实现 |
| --- | --- |
| C++ 版 OpenGL，禁 Unity/Unreal/Godot、渲染框架、assimp 等 | 仅 GLAD 加载 GL 3.3 core、GLFW 建窗、GLM 做矩阵 |
| 顶点/片元着色器为独立 `.vert`/`.frag`，运行时从磁盘读取编译 | `shaders/scene.vert`、`scene.frag`、`hud.vert`、`hud.frag`；`include/Shader.h` 用 `ifstream` 读文件后编译，GLSL 不以字符串内联在 `.cpp` |
| 几何全部由代码生成，纹理运行时算法生成 | `src/World.cpp` 生成墙/地/顶/灯管/道具全部顶点；`scene.frag` 用周期函数、值噪声、哈希随机、条纹、网格生成墙纸、地毯、吊顶与灯管亮斑 |
| 每次启动随机布局；有上下坡与平地；≥6 条走廊；多转角；≥1 分支；连通可走通 | `mt19937` 生成 9 段曲折主路径 + 2 段侧向分支（实测 10~11 条走廊）；顶点高度数组同时供地板四边形与 `groundHeight()` 使用，地面连续 |
| 第一人称相机，WASD 移动 | `include/Camera.h` + `moveWithCollision()`，鼠标转向 |
| 碰撞/边界约束，不穿墙、不穿模 | `canStand()`：0.32m 半径逐轴判定墙边界 + 椅子避让圆；相机 y 恒为 `groundHeight + 1.62`，不会掉出地面或穿出天花板 |
| 雾 | `scene.frag` 指数平方雾 `1 - exp(-(density*d)^2)` |
| ≥2 个来源明确的点光源，与荧光灯对应，按距离衰减 | 最多 18 盏灯管与 18 个点光源一一对应，衰减 `1/(1+0.10d+0.036d²)`，暖白色 |
| 窗口或标题栏周期显示 FPS 与相机坐标 | `updateTitle()` 每 0.25s 刷新（同一状态镜像到终端） |
| 窗口右上角显示俯视小地图 | `hud.vert`/`hud.frag` + `buildMinimap()`：可走格、灯位、玩家点与朝向 |
| 禁止突然全屏强闪、血腥/肢体、强恐 | 灯光只做缓慢低幅脉动；暗角为固定常量；无人物、无肢体 |
| 项目说明文档 + ≥6 张截图 | `docs/项目说明.md` + `screenshots/` 10 张（不同区域与光照） |
| 代码仓库公开 | 本仓库 |

## 目录结构

```
CMakeLists.txt          跨平台正式构建（自带 GLFW/GLAD/GLM 源码）
build.sh                无 root / 无 cmake 的 Linux 快速构建
scripts/setup-sysroot.sh 把开发 deb 解压到 build/sysroot（不安装系统包）
include/                Shader.h、Camera.h（课程提供的头文件）
src/main.cpp            窗口、渲染循环、相机、HUD、截图、FPS/坐标
src/World.cpp/.h        随机布局、几何生成、碰撞、灯光、巡游视角
src/Png.cpp/.h          glReadPixels + zlib 自行编码 PNG
shaders/                4 个独立 GLSL 文件，运行时从磁盘读取
vendor/                 课程环境包解出的 glad / glfw-3.4 / glm 源码
docs/项目说明.md         场景说明、低恐设计意图、截图索引
screenshots/            10 张场景截图
上机说明.pdf            课程原始要求
上机准备.zip            课程原始环境包（含 cmake msi、环境搭建.docx 等）
```

## 环境部署教程

### 课程原始环境包

`上机准备.zip` 内含 `cmake-4.1.2-windows-x86_64.msi`、`glad.zip`、`glfw-3.4.zip`、`glm-0.9.8.5.zip`、`头文件/Shader.h`、`头文件/Camera.h`、`main.cpp` 与 `环境搭建.docx`（Windows + VS2022 配置步骤）。本仓库把三个依赖库解压到 `vendor/`，把两个头文件放到 `include/`，因此不必手工配置 VC++ 目录。`Camera.h` 末尾原本误贴了一个 `#pragma once`，已修正为单独成行的 `#endif`（include guard 本身已完整，行为不变）。

### 方式 A：CMake（Windows / 常规 Linux，推荐）

依赖：CMake ≥ 3.16、C++17 编译器、OpenGL 开发库（Linux 需 `libgl1-mesa-dev`、`libx11-dev`、`libxrandr-dev` 等；Windows 用 VS2022 + 老师教程中的 `Opengl32.lib`）。GLFW/GLAD/GLM 源码已在 `vendor/`，无需联网下载。

```bash
mkdir build && cd build
cmake ..
cmake --build . --config Release
```

CMake 的 POST_BUILD 会把 `shaders/` 复制到可执行文件旁；程序启动时按 `shaders/`、`../shaders/` 查找并从磁盘编译 GLSL。

### 方式 B：无 root、无 cmake 的 Linux（本仓库实测环境）

本机没有 sudo、没有 cmake、没有系统 OpenGL/X11 开发头，因此脚本只下载 deb 并解压为**项目内** sysroot，不写入任何系统目录：

```bash
bash scripts/setup-sysroot.sh   # apt-get download 10 个开发包 → build/sysroot
bash build.sh                   # g++ -O2 编译，产出 build/backrooms
```

`build.sh` 显式用 `-Wl,--no-as-needed -l:libGL.so.1` 保留 GL 依赖（否则 `--as-needed` 会丢弃它，导致 GLAD 动态取函数指针的环境不稳定）。`build/` 已被 `.gitignore` 忽略，提交的只有源码与文档。

## 运行

```bash
./build/backrooms                        # 随机种子，交互模式
./build/backrooms --seed 42              # 固定种子复现同一布局
./build/backrooms --tour screenshots     # 自动巡游 10 个视角，写 PNG 后退出
./build/backrooms --check --seed 42      # 布局自检，不创建窗口
```

操作：`WASD` 移动、鼠标转向、`ESC` 退出、`F` 把当前帧保存到 `screenshots/manual_*.png`。窗口标题栏每 0.25s 刷新 FPS 与 `(x, y, z)`；右上角为俯视小地图。

## 验证记录（本机实测）

- `bash build.sh`：`g++ -std=c++17 -O2 -Wall -Wextra` 编译无警告。
- 8 个随机种子 `--check` 全部 PASS：可达格数 = 总可走格数、走廊 10~11 条、点光源 18 个、坡度约 1.27~1.43m 且存在平地、逐格碰撞与几何有限性检查通过。例：
  `check: cells=39 reachable=39 corridors=11 lights=18 slope=1.2971m flat=yes collision=OK geometry=OK => PASS`
- `--tour` 生成 10 张 1706×960 截图，覆盖亮灯走廊、下坡、转角、分支、孤椅暗区、门缝微光、坏灯暗区与雾深处。
- 交互实测：持续按 `W`，坐标 `(30.00, 1.62, 42.00)` → `(47.62, 1.55, 42.00)` 后保持不变，证明移动生效且被墙阻挡；y 随坡道地面变化；`F` 键成功写出截图；状态每 0.25s 刷新。
- 截图由 `glReadPixels` + zlib 自行编码；已修复 XWayland 分数缩放下帧缓冲宽 1706（1706×3 非 4 倍数）导致的 `GL_PACK_ALIGNMENT` 行填充越界。

## 文档与截图

- `docs/项目说明.md`：场景说明、基本要求之外每一项低恐氛围的设计意图、截图索引。
- `screenshots/`：10 张场景截图。
