---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - gta-sa
  - memory-addresses
  - reverse-engineering
  - debugging
  - modding
---

# GTA SA Key Memory Addresses

## Version: 1.0 US (Hoodlum)

### Global Values
| Address | Type | Description |
|---------|------|-------------|
| `0xB7CE50` | dword | Money |
| `0xBAA420` | - | Wanted Level |
| `0x8CDEE4` | dword | Max wanted level |
| `0x8D5104` | byte | Current blur level |
| `0x8CB7A5` | byte | Current Radio Station ID |
| `0xB700F0` | dword | Current Car ID |
| `0xB7CB49` | byte | Game freeze / Menu show |
| `0x863984` | float | Gravity (default: 0.008f) |
| `0xB7CB64` | float | Game speed percent |
| `0xB7CEE4` | byte/bool | Is infinite run |
| `0xB7CEE6` | byte/bool | Is player fireproof |
| `0x96C009` | byte/bool | Is paynspray free |
| `0xA444A4` | byte/bool | Is radar greyed out |
| `0x8D2530` | float | Pedestrian density multiplier |
| `0x8A5B20` | float | Vehicle density multiplier |
| `0xB6F065` | byte/bool | Widescreen (cutscene view) |
| `0xB790B8` | byte | Photographs taken |
| `0xA9AD74` | byte | Tags number |
| `0xB791E4` | byte | Horseshoes number |
| `0xB791EC` | byte | Oysters number |

### Time/Timers
| Address | Type | Description |
|---------|------|-------------|
| `0xB70158` | dword | Weather/time timer (ms) |
| `0xB610E0` | dword | Global timer (ms, read only) |
| `0xB7CB84` | dword | Global timer (ms, while not in menu) |
| `0xA5153C` | dword | Mission timer (count to 0) |
| `0xB7015C` | dword | Ms per second (default 1000) |
| `0xB7014E` | byte | Current Weekday (1-7) |
| `0xB79038` | dword | Days passed in game |
| `0xB70153` | byte | Current Hour |
| `0xB70152` | byte | Current Minute |

### DirectX / Rendering
| Address | Type | Description |
|---------|------|-------------|
| `0xC97C1C` | - | Window handle copy for DX device init |
| `0xC97C20` | ptr | Pointer to IDirect3D9 interface |
| `0xC97C28` | ptr | Pointer to IDirect3DDevice9 interface |
| `0xC9C040` | - | D3DPRESENT_PARAMETERS global instance |

### Player Stats
| Address | Type | Description |
|---------|------|-------------|
| `0xB790B4` | dword | Energy |
| `0xB791A4` | dword | Lung capacity |
| `0xB793D4` | float | Fat |
| `0xB793D8` | float | Stamina |
| `0xB793DC` | float | Muscle |
| `0xB793E0` | float | Health |
| `0xB793E4` | float | Sex Appeal |
| `0xB79480` | float | Respect |
| `0xB79494` | float | Pistol skill |
| `0xB794A0` | float | Shotgun skill |
| `0xB794B0` | float | SMG skill |
| `0xB794B4` | float | AK47 skill |
| `0xB794B8` | float | M4 skill |

### Skills
| Address | Type | Description |
|---------|------|-------------|
| `0xB790A0` | dword | Driving |
| `0xB7919C` | dword | Flying |
| `0xB791B4` | dword | Bike |
| `0xB791B8` | dword | Cycling |
| `0xB791C4` | dword | Gambling luck |

### Display Settings
| Address | Type | Description |
|---------|------|-------------|
| `0xBA6784` | dword | Brightness |
| `0xBA676C` | byte | Radar Mode (0=maps+blips, 1=blips, 2=off) |
| `0xBA6769` | byte | Hud Mode (0=off, 1=on) |
| `0xBA678C` | byte | Subtitles |
| `0xBA6788` | float | Draw Distance |
| `0xBA6794` | byte | Frame limiter |
| `0xBA6793` | byte | Widescreen |
| `0xA9AE54` | byte | Visual FX Quality |
| `0xBA680C` | byte | Mip Mapping |
| `0xBA6814` | byte | Antialiasing (1=off, 2=1x, 3=2x, 4=3x) |
| `0xBA6820` | byte | Resolution |

### Weather
| Address | Type | Description |
|---------|------|-------------|
| `0xC81318` | word | Weather lock |
| `0xC8131C` | word | Upcoming weather |
| `0xC81320` | word | Current weather |

### Radio Station IDs
1=Playback FM, 2=K Rose, 3=K-DST, 4=Bounce FM, 5=SF-UR, 6=Radio Los Santos, 7=Radio X, 8=CSR 103.9, 9=K-JAH West, 10=Master Sounds 98.3, 11=WCTR Talk Radio, 12=User Track Player, 13=Radio Off

### Cheat Addresses (byte, 0=off, 1=on)
| Address | Cheat |
|---------|-------|
| `0x969130`-`0x969132` | Weapon Sets 1-3 |
| `0x969133` | Health+Armor+250K |
| `0x969136`-`0x96913A` | Weather cheats |
| `0x96913B`-`0x96913D` | Speed cheats |
| `0x969160` | Cars Can Fly |
| `0x96916D` | Infinite Health |
| `0x969178` | Infinite Ammo, No Reload |
| `0x96918C` | Has ever cheated (dword) |

### Pool Pointers
| Address | Pool |
|---------|------|
| `0xB74484` | PtrNode Single |
| `0xB74488` | PtrNode Double |
| `0xB7448C` | EntryInfoNode |
| `0xB74490` | Peds |
| `0xB74494` | Vehicles |
| `0xB74498` | Buildings |
| `0xB7449C` | Objects |
| `0xB744A0` | Dummys |
| `0xB744A4` | ColModel |
| `0xB744A8` | Task |
| `0xB744AC` | Event |
| `0xB744B0` | PointRoute |
| `0xB744B4` | PatrolRoute |
| `0xB744B8` | NodeRoute |

### Pool Structure
- **CPed size** = `0x7C4` (1988) bytes
- **CVehicle size** = `0xA18` (2584) bytes

### SCM System
| Address | Description |
|---------|-------------|
| `0xA49960` | Start of SCM block |
| `0xA7A6A0` | Start of mission block (69000 bytes) |
| `0xA43C78` | Opcode parameters storage (max 16 params) |
| `0x8A6168` | Master jumptable (27 function pointers) |
| `0xA8B430` | Thread pool (224/0xE0 bytes each) |

### Camera (CCamera at 0xB6F028)
| Address | Description |
|---------|-------------|
| `0xB6F0DC` | Current View (0=bumper, 1=close, 2=middle, 3=furthest) |
| `0xB6F0E0` | Car View Distance |
| `0xB6F0E8` | True View Distance |

### Handling (0xC2B9DC, 224 bytes per slot)
Key offsets: +0x4=fMass, +0xC=fTurnMass, +0x10=fDragMult, +0x28=fTractionMultiplier, +0x7C=fEngineAcceleration, +0x84=fMaxVelocity, +0x94=fBrakeDeceleration

## See Also
- [[RenderWare SDK Notes]]
- [[SCM Language]]
