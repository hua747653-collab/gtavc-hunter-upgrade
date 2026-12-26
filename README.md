# GTAVC Hunter Upgrade

Lightweight, single-purpose `.asi` plugin for **Grand Theft Auto: Vice City (PC v1.0 US)** that upgrades the **Hunter (Apache)** helicopter's machine gun with real **Minigun** rounds and replaces its inaccurate vanilla auto-aim with a smart vehicle + ped dual lock-on system.

一个超轻量、单功能、零外部依赖的 **GTA: Vice City（PC 1.0 US）** `.asi` 插件：把阿帕奇（Hunter）武装直升机的原版机枪升级为威力更强的**加特林（Minigun）子弹**，并彻底修复原版自动瞄准“散布过大、只锁人不锁车、隔墙乱锁”的问题。

---

## One-Prompt Auto Setup (复制给你的 AI Agent 一键自动配置)

> 把下面这段**极简提示词**直接复制给你的 AI Agent（如 Antigravity、Claude Code、Cursor 等），它会自动帮你查找游戏目录、下载并部署插件与配置：

```text
请帮我自动配置 GitHub 仓库 https://github.com/hua747653-collab/gtavc-hunter-upgrade 到我的 GTA Vice City v1.0 US：
1. 自动查找我的 gta-vc.exe 路径，没找到再问我；
2. 确认游戏目录有 ASI Loader（如 dinput8.dll / vorbisFile.dll），缺少的话提醒我；
3. 从最新 Release 下载 HunterUpgrade.asi 和 HunterUpgrade.ini，放到游戏 scripts/ 目录（没有就创建）；
4. 告诉我已部署完成，以及进游戏后如何查看 scripts/HunterUpgrade.log 确认生效。
```

---

## Why Vanilla Hunter MG Feels Weak & Inaccurate / 原版痛点

Verified directly against `gta-vc.exe` (1.0 US, MD5 `2BDFF005CDFAF63FA7C71C1DB9274AD6`):

| Issue / 问题 | Vanilla (`gta-vc.exe` 1.0 US) | HunterUpgrade |
| :--- | :--- | :--- |
| Weapon type / 武器类型 | `0x598219`: `WEAPONTYPE_HELICANNON` (`0x23`), damage `100` | Optional swap to `WEAPONTYPE_MINIGUN` (`0x21`), configurable damage (default `200`) |
| Fire interval / 射速间隔 | `0x5981FE`: `60ms` (~16.6 shots/s) | Configurable (default `25ms`, ~40 shots/s) |
| Range trap / 射程差异 | `HeliCannon`: `100m`, `Minigun`: `75m` | Temporarily overrides `m_fRange` / `m_nDamage` during the Hunter shot only, then restores immediately (**does not affect handheld Minigun**) |
| Huge spread / 巨大散布 | `0x5D1B66`: `inaccuracyMult = 0.30` (3× Sea Sparrow's `0.10`) | Redirects the `fld` operand to plugin variable (default `0.01`, set `0.0` for laser accuracy) without mutating shared constants |
| Auto-aim target / 自瞄目标 | `0x5D1B17` → `0x5CA400`: max 15 peds, **no vehicles**, no LOS check | Scans up to 64 vehicles + 64 peds, skips self/dead/wrecked entities, checks building/object LOS (`CWorld::ProcessLineOfSight`), slight vehicle priority |

---

## Features / 特性

- **Non-destructive**: pure `.asi` + `.ini` in `scripts\`, never modifies `gta-vc.exe` or `data\weapon.dat`. Remove `HunterUpgrade.asi` to restore vanilla instantly.
- **Byte-signature verification**: validates all 5 instruction patterns before patching; writes diagnostics to `scripts\HunterUpgrade.log`.
- **Zero MinGW runtime dependencies**: compiled statically for 32-bit x86 (`pei-i386`), imports only `KERNEL32.dll` and Windows UCRT.
- **Scoped overrides**: handheld Minigun and normal car/bike drive-bys are completely unaffected.

---

## Installation / 安装

1. Make sure you have **GTA: Vice City v1.0 US** and an **ASI Loader** (e.g. Ultimate ASI Loader).
2. Download or build `HunterUpgrade.asi`.
3. Copy `HunterUpgrade.asi` and `HunterUpgrade.ini` into your game's `scripts\` folder.
4. Launch the game and check `scripts\HunterUpgrade.log` for `All patches installed successfully.`

---

## Configuration (`HunterUpgrade.ini`)

```ini
[Weapon]
; 1 = Use Minigun bullets (WEAPONTYPE_MINIGUN), 0 = keep vanilla HeliCannon
UseMinigun = 1
; Hunter MG damage per shot (vanilla HeliCannon=100, Minigun=140)
Damage = 200
; Hunter MG range in meters (vanilla HeliCannon=100, Minigun=75)
Range = 120.0
; Fire interval in ms (vanilla=60, recommended 20~35)
FireIntervalMs = 25

[AutoAim]
; 1 = Enable enhanced auto-aim, 0 = keep vanilla auto-aim
Enabled = 1
; Bullet spread multiplier (vanilla=0.30, 0.0=laser accurate, 0.01=tight)
Spread = 0.01
; Max auto-aim cone angle in degrees (vanilla=30.0)
MaxAngleDeg = 30.0
; Allow locking onto vehicles (vanilla=0, 1=enabled)
LockVehicles = 1
; Allow locking onto peds (vanilla=1, 1=enabled)
LockPeds = 1
; Check building/object line of sight to avoid locking through walls (1=enabled)
CheckLineOfSight = 1
```

---

## Building from Source / 从源码编译

Requires **MinGW-w64 (32-bit i686)** with `g++` (C++17).

```powershell
# Build only
.\build.ps1

# Build with a specific g++ path and deploy to your game's scripts folder
.\build.ps1 -Gpp "C:\path\to\i686-w64-mingw32-g++.exe" -GameScriptsDir "C:\path\to\GTA Vice City\scripts"
```

---

## License

[MIT](LICENSE)
