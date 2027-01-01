# 蛇蛇大作战 · Snake Battle

用 **aino 0.5.8** + **endfield-theme** 做的自由转向贪吃蛇，玩法参考《贪吃蛇大作战》：
吃掉光点变长、按住加速消耗长度、头撞到别人身体或边界就出局。

**v2.1**：6 种对局模式、整套道具系统、5200×3600 大地图（最多 40 条 AI 蛇），
支持 **离线对战 AI** 与 **局域网创建 / 加入房间联机**；同时提供 **Windows 桌面版** 与 **Android 手机版**。
手机版支持 **多指操作**（一根手指拖动转向，另一根手指同时点加速 / 护盾 / 导弹），并按手机分辨率做了帧率优化。

| 下载 | 文件 |
|---|---|
| Windows（双击即用，无控制台黑窗） | [Releases](https://github.com/sudoevolve/snake-battle/releases/latest) → `SnakeBattle.exe` |
| Android 10+（arm64） | [Releases](https://github.com/sudoevolve/snake-battle/releases/latest) → `SnakeBattle.apk` |

![主菜单](screenshots/menu.png)

## 操作

| | 桌面（鼠标 + 键盘） | 手机（触屏，横屏） |
|---|---|---|
| 转向 | 蛇头朝鼠标方向转 | **浮动摇杆**：按住屏幕任意位置，按下点就是摇杆圆心，朝任意方向拖动即转向（拖出死区 12px 生效，松手保持当前方向） |
| 加速 | 按住鼠标左键 / 空格 | 点右下「加速」切换开 / 关 |
| 护盾 | `Q` | 点「护盾」按钮（持有护盾时出现） |
| 发射导弹 | `E` | 点「导弹」按钮（持有导弹时出现） |
| 退出 | `ESC` | 顶部「退出」 |

- 手机端支持**多指同时操作**：左手拇指按住拖动转向，右手拇指随时点「加速 / 护盾 / 导弹」，互不打断；拖动时按下点会显示摇杆圆环与方向圆点
- 按钮只在对应道具可用时占用触摸区域（没有护盾 / 导弹时，右下角空白处照样能按出摇杆）

- 加速会持续消耗长度并在身后掉落光点；长度不足 158 时无法加速（加速圈内除外）
- 吃光点 +3 分 / 长 11，大光点 +15 分 / 长 46，星星 +60 分 / 长 90；出局蛇会沿身体化成一片光点
- 让对手的头撞上你的身体：+60 分并记 1 次击杀
- 阵亡后 2.6 秒重生（分数保留），重生附带 2.4 秒无敌闪烁
- 头撞墙、头撞到任何非友方蛇都会出局（护盾不防撞墙）

## 对局模式

主菜单 / 房间大厅可选模式；联机时以房主所选为准，随开局同步给所有人。

| 模式 | 规则 |
|---|---|
| **无尽** | 不设时限，阵亡重生，刷高分 |
| **限时** | 3 分钟，时间到按分数结算并显示前五名，可「再来一局」 |
| **团战** | 红 / 黄 / 蓝三队混战，同队不互相伤害；吃光点、击杀敌队都给队伍加分；先到 **4000 分** 的队伍获胜（5 分钟无人达标按分数判定） |
| **赏金** | 3 分钟；地图上有一只金冠「盗宝蛇」，击杀 +500 欢乐币；「欢乐币」+50；分数（欢乐币）最高者获胜 |
| **太空逃亡** | 20 人大逃杀：每人 3 颗生命之心，心耗尽出局，最后一人获胜。安全区分阶段收缩，待在红色辐射区持续掉心；进食可以回心；撞开「神秘宝箱」+1 心 +1000 分并开出磁铁 / 蘑菇 / 生命 / 导弹；拿到导弹可发射，命中打掉对方 1 颗心。时限 4 分钟 |
| **挑战** | 3 分 30 秒；第 62 秒 / 112 秒各有一波「危机增援」；最后 45 秒进入 **BONUS TIME**：全部得分 ×2 并不断刷新星星 |

## 道具

道具会不定时刷新在场地各处并缓慢漂移，即将过期时闪烁；刷新时顶部战报会提示。

| 道具 | 效果 |
|---|---|
| 加速圈（绿色大圈） | 圈内加速 **不消耗长度也不掉光点**，长度不够也能加速；不防撞墙 |
| 小火箭 | 20 秒内加速速度 ×1.28 |
| 护盾 | 拾取后进入手持栏（最多 1 个，生效中不能再捡）；手动开启 **5 秒无敌**，可穿过蛇身，不防撞墙 |
| 磁铁 | 自动生效 8 秒，把 300 范围内的光点吸向蛇头 |
| 蘑菇 | 长度立刻涨到 500，持续 10 秒后回落到原长度 |
| 欢乐币 | +50 欢乐币与 +50 分 |
| 复活卡 | 阵亡时自动消耗一张，**保留 50% 长度**原地复活（分数保留），最多叠 2 张 |
| 体积转换 | 扣自己 200 长度，分出 2 条同色小蛇（AI 操控）搅乱战场 |
| 头盔 | 自动挡下一次伤害（碰撞、导弹），挡下后获得 2.4 秒无敌 |
| 神秘宝箱 | 太空逃亡专属：撞击 +1 心 +1000 分，并随机开出磁铁 / 蘑菇 / 生命 / 导弹 |

## AI 与地图

- 地图 **5200 × 3600**（约原来的 3.3 倍），默认 **24 条 AI 蛇**，可在菜单 / 大厅调 0~40 条（逃亡模式最多 19 条 AI，凑满 20 人）
- AI 会抢光点、抢道具、提前避障，比对手长时预判拦截，危急时开护盾，有导弹会还击；逃亡模式会主动往安全区跑
- 难度三档：**简单**（反应慢、不围杀）/ **普通**（标准）/ **困难**（反应快、视野远、频繁加速、同等长度也敢绕前拦截）
- 联机时以房主选的模式、AI 数量与难度为准

## 截图

| 无尽 · 加速圈 | 团战 · 三队比分 |
|---|---|
| ![无尽](screenshots/game-endless.png) | ![团战](screenshots/game-teams.png) |

| 赏金 · 倒计时与欢乐币 | 太空逃亡 · 安全区 / 生命之心 / 宝箱 |
|---|---|
| ![赏金](screenshots/game-bounty.png) | ![逃亡](screenshots/game-escape.png) |

| 结算面板 | 房主大厅 |
|---|---|
| ![结算](screenshots/game-result.png) | ![大厅](screenshots/lobby-host.png) |

| 手机 · 主菜单 | 手机 · 战场（加速已开） |
|---|---|
| ![手机菜单](screenshots/touch-menu.png) | ![手机战场](screenshots/touch-game.png) |

| 手机 · 房主大厅 | 局域网客户端 |
|---|---|
| ![手机大厅](screenshots/touch-host.png) | ![联机](screenshots/lan-client.png) |

## 局域网联机

1. **房主**：主菜单点「创建房间」。界面显示本机地址 `IP:端口`（默认 `47610`，被占用自动顺延到 `47617`）；选模式、AI 数量（0~40）、AI 难度，点「开始游戏」。
2. **其他玩家**：同一 Wi-Fi / 局域网下点「加入房间」，填好呼号与房主地址（例如 `192.168.1.20:47610`），点「连接房主」；连上后显示玩家列表，房主开始后自动进入战场。桌面版与 Android 版可以互相联机。
3. 房主做权威模拟，以 20Hz 下发快照（模式 / 计时 / 队伍分 / 安全区 / 道具 / 导弹 / 蛇的状态）；客户端对蛇头做插值，并用同一套算法在本地重建蛇身。
4. 玩家掉线后由 AI 接管那条蛇；房主离开房间则房间关闭；房间最多 8 人。结算后房主点「再来一局」，所有客户端直接重开。
5. 首次开房 Windows 防火墙可能弹窗，请勾选「专用网络」允许；手机与电脑需要在同一局域网。

### 联机协议

TCP，帧格式 `uint32 小端长度 + uint8 类型 + 负载`：

| 类型 | 方向 | 内容 |
|---|---|---|
| `HELLO` | C→H | 昵称 |
| `INPUT` | C→H | 期望方向向量 (x, y) + 加速标记 + 动作位（bit0 护盾 / bit1 导弹），客户端 30Hz 发送 |
| `WELCOME` | H→C | 分配到的蛇 id 与颜色 |
| `ROSTER` | H→C | 全部蛇 id / 颜色 / 标记 / 昵称（含 AI 与小蛇） |
| `START` | H→C | AI 难度 + 模式，客户端收到后（重新）进入战场 |
| `SNAPSHOT` | H→C | 20Hz：模式 / 计时 / 结算 / 安全区 / 队伍分，每条蛇的头位置、朝向、半径、长度、分数、击杀、队伍、生命之心、持有道具，全部光点、道具、导弹、事件与公告 |

## 手机端适配与性能

- **原始触摸 + 多指**：`aino.hpp` 本地补充了 `WindowConfig::raw_touch`（关闭「竖滑 = 滚动」手势判别，按住期间持续上报）与 `Input::touches[4]`（按手指固定槽位的多指触点），菜单按钮仍走原来的鼠标模拟，游戏内走多指触点
- **渲染分辨率**：`render_density = 1.5`、`render_max_pixels = 1.1e6`，缓冲按「逻辑尺寸 × 1.5」分配（1080 宽手机约 590×1300），系统放大铺满；像素量约为满物理分辨率的三分之一
- **绘制优化**：蛇身节点按视野剔除（长蛇大半截在屏外时不画）；非无敌状态下轮廓 / 眼睛改不透明色，走 `raster_circle` 的整行快填；加速与自身光晕缩小；小地图光点抽稀
- **触屏界面**：横屏布局（`sensorLandscape`），触屏模式下有多种紧凑布局：模式选择、人数步进、呼号 / 色板、房主大厅与结算面板都已按窄屏重排

## 构建

### Windows（MSVC）

需要 Visual Studio 的「使用 C++ 的桌面开发」工作负载与 Windows SDK，脚本会自己找 `vcvars64.bat` 和 `cl.exe`：

```bash
python build.py              # main.cpp -> SnakeBattle.exe（GUI 子系统，无控制台黑窗）
python build.py --console    # 调试版：保留控制台
```

联机用到 Winsock2，链接时自动带上 `ws2_32.lib`。

### Android（APK）

需要 Python 3.10+、JDK 17+，以及 Android SDK Platform 35、Build-Tools、NDK 26+、CMake 3.22+ 和 Ninja；
FreeType 源码可离线指定（也可让 CMake 自动下载）：

```bash
export ANDROID_HOME=/path/to/android-sdk
export JAVA_HOME=/path/to/jdk-17
export AINO_FREETYPE_DIR=/path/to/freetype-2.13.3   # 可选：离线构建
python android/build_apk.py                         # 输出 android/build/SnakeBattle.apk（arm64-v8a）
```

应用名、包名、版本与源码列表在 `android/project.json`；横屏与 `INTERNET` 权限在 `android/app/AndroidManifest.xml`。
APK 内含 FreeType 字体渲染代码（FTL 许可）：

This software is based in part on the work of the FreeType Team (https://freetype.org/).

### 自检

```bash
python build.py main.cpp SnakeBattleTest.exe --console   # 控制台版便于看输出
SnakeBattleTest.exe --selftest
```

`--selftest` 不需要窗口：对六种模式各跑 25 秒模拟（检查位置有限、光点 / 道具在刷新），
验证限时模式跑满自动结算、团战到 4000 分判胜、逃亡模式超时结算，
再用真实房主 / 客户端代码走完 HELLO → WELCOME / ROSTER → START → SNAPSHOT 回环，最后让客户端掉线并连跑 15 秒确认转成 AI。

桌面调试还支持 `SNAKE_TOUCH=1`：用 900×420 小窗口预览手机触屏布局与虚拟摇杆。

## 目录

| 文件 | 说明 |
|---|---|
| `game.hpp` | 核心模拟（与 aino / 网络解耦）：蛇、光点、六种模式、全部道具、安全区、导弹、AI 与难度 |
| `net.hpp` | 局域网：非阻塞 TCP + 长度前缀帧，Windows 用 Winsock2，Android / Linux 用 POSIX socket |
| `main.cpp` | 界面与渲染：主菜单 / 大厅 / 加入 / 战场 / HUD / 结算，桌面与触屏两套布局，协议编解码与 `--selftest` |
| `endfield-theme.hpp` | 终末地主题库（包含即替换 aino 默认主题） |
| `aino.hpp` | aino 0.5.8（含主题提供者补丁） |
| `build.py` | Windows MSVC 构建脚本 |
| `android/` | Android 打包工程（`project.json`、`build_apk.py`、CMake、Manifest、图标） |
| `assets/icon.png` | 应用图标原图（512×512） |
| `screenshots/` | 界面与实战截图 |

## 第三方与许可

- 本项目代码：[MIT License](LICENSE)
- `aino.hpp` 来自 [sudoevolve/aino](https://github.com/sudoevolve/aino)（Apache-2.0），`endfield-theme.hpp` 来自 [sudoevolve/endfield-theme](https://github.com/sudoevolve/endfield-theme)（MIT）；许可证见 [third_party/aino-LICENSE-Apache-2.0.txt](third_party/aino-LICENSE-Apache-2.0.txt)
- Android 包内含 FreeType（FTL 许可）
