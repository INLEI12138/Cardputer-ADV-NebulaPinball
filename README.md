# Nebula Pinball · 星云弹珠

**[中文](#中文) | [English](#english)**

![Nebula Pinball screenshots](docs/cover.png)

---

## 中文

一款给 **M5Stack Cardputer ADV** 做的竖屏 3D 弹珠台游戏。把 Cardputer 竖过来拿，长按方向键蓄力，把钢珠打上台面。全部画面由软件实时渲染：透视 3D 台面、钢丝轨道斜坡、金属质感的钢珠、动态灯光、火花和拖尾。

> 截图直接来自固件的渲染代码，分辨率与真机屏幕一致（135×240，放大 2 倍显示）。

### 特色

- **竖屏玩法**：屏幕旋转成 135×240 竖屏，像真正的弹珠台一样从下往上打
- **蓄力发射**：长按发射键，挡板下方的 POWER 灯条从绿到红；发射道弹簧会被压缩
- **3D 透视台面**：墙、蘑菇头、弹弓、挡板都有高度和阴影
- **WORMHOLE 钢丝轨道**：立体斜坡，带坡度物理，力度不够会滚回来；入口有旋转器
- **台面机关**：3 个蘑菇头弹射器、2 个弹弓、3 个落下式靶、中央黑洞、左下 KICKBACK 回弹、顶部 3 条通道、回球道 / 出界道
- **玩法系统**：倍率（最高 5X）、SKILL SHOT、JACKPOT、COMBO、6 种轮换任务、开局 6 秒救球、最高分保存
- **灯光效果**：追逐灯、发光、能量纹路脉冲、闪光罩、灯光秀、火花粒子、钢珠拖尾、震屏
- **音效**：使用 Cardputer 内置扬声器

### 操作

先把 Cardputer **逆时针转 90° 竖着拿**（键盘在右，屏幕在左）。

| 按键 | 功能 |
|---|---|
| `,`（原「←」键，竖拿时朝下） | 长按蓄力，松开发射 |
| `;`（原「↑」键，竖拿时朝左） | 左挡板 |
| `.`（原「↓」键，竖拿时朝右） | 右挡板 |
| `空格` / `G0` 按键 | 也可以蓄力发射 |
| `R` | 画面旋转 180°（换另一种竖拿方向，按键会自动对调） |
| `M` | 静音 |
| `Enter` | 暂停 |

### 玩法

- 发射后 6 秒内掉球会被救回（SAVE 灯闪烁）
- 发射时顶部有一条通道在闪，直接滚进去 = **SKILL SHOT** +5000
- 顶部 3 条通道全部点亮 → 倍率 +1（最高 5X）；按挡板可以轮换亮灯的通道
- 打倒中间 3 个落下式靶 → 点亮 **JACKPOT**，再打上钢丝轨道得 25000，同时重新点亮 KICKBACK
- 5 秒内连续两次打上轨道 = **COMBO** +10000
- 中央黑洞会吸住钢珠再向上喷出
- 顶栏显示当前任务，完成一个 +10000

### 安装

**方法 1：SD 卡 + Launcher**
1. 下载 [`bin/NebulaPinball.bin`](bin/NebulaPinball.bin)（应用固件，给 Launcher 用）
2. 拷到 SD 卡
3. 在 Cardputer 上用 [Launcher](https://github.com/bmorcelli/Launcher) 选择这个文件安装

**方法 2：M5Burner**
在 M5Burner 里搜索 **Nebula Pinball**，选择 Cardputer 设备烧录。
也可以用 esptool 把 [`bin/NebulaPinball-M5Burner.bin`](bin/NebulaPinball-M5Burner.bin)（合并好的完整固件）烧到地址 `0x0`。

**方法 3：自己编译**
```bash
cd firmware
pio run            # 编译
pio run -t upload  # 通过 USB 烧录
```
使用 PlatformIO，依赖 `M5Cardputer`、`M5Unified`、`M5GFX`（会自动安装）。

### 网页 Demo

[`web/index.html`](web/index.html) 是游戏的网页版，在浏览器里直接打开就能玩，可以切换「真机像素」和「高清预览」画质。

### 技术说明

- 不用 PSRAM：开机时把静态台面预渲染到一块 135×240 的 RGB565 缓冲区，每帧只重画动态内容（灯、挡板、钢珠、粒子）
- 自己写的软件光栅：抗锯齿多边形填充、半透明混合、发光叠加
- 物理：720 Hz 固定步长子步；钢珠在斜坡上按路径一维运动，并计算坡度势能
- 开机时自动检测哪种旋转是竖屏

### 作者

INLEI · 用 Claude 协助开发

---

## English

A portrait-mode 3D pinball game for the **M5Stack Cardputer ADV**. Turn the Cardputer sideways, hold the arrow key to charge the plunger, and launch a steel ball onto the table. Everything is rendered in software in real time: a perspective 3D playfield, a wire-ramp habitrail, a shiny steel ball, dynamic lighting, sparks and motion trails.

> The screenshots come straight from the firmware's rendering code at the device's real resolution (135×240, shown at 2×).

### Features

- **Portrait play**: the screen is rotated to 135×240, so you shoot up the table like a real pinball machine
- **Charged launch**: hold the fire key and the POWER bar under the flippers fills from green to red while the plunger spring compresses
- **3D perspective table**: walls, bumpers, slingshots and flippers all have height and cast shadows
- **WORMHOLE wire ramp**: an elevated ramp with slope physics (weak shots roll back down) and a spinner at the entrance
- **Toys**: 3 pop bumpers, 2 slingshots, 3 drop targets, a center black hole, a left-outlane KICKBACK, 3 top rollover lanes, inlanes and outlanes
- **Rules**: playfield multiplier (up to 5X), SKILL SHOT, JACKPOT, COMBO, 6 rotating missions, 6-second ball save, saved high score
- **Lighting**: chase lights, glow, pulsing energy cracks, flashers, light shows, spark particles, ball trail, screen shake
- **Sound** through the Cardputer's built-in speaker

### Controls

Hold the Cardputer **rotated 90° counter-clockwise** (keyboard on the right, screen on the left).

| Key | Action |
|---|---|
| `,` (the ← key, now pointing down) | Hold to charge, release to launch |
| `;` (the ↑ key, now pointing left) | Left flipper |
| `.` (the ↓ key, now pointing right) | Right flipper |
| `Space` / `G0` button | Also charges and launches |
| `R` | Rotate the screen 180° for the other portrait grip (keys swap automatically) |
| `M` | Mute |
| `Enter` | Pause |

### How to play

- Lose the ball within 6 seconds of launching and it comes back (the SAVE lamp blinks)
- One top lane blinks at launch; roll straight into it for a **SKILL SHOT** (+5,000)
- Light all 3 top lanes to raise the multiplier (up to 5X); press a flipper to rotate the lit lanes
- Knock down all 3 drop targets to light **JACKPOT**: make the wire ramp for 25,000. This also relights the KICKBACK
- Make the ramp twice within 5 seconds for a **COMBO** (+10,000)
- The center black hole captures the ball, then fires it back up
- The top bar shows the current mission; each one completed is worth +10,000

### Install

**Option 1: SD card + Launcher**
1. Download [`bin/NebulaPinball.bin`](bin/NebulaPinball.bin) (app image for Launcher)
2. Copy it to your SD card
3. Install it on the Cardputer with [Launcher](https://github.com/bmorcelli/Launcher)

**Option 2: M5Burner**
Search for **Nebula Pinball** in M5Burner and flash it to your Cardputer.
You can also flash [`bin/NebulaPinball-M5Burner.bin`](bin/NebulaPinball-M5Burner.bin) (merged full image) at offset `0x0` with esptool.

**Option 3: Build from source**
```bash
cd firmware
pio run            # build
pio run -t upload  # flash over USB
```
Requires PlatformIO. Dependencies (`M5Cardputer`, `M5Unified`, `M5GFX`) install automatically.

### Web demo

[`web/index.html`](web/index.html) is a browser version of the game. Open it to play, and switch between "device pixels" and the 3× HD preview.

### Technical notes

- No PSRAM needed: the static table is pre-rendered once at boot into a 135×240 RGB565 buffer, and each frame redraws only what moves (lights, flippers, ball, particles)
- Custom software rasterizer: anti-aliased polygon fill, alpha blending and additive glow
- Physics: fixed 720 Hz sub-steps; on the ramp the ball moves along a 1D path with slope potential energy
- The firmware detects the portrait screen rotation at boot

### Author

INLEI · built with help from Claude

---

License: [MIT](LICENSE)
