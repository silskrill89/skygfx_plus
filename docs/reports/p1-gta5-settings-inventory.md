# GTA V Settings / Options Inventory (P1 `dev_ng` source tree)

Date: 2026-12-25 · Lane: P1 reference survey · Scope: `C:\Users\aaaaaaaaa\Downloads\P1\gta5\` only
License rule: **the P1 tree is proprietary Rockstar/Take-Two source — reference only, never copy code.** This file records option names, structure, ranges and defaults only; everything must be reimplemented independently.

> **Survey caveat:** the referenced earlier survey `docs/plans/2026-10-29-p1-inventory.md` (§1-§2 license rules) does **not exist** at that path in `C:\Dev\shaisse_hub\skygfx_plus\docs\plans\`. License rule above is carried from the task prompt; no P1 code was copied.

## Legend (refs are relative to `gta5/src/dev_ng/`, except `XML`)
| Abbrev | File |
|---|---|
| `PM.cpp` / `PM.h` | `game/frontend/PauseMenu.cpp` / `PauseMenu.h` |
| `PM.psc` / `PMData.psc` | `game/frontend/PauseMenu.psc` / `PauseMenuData.psc` |
| `CSM.cpp` | `game/frontend/CSettingsMenu.cpp` |
| `PS.h` / `PS.cpp` | `game/frontend/ProfileSettings.h` / `.cpp` |
| `SM.h` / `SM.cpp` | `game/system/SettingsManager.h` / `.cpp` |
| `SD.cpp` | `game/system/SettingsDefaults.cpp` |
| `KM.cpp` | `game/frontend/KeyMappingMenu.cpp` |
| `XML` | `gta5/build/dev_ng/common/data/ui/pausemenu.XML` |

## 1. Settings architecture (three stores, one menu layer)
- **Menu prefs (in-memory, keyed by `eMenuPref`)**: `PM.h:110-315` enum (~130 prefs); defaults set in `CPauseMenu::SetDefaultValues` (`PM.cpp:11425`) and per-tab `Restore*Defaults` (`PM.cpp:11835-12000, 12063, 12202, 12944`). **Gameplay** prefs are mirrored to `CProfileSettings`.
- **Profile settings (per-user)**: `CProfileSettings::ProfileSettingId` (`PS.h:54-337`, append-only numeric ids with reserved gaps; `PS.h:50-53`, `:150`, `:191`). Missing id → `GetInt` returns `0` (`PS.cpp:1113`). PC file: `user:/pc_settings.bin` or RGSC title-profile dir (`PS.cpp:136-137, 544-560`); consoles: platform profile blob (`PS.cpp:118-126`). Sync: `UpdateMenuOptionsFromProfile` / `UpdateProfileFromMenuOptions` (`PM.cpp:12995+`).
- **Graphics + video settings (`Settings`)**: `CGraphicsSettings` / `CVideoSettings` / `CSystemSettings` / `CAudioSettings` (`SM.h:50-233`); saved as `user:/settings.xml` (`SM.cpp:38-48, 1212-1320`) with per-GPU auto defaults from `SettingsDefaults` (`SD.cpp:2353+, 2805 InitializeToMaximumDefaultSettings`, downgrade ladder `:2698+`). `m_VideoCardDescription` mismatch regenerates defaults (`SM.cpp:1278-1285`).
- **Menu definitions**: base `XML` (`DisplayValues` at `:171-544`; screens at `:1822+`) + enums `PM.psc` (prefs) and `PMData.psc` (`eMenuOption`, `eMenuScreen`). PC `update.rpf` menu XML is **not** in this snapshot; PC-only screens are reconstructed below from code/defaults and marked `*PC-extra*`.
- **Key bindings**: data-driven categories from control mapping metadata (`CControl::GetMappingCategories`, `game/system/control.cpp:5685`); `KM.cpp`.

## 2. Inventory by tab (real P1 screen names / label keys)
Control column: `T` toggle, `L` list/stepper, `S` slider, `A` action/trigger, `B` key bind. `T*` = toggle rendered from a custom (non Off/On) display pair.
Defaults are the `SetDefaultValues` / `Restore*` / `SettingsDefaults` values (hardware-auto whereas noted).

### 2.1 Controls / Gamepad — `MENU_UNIQUE_ID_SETTINGS_CONTROLS` (`PM_PANE_CON`), XML:1951-1976
| Display (label key) | Pref | Ctl | Values / range | Default | Gating / notes | Ref |
|---|---|---|---|---|---|---|
| Targeting Mode (`MO_TAR`) | PREF_TARGET_CONFIG | L | Easy, Normal, Expert Lite, Expert (`MO_TAR1..4`) | `DEFAULT_TARGETING_MODE` (FreeAim/AssistedAim) | MP variant `InitiallyDisabled` | XML:1954-1955; PM.cpp:222-224, 11461 |
| Vibration (`MO_VIB`) | PREF_VIBRATION | T | Off/On | ON | — | XML:1956; PM.cpp:11476, 11645 |
| Invert Look (`MO_INV`) | PREF_INVERT_LOOK | T | Off/On | 0 | — | XML:1957; PM.cpp:11460 |
| Controller Layout (`MO_CTY`) | PREF_CONTROL_CONFIG | L | 12 layouts (`MO_CCONF_1..12`) | 0 (Standard) | hidden on RemotePlay | XML:1958; PM.cpp:11456 |
| Look Sensitivity (`MO_LK_SENS`) | PREF_LOOK_AROUND_SENSITIVITY | S | 0..14 (`SENSITIVITY_SLIDER_MAX`) | 5 | — | XML:1959; PM.h:390 |
| Controller Sensitivity (`MO_SENS`) | PREF_CONTROLLER_SENSITIVITY | S | 0..14 | 5 | — | XML:1960; PM.cpp:11462 |
| FP Controls (`MO_CTY_FPS`) | PREF_CONTROL_CONFIG_FPS | L | 12 layouts | 0 | hidden on RemotePlay | XML:1961; PM.cpp:11457 |
| FP Look Sensitivity (`MO_FPS_LSENS`) | PREF_FPS_LOOK_SENSITIVITY | S | 0..14 | 5 | — | XML:1962; PM.cpp:11489 |
| FP Aim Sensitivity (`MO_FPS_ASENS`) | PREF_FPS_AIM_SENSITIVITY | S | 0..14 | 5 | — | XML:1963; PM.cpp:11490 |
| FP Field of View (`MO_FPS_FOV`) | PREF_FPS_FIELD_OF_VIEW | S | 0..14 | 5 | — | XML:1964; PM.cpp:11488 |
| FP Ragdoll (`MO_FPS_RAG`) | PREF_FPS_RAGDOLL | T | Off/On | ON | — | XML:1965; PM.cpp:11498 |
| FP Combat Roll (`MO_FPS_ROLL`) | PREF_FPS_COMBATROLL | T | Off/On | ON | — | XML:1966; PM.cpp:11499 |
| FP Head Bob (`MO_FPS_HDB`) | PREF_FPS_HEADBOB | T | Off/On | ON | — | XML:1967; PM.cpp:11500 |
| FP Third-Person Cover (`MO_FPS_TPC`) | PREF_FPS_THIRD_PERSON_COVER | T | Off/On | OFF | — | XML:1968; PM.cpp:11501 |
| Invert Mouse (`MO_INVMOUSE`) | PREF_INVERT_MOUSE | T | Off/On | 0 | x64 only | XML:1969; PM.cpp:11465 |
| Sniper Zoom (`MO_SNIPE`) | PREF_SNIPER_ZOOM | T | Off/On | ON | — | XML:1970; PM.cpp:11441 |
| Alternate Handbrake (`MO_DHB`) | PREF_ALTERNATE_HANDBRAKE | T | Off/On | OFF | hidden on RemotePlay | XML:1972; PM.cpp:11458 |
| Alternate Drive-by (`MO_ADB`) | PREF_ALTERNATE_DRIVEBY | T* | `MO_ADB_OFF` / `MO_ADB_ON` | ON | hidden on RemotePlay | XML:1973; XML:262-266; PM.cpp:11459 |
| Controller Light Effect (`MO_LTE`) | PREF_CONTROLLER_LIGHT_EFFECT | T | Off/On | 1 | PS4 only | XML:1974; PM.cpp:11476 |
| Restore Defaults (`MO_RDF`) | — | A | `RESTORE_DEFAULTS_CONTROLS` | — | resets this tab only | XML:1975; PM.cpp:8522 |
| *PC-extra* Aim Deadzone | PREF_AIM_DEADZONE | S | 0..14 | 14 | row not in snapshot | PM.cpp:11494, 11845 |
| *PC-extra* Aim Acceleration | PREF_AIM_ACCELERATION | S | 0..14 | 7 | row not in snapshot | PM.cpp:11495, 11846 |
| *PC-extra* FP Aim Deadzone | PREF_FPS_AIM_DEADZONE | S | 0..14 | 14 | row not in snapshot | PM.cpp:11492, 11842 |
| *PC-extra* FP Aim Acceleration | PREF_FPS_AIM_ACCELERATION | S | 0..14 | 7 | row not in snapshot | PM.cpp:11493, 11843 |
| *PC-extra* Cinematic Shooting | PREF_CINEMATIC_SHOOTING | T | Off/On | OFF | item commented out XML:1971 | XML:1971; PM.cpp:11434 |

### 2.2 Keyboard & Mouse — `MENU_UNIQUE_ID_SETTINGS_MISC_CONTROLS` (`PM_PANE_MCON`), XML:1978-1988 (x64)
| Display (label key) | Pref | Ctl | Values / range | Default | Gating / notes | Ref |
|---|---|---|---|---|---|---|
| Mouse Input Method (`MO_MTYPE`) | PREF_MOUSE_TYPE | L | Raw, DirectInput, Windows (`MO_MT_RAW/DI/WIN`) | `RAW_MOUSE` (0) | row not in snapshot; restore in code | XML:312-317; PM.cpp:11879; mouse.h:220-223 |
| Invert Driving Mouse (`MO_MOUSEDRIVE`) | PREF_MOUSE_DRIVE | T | Off/On | 0 | — | XML:1980; PM.cpp:11882 |
| Invert Flying Mouse (`MO_MOUSEFLY`) | PREF_MOUSE_FLY | T | Off/On | 0 | — | XML:1981; PM.cpp:11883 |
| Invert Submarine Mouse (`MO_MOUSESUB`) | PREF_MOUSE_SUB | T | Off/On | 0 | — | XML:1982; PM.cpp:11881 |
| Mouse On-Foot Sensitivity (`MO_MONFSENS`) | PREF_MOUSE_ON_FOOT_SCALE | S | 0..200 (`MAX_MOUSE_SCALE`), step 10 | 50 | — | XML:1983; PM.h:398; PM.cpp:8034 |
| Mouse Driving Sensitivity (`MO_MDRVSENS`) | PREF_MOUSE_DRIVING_SCALE | S | 0..200, step 10 | 50 | — | XML:1984; PM.cpp:8034 |
| Gamepad Calibration (`MO_GAMEPAD`) | PREF_PCGAMEPAD | A | opens `CPCGamepadCalibration` | — | x64 only | XML:1985; CSM.cpp:431-436; PCGamepadCalibration.h:36-44 |
| Restore Defaults (`MO_RDF`) | — | A | `RESTORE_DEFAULTS_MISC_CONTROLS` | — | — | XML:1986 |
| *PC-extra* Mouse Plane Sensitivity | PREF_MOUSE_PLANE_SCALE | S | 0..200 | 50 | row not in snapshot | PM.cpp:11614, 11892 |
| *PC-extra* Mouse Heli Sensitivity | PREF_MOUSE_HELI_SCALE | S | 0..200 | 50 | row not in snapshot | PM.cpp:11615, 11893 |
| *PC-extra* Mouse Sub Sensitivity | PREF_MOUSE_SUB_SCALE | S | 0..200 | 50 | row not in snapshot | PM.cpp:11616, 11894 |
| *PC-extra* Mouse Acceleration | PREF_MOUSE_ACCELERATION | T | Off/On | OFF | row not in snapshot | PM.cpp:11618, 11895 |
| *PC-extra* Mouse Weight Scale | PREF_MOUSE_WEIGHT_SCALE | S | 0..10 (`DEFAULT_SLIDER_MAX`) | 0 | row not in snapshot | PM.cpp:11617, 14018 |
| *PC-extra* Toggle Aim (KBM) | PREF_KBM_TOGGLE_AIM | T | Off/On | OFF | row not in snapshot | PM.cpp:11619, 11898 |
| *PC-extra* Alternate Vehicle Mouse Controls | PREF_ALT_VEH_MOUSE_CONTROLS | T | Off/On | OFF | row not in snapshot | PM.cpp:11620, 11901 |
| *PC-extra* Invert Flying / Sub / Swap Roll-Yaw | PREF_INVERT_MOUSE_FLYING / _SUB / PREF_SWAP_ROLL_YAW_MOUSE_FLYING | T | Off/On | 0 | rows not in snapshot | PM.cpp:11466-11468, 11886-11888 |
| *PC-extra* Mouse Autocenter Bike / Car / Plane | PREF_MOUSE_AUTOCENTER_BIKE/_CAR/_PLANE | S | 0..10 | 10 | rows not in snapshot | PM.cpp:11469-11471, 11890 |

### 2.3 Audio — `MENU_UNIQUE_ID_SETTINGS_AUDIO` (`PM_PANE_AUD`), XML:1822-1849
| Display (label key) | Pref | Ctl | Values / range | Default | Gating / notes | Ref |
|---|---|---|---|---|---|---|
| SFX Volume (`MO_SFX`) | PREF_SFX_VOLUME | S | 0..10 | 9 | — | XML:1827; PM.cpp:11479 |
| Music Volume (`MO_MUS`) | PREF_MUSIC_VOLUME | S | 0..10 | 9 | hidden InMP | XML:1829; PM.cpp:11479 |
| Music Volume In MP (`MO_MUS`) | PREF_MUSIC_VOLUME_IN_MP | S | 0..10 | 9 | InMP only | XML:1828; PM.cpp:11517 |
| Dialogue Boost (`MO_DBOOST`) | PREF_DIAG_BOOST | S | 0,5,10 (step 5; max 10) | 0 | — | XML:1830; PM.cpp:6149-6190 |
| Radio Station (`MO_RST`) | PREF_RADIO_STATION | L | dynamic station list; `MO_RADOFF` at -1 | 0 | OnLandingPage only | XML:1831; PM.cpp:6048 |
| Voice Output (`MO_VOUT`) | PREF_VOICE_OUTPUT | L | 2 (`MO_VFRV`, `MO_VRRV`) | 1 | — | XML:1832; XML:414-420; PM.cpp:11542 |
| Voice Through Speakers (`MO_VOICESPKR`) | PREF_VOICE_SPEAKERS | T | Off/On | (PS3 only) | PS3 context | XML:1833 |
| Speaker Output (`MO_OUTP`) | PREF_SPEAKER_OUTPUT | L | Speakers, TV, Headset, Stereo (`MO_SPEAKERS/TVOUTP/SHEAD/SSTEREO`) | 3 (Stereo) on PC; 1 console | SS options gated on Speakers | XML:1834; PM.cpp:6099-6146, 11535-11537 |
| Controller Speaker (`MO_CTRLSPKR`) | PREF_CTRL_SPEAKER | T | Off/On | 1 | PS4 | XML:1835; PM.cpp:11522 |
| Controller Speaker (headphones) (`MO_CTRLSPKR`) | PREF_CTRL_SPEAKER_HEADPHONE | T | Off/On | 0 | PS4, HEADPHONE_ENABLED | XML:1836; PM.cpp:11523 |
| Controller Speaker Volume (`MO_CTRLSPKR_VOL`) | PREF_CTRL_SPEAKER_VOL | S | 0..10 | 5 | PS4 | XML:1837; PM.cpp:11524 |
| Pulse Headset (`MO_PULSEHEADSET`) | PREF_PULSE_HEADSET | T | Off/On | FALSE | PS4, HEADPHONE_ENABLED | XML:1838 |
| Speakers Front (`MO_SS_FRONT`) | PREF_SS_FRONT | L | Wide, Medium, Center (`MO_SPK_WIDE/MEDIUM/CENTER`) | 1 | needs Speakers output + SS_SUPPORTED | XML:1839; PM.cpp:6246-6330 |
| Speakers Rear (`MO_SS_REAR`) | PREF_SS_REAR | L | Rear, Medium, Side (`MO_SPK_REAR/MEDIUM/SIDE`) | 1 | same | XML:1840 |
| Restore Defaults (`MO_RDF`) | — | A | `RESTORE_DEFAULTS_AUDIO` | — | — | XML:1841; PM.cpp:12944 |
| *PC-extra* Interactive Music | PREF_INTERACTIVE_MUSIC | T | Off/On | TRUE | row not in snapshot | PM.cpp:11539, 12955 |
| *PC-extra* Mute Audio On Focus Loss | PREF_AUDIO_MUTE_ON_FOCUS_LOSS | T | Off/On | 1 | row not in snapshot; PC | PM.cpp:11554; PM.cpp:12904 |
| *PC-extra* Audio Scan Auto / Play Mode | PREF_UR_AUTOSCAN / PREF_UR_PLAYMODE | T / L | OnOff / `MENU_OPTION_DISPLAY_UR_PLAYMODE` | 1 / 0 | "User Radio" items; row not in snapshot | PM.cpp:11552-11553; PMData.psc:17; XML:18, 181-182 |

### 2.4 Display — `MENU_UNIQUE_ID_SETTINGS_DISPLAY` (`PM_PANE_DIS`), XML:1851-1870
| Display (label key) | Pref | Ctl | Values / range | Default | Gating / notes | Ref |
|---|---|---|---|---|---|---|
| First Person Toggle (`MO_FPS_TOGGLE`) | PREF_FPS_PERSISTANT_VIEW | T | Off/On | FALSE | — | XML:1852; PM.cpp:11487 |
| Camera Height (`MO_CAMERAHEIGHT`) | PREF_CAMERA_HEIGHT | L | Low, High (`MO_LOW/HIGH`) | 0 | — | XML:1853; XML:377-381; PM.cpp:11485 |
| Radar Mode (`MO_RAD`) | PREF_RADAR_MODE | L | Off, On, Blips (`MO_OFF/ON/BLI`) | 1 (On) | — | XML:1854; XML:423-430; PM.cpp:11454 |
| HUD (`MO_HUD`) | PREF_DISPLAY_HUD | T | Off/On | ON | — | XML:1855; PM.cpp:11436 |
| Reticle (`MO_HUD_TARG`) | PREF_RETICULE | L | Off, On (`MO_RETICULE_OF/ON`) | 0 | — | XML:1856; XML:432-438; PM.cpp:11438 |
| Reticle Size (`MO_RET_SIZE`) | PREF_RETICULE_SIZE | S | 0..10 | 0 | — | XML:1857; PM.cpp:11439 |
| GPS (`MO_DISPGPS`) | PREF_DISPLAY_GPS | T | Off/On | ON | — | XML:1858; PM.cpp:11440 |
| Big Radar (`PM_SETTING_11`) | PREF_BIG_RADAR | T | Off/On | FALSE | InMP only | XML:1859; PM.cpp:11583 |
| Big Radar Names (`PM_SETTING_12`) | PREF_BIG_RADAR_NAMES | T | Off/On | FALSE | InMP only | XML:1860; PM.cpp:11584 |
| Brightness (`MO_BRI`) | PREF_GAMMA | A + S | opens `CDisplayCalibration`, slider 0..30 | 18 | not a normal PREF_CHANGE row | XML:1861; PM.cpp:8217-8248; CSM.cpp:410-415; PM.cpp:11484 |
| Safe Zone Size (`MO_SAFEZONE`) | PREF_SAFEZONE_SIZE | S | 0..10 PC (`SAFEZONE_SLIDER_MAX`), 0..13 console; 7 = 90% | 7 PC / 5 console | PS4 uses system safe-area movie | XML:1862-1863; PM.h:391-395; PM.cpp:11447-11452 |
| Depth of Field (`MO_DOF`) | PREF_DOF | T | Off/On | TRUE | — | XML:1864; PM.cpp:11582 |
| Subtitles (`MO_SUB`) | PREF_SUBTITLES | T | Off/On | OFF if system lang English else ON (absent profile) | — | XML:1865; PM.cpp:11571-11580 |
| Language (`MO_LAN`) | PREF_CURRENT_LANGUAGE | L | 12 languages (`LANG_E..LANG_MEX`) | system language | Final builds only | XML:1866; XML:458-475 |
| Restore Defaults (`MO_RDF`) | — | A | `RESTORE_DEFAULTS_DISPLAY` | — | — | XML:1867; PM.cpp:11932 |
| *PC-extra* Screen Effects (SKFX) | PREF_SKFX | T | Off/On | TRUE | row not in snapshot | PM.cpp:11437, 11936 |
| *PC-extra* Measurement System | PREF_MEASUREMENT_SYSTEM | T | Off/On (Metric/Imperial) | non-English → 1 | row not in snapshot | PM.cpp:11566, 11945 |
| *PC-extra* Show Text Chat | PREF_SHOW_TEXT_CHAT | T | Off/On | TRUE | row not in snapshot | PM.cpp:11585; XML:463-469 (`PREF_SHOW_TEXT_CHAT`) |
| *PC-extra* HDR | PREF_HDR | (L/T) | default 0 | 0 | enum PM.h:155; no row found in snapshot | PM.cpp:11529 |

### 2.5 Video — `MENU_UNIQUE_ID_SETTINGS_VIDEO` (`PM_PANE_VID`), XML:1872-1889 (x64)
| Display (label key) | Pref | Ctl | Values / range | Default | Gating / notes | Ref |
|---|---|---|---|---|---|---|
| Graphics/Video Override (`GFXVID_OVERRIDE`) | PREF_GFX_VID_OVERRIDE | T | Off/On | FALSE | also duplicated on Graphics screen XML:1899 | XML:1877; PM.cpp:11590 |
| Screen Type (`VID_SCR_TYPE`) | PREF_VID_SCREEN_TYPE | L | Fullscreen, Windowed, Borderless (`VID_FULLSCREEN/SCR_WIN/SCR_BORDERLESS`) | 0 (Fullscreen) | fullscreen skipped if disallowed | XML:1878; PM.cpp:7091-7150 |
| Resolution (`VID_RESOLUTION`) | PREF_VID_RESOLUTION | L | dynamic `GetResolutionList(monitor)` | index of current/default | — | XML:1879; PM.cpp:7584 |
| Refresh Rate (`VID_REFRESH`) | PREF_VID_REFRESH | L | dynamic list for selected resolution | index 0 / current | — | XML:1880; PM.cpp:7771 |
| Output Monitor (`VID_MONITOR`) | PREF_VID_MONITOR | L | dynamic monitor list | current monitor | — | XML:1882; PM.cpp:7868 |
| Adapter (`VID_ADAPTER`) | PREF_VID_ADAPTER | L | dynamic | 0 | row commented out XML:1881; pref/code exist | XML:1881; PM.cpp:7829, 12119 |
| Aspect Ratio (`VID_ASPECT`) | PREF_VID_ASPECT | L | Auto, 3:2, 4:3, 5:3, 5:4, 16:9, 16:10, 17:9, 21:9 (`VID_ASP_*`) | 0 (Auto) | 17:9/21:9 only when physical aspect >16:9 | XML:1883; XML:388-396; PM.cpp:7706-7760 |
| VSync (`VID_VSYNC`) | PREF_VID_VSYNC | L | Off, On, Half (`MO_OFF/MO_ON/MO_VID_VSHALF`) | 1 (On); 2 (Half) at low levels | — | XML:1884; XML:386-392; SD.cpp:2389, 2704 |
| 3D Stereo (`MO_STER`) | PREF_VID_STEREO | T | Off/On | 0 / `CanUseStereo()` | VID_STEREO context | XML:1885; PM.cpp:7154 |
| 3D Convergence (`STE_CONVERGE`) | PREF_VID_STEREO_CONVERGENCE | S | 0..20 | 7 (frontend value) | VID_STEREO context | XML:1886; PM.cpp:7210; SD.cpp:2451 |
| 3D Separation (`STE_SEPAR`) | PREF_VID_STEREO_SEPARATION | S | 0..10 | 10 | item + code commented out | XML:1887; PM.cpp:12095 |
| Pause Game On Focus Loss (`VID_FOCUS`) | PREF_VID_PAUSE_ON_FOCUS_LOSS | T | Off/On | from settings.xml | also disables background gamepad input | XML:1888; PM.cpp:12132, 12175, 13220; PM.cpp:4104 |
| Restore Defaults (`MO_RDF`) | — | A | `RESTORE_DEFAULTS_VIDEO` | — | — | XML:1889; PM.cpp:8522 |

### 2.6 Graphics — `MENU_UNIQUE_ID_SETTINGS_GRAPHICS` (`PM_PANE_GFX`), XML:1896-1913 (x64) + PC-extra rows
Quality levels map to `CSettings::eSettingsLevel` {Low, Medium, High, Ultra, Custom, Special} (`SM.h:35-44`); displayed as Normal / High / Very High / Ultra.

| Display (label key) | Pref | Ctl | Values / range | Default | Gating / notes | Ref |
|---|---|---|---|---|---|---|
| Graphics/Video Override (`GFXVID_OVERRIDE`) | PREF_GFX_VID_OVERRIDE | T | Off/On | FALSE | — | XML:1899; PM.cpp:11590 |
| DirectX Version (`GFX_DXVERSION`) | PREF_GFX_DXVERSION | L | DX10, DX10.1, DX11 (`MO_GFX_DX10/DX101/DX11`) | highest supported | **restart required**; lowers dependent options | XML:1900; XML:397-403; PM.cpp:6347-6398; SM.cpp:2275 |
| Population Density (`GFX_DENSITY`) | PREF_GFX_CITY_DENSITY | S | 0..10 (stored /10 → `m_CityDensity`) | `m_CityDensity*10`, max 10 (auto) | — | XML:1901; PM.cpp:12720; SD.cpp:2831 |
| Distance Scaling (`GFX_DIST_SCALE`) | PREF_GFX_DIST_SCALE | S | 0..10 (stored /10 → `m_LodScale`) | `m_LodScale*10` (auto; 10 at max) | — | XML:1902; PM.cpp:12747; SD.cpp:2830 |
| Texture Quality (`GFX_TXTQ`) | PREF_GFX_TEXTURE_QUALITY | L | Normal, High, Very High (`MENU_OPTION_GFX_NIGHTLIGHTS`, XML:280-287) | auto (`DetermineTextureDefaults`) | **restart required** | XML:1903; PM.cpp:12724; SM.cpp:2275; SD.cpp:2387 |
| Shader Quality (`GFX_SHADERQ`) | PREF_GFX_SHADER_QUALITY | L | Normal, High (`MO_GFX_NORM/MO_CS_HIGH`) | auto | **restart required** | XML:1904; XML:242-249; SM.cpp:2275 |
| Shadow Quality (`GFX_SHADOWQ`) | PREF_GFX_SHADOW_QUALITY | L | Normal, High, Very High, Ultra; pref = `m_ShadowQuality - 1` | auto | device reset | XML:1905; PM.cpp:12141, 12726; SM.cpp:2258 |
| Reflection Quality (`GFX_REFELECTIONQ`) | PREF_GFX_REFLECTION_QUALITY | L | Normal, High, Very High, Ultra | auto | device reset | XML:1906; PM.cpp:12727; SM.cpp:2258 |
| Water Quality (`GFX_WATERQ`) | PREF_GFX_WATER_QUALITY | L | Normal, High, Very High | auto | device reset | XML:1907; PM.cpp:12728; SM.cpp:2258 |
| Soft Shadows (`GFX_SOFT_SHADOW`) | PREF_GFX_SHADOW_SOFTNESS | L | Sharp, Soft, Softer, Softest, AMD CHS, NVIDIA PCSS (`GFX_SHARP/SOFT/SOFTER/SOFTEST/AMD/NVIDIA`) | auto | last 2 only on DX11 + no stereo; clamp ≤ Softest without DX11 | XML:1908; PM.cpp:6652-6704, 12142 |
| Post FX (`GFX_POST_FX`) | PREF_GFX_POST_FX | L | Normal, High, Very High, Ultra | auto | device reset; gates Motion Blur + DOF | XML:1909; PM.cpp:6706-6749; SM.cpp:2258 |
| FXAA (`GFX_FXAA`) | PREF_GFX_FXAA | T | Off/On | auto (true at max) | — | XML:1910; PM.cpp:12730 |
| MSAA (`GFX_MSAA`) | PREF_GFX_MSAA | L | Off, x2, x4, x8 (`MO_OFF/GFX_X2/X4/X8`); index → {0,2,4,8} | 0 | needs DX10.1+; device reset | XML:1911; PM.cpp:6446-6493, 12741; SM.cpp:2258 |
| Anisotropic Filtering (`GFX_ANISOT`) | PREF_GFX_ANISOTROPIC_FILTERING | L | Off, x2, x4, x8, x16; index → 2^n | auto (16 at max) | — | XML:1912; XML:405-412; PM.cpp:12745 |
| Ambient Occlusion (`GFX_AMBIENTOCC`) | PREF_GFX_AMBIENT_OCCLUSION | L | Normal, High (`MO_GFX_NORM/CS_HIGH`; HDAO commented) | auto | device reset | XML:1913; XML:441-447; SM.cpp:2258 |
| Tessellation (`GFX_TESSELLATION`) | PREF_GFX_TESSELLATION | L | Off, Normal, High, Very High (`MO_OFF/GFX_NORM/CS_HIGH/GFX_VHIGH`) | auto | DX11 only | XML:1914; PM.cpp:6402-6444 |
| Restore Defaults (`MO_RDF`) | — | A | `RESTORE_DEFAULTS_GRAPHICS` | — | applies safe/default settings | XML:1915; PM.cpp:12063 |
| *PC-extra* Population Variety | PREF_GFX_POP_VARIETY | S | 0..10 (stored /10 → ped+vehicle variety multipliers) | `0.8*10` = 8 at max | row not in snapshot | PM.cpp:12136, 12721-12722; SD.cpp:2832 |
| *PC-extra* Particles Quality | PREF_GFX_PARTICLES_QUALITY | L | quality list | auto | **restart required** | PM.cpp:12138; SM.cpp:2275 |
| *PC-extra* Reflection MSAA | PREF_GFX_REFLECTION_MSAA | L | Off, x2, x4, x8 (same `HandleMSAA`) | auto (4 at max) | needs DX10.1+; device reset | PM.cpp:12144, 8473; SM.cpp:2258 |
| *PC-extra* TXAA | PREF_GFX_TXAA | T | Off/On (`MO_OFF/MO_ON`) | 0 | DX11 & MSAA x2/x4 only; forced 0 otherwise | PM.cpp:6545-6598, 12661 |
| *PC-extra* Grass Quality | PREF_GFX_GRASS_QUALITY | L | Normal, High, Very High, Ultra (`MO_GFX_NORM/CS_HIGH/GFX_VHIGH/GFX_ULTRA`) | auto | DX11 only; **restart required** | PM.cpp:6600-6650, 12139; SM.cpp:2275 |
| *PC-extra* Motion Blur Strength | PREF_GFX_MB_STRENGTH | S | 0..10 (stored /10) | 0 (max default 0) | enabled only when Post FX > Normal | PM.cpp:6751-6796, 12750 |
| *PC-extra* Depth of Field (GFX) | PREF_GFX_DOF | T | Off/On | TRUE at max | needs Post FX > High and DX11 | PM.cpp:6798-6847, 12153; XML:1864 (display PREF_DOF) |

### 2.7 Advanced Graphics — `MENU_UNIQUE_ID_SETTINGS_ADVANCED_GFX` (x64; screen XML not in snapshot — items from code)
| Display | Pref | Ctl | Values / range | Default | Gating / notes | Ref |
|---|---|---|---|---|---|---|
| Long Shadows | PREF_ADV_GFX_LONG_SHADOWS | T | Off/On | FALSE | — | PM.cpp:12224, 12761 |
| Ultra Shadows | PREF_ADV_GFX_ULTRA_SHADOWS | T | Off/On | FALSE | appears internal/legacy (no display key found); mapped to `m_UltraShadows_Enabled` | PM.cpp:12225, 12762 |
| High Detail Streaming While Flying | PREF_ADV_GFX_HD_FLIGHT | T | Off/On | FALSE | — | PM.cpp:12226, 12764 |
| Extended Distance Scaling | PREF_ADV_GFX_MAX_LOD | S | 0..10 (stored /10 → `m_MaxLodScale`; range 1.0..1.75 in `SettingsDefaults`) | `m_MaxLodScale*10` (0 at max) | — | PM.cpp:12227, 12753, 12765; SD.cpp:100-101 |
| Extended Shadows Distance | PREF_ADV_GFX_SHADOWS_DIST_MULT | S | 0..10; effective only when Shadow Quality ≥ High, else 0 | `Saturate(m_Shadow_Distance-1)*10` | handler references `SETTINGS_ADVANCED_GFX` | PM.cpp:6849-6890, 12231, 12754-12768 |
| Frame Scaling Mode | PREF_GFX_SCALING | L | 10 options: Off, 1/2, 2/3, 3/4, 5/6, 5/4, 3/2, 7/4, 2/1, 5/2 (`MO_OFF/GFX_*`) | 0 (Off) | handler references `SETTINGS_ADVANCED_GFX`; device reset | PM.cpp:6495-6543, 12230; SM.cpp:2258 |
| Restore Defaults | — | A | `RESTORE_DEFAULTS_ADVANCED_GFX` | — | — | CSM.cpp:765; PM.cpp:12202 |

### 2.8 Voice Chat — `MENU_UNIQUE_ID_SETTINGS_VOICE_CHAT` (`MO_VOUT`), XML:1924-1940 (x64, InMP)
| Display (label key) | Pref | Ctl | Values / range | Default | Gating / notes | Ref |
|---|---|---|---|---|---|---|
| Voice Chat Enable (`MO_ENABLE`) | PREF_VOICE_ENABLE | T | Off/On | 1 | master gate for rest | XML:1926; PM.cpp:11595 |
| Output Device (`MO_OUTP_DVC`) | PREF_VOICE_OUTPUT_DEVICE | L | dynamic device list (filled by code) | 0 | disabled if !Enable | XML:1927; PM.cpp:6973-7045 |
| Chat Output Volume (`MO_CHAT_OVOL`) | PREF_VOICE_OUTPUT_VOLUME | S | 0..10 | 10 | !Enable disables | XML:1928; PM.cpp:11597 |
| Voice Chat Talk Enabled (`MO_TLK_ENABLE`) | PREF_VOICE_TALK_ENABLED | T | Off/On | 1 | disabled if no capture devices or !Enable | XML:1929; PM.cpp:13975-13980 |
| Input Device (`MO_INPUT_DVC`) | PREF_VOICE_INPUT_DEVICE | L | dynamic device list | 0 | !Enable/!Talk disables | XML:1930; PM.cpp:6895-6970 |
| Voice Chat Mode (`MO_VCHAT_MODE`) | PREF_VOICE_CHAT_MODE | L | 2 (`MO_VC_TALK`, `MO_VC_PUSH`) | PTT | !Enable/!Talk disables | XML:1931; XML:503-508; PM.cpp:11600 |
| Mic Volume (`MO_MIC_VOL`) | PREF_VOICE_MIC_VOLUME | S | 0..10 | 10 | !Enable/!Talk disables | XML:1932; PM.cpp:11601 |
| Mic Sensitivity (`MO_MIC_SEN`) | PREF_VOICE_MIC_SENSITIVITY | S | 0..10 | 10 | !Enable/!Talk disables | XML:1933; PM.cpp:11602 |
| Voice Sound Volume (`MO_SOUND_VOL`) | PREF_VOICE_SOUND_VOLUME | S | 0..10 | 10 | !Enable/!Talk disables | XML:1934; PM.cpp:11603 |
| Voice Music Volume (`MO_MUSIC_VOL`) | PREF_VOICE_MUSIC_VOLUME | S | 0..10 | 10 (RestoreVoiceChatDefaults sets 2) | !Enable/!Talk disables | XML:1935; PM.cpp:11604, 11997 |
| Voice Feedback (`VOX_FEEDBACK`) | PREF_VOICE_FEEDBACK | L/S | voice-level bar (filled by code) | — | `InitiallyDisabled` | XML:1939; PM.cpp:7057-7085 |
| Restore Defaults (`MO_RDF`) | — | A | `RESTORE_DEFAULTS_VOICE_CHAT` | — | — | XML:1936; PM.cpp:11986 |

### 2.9 First Person / Camera (`MENU_UNIQUE_ID_SETTINGS_FIRST_PERSON`, `..._CAMERA` commented XML:1989-2004) — rows not in snapshot
| Display | Pref | Ctl | Range | Default | Notes | Ref |
|---|---|---|---|---|---|---|
| FP Auto Level | PREF_FPS_AUTO_LEVEL | T | Off/On | TRUE | — | PM.cpp:11496, 11917 |
| Hood Camera | PREF_HOOD_CAMERA | T | Off/On | FALSE | — | PM.cpp:11502, 11921 |
| FP Vehicle Auto Center | PREF_FPS_VEH_AUTO_CENTER | T | Off/On | TRUE | — | PM.cpp:11624, 11923 |
| FP Relative Vehicle Camera Driveby Aiming | PREF_FPS_RELATIVE_VEHICLE_CAMERA_DRIVEBY_AIMING | T | Off/On | TRUE | — | PM.cpp:11503, 11924 |
| FP Default Aim Type | PREF_FPS_DEFAULT_AIM_TYPE | L | default 0 | 0 | — | PM.cpp:11621, 11899 |
| Camera Zoom (MP) On Foot/Vehicle/Bike/Boat/Aircraft/Heli | PREF_MP_CAMERA_ZOOM_* | L | Near, Medium, Far, First Person (`MO_ZOOM_NEAR/MED/FAR/FIRST`; no-FP variant 3) | `CZ_THIRD_PERSON_MEDIUM` | screen XML commented out; prefs active | XML:1989-2004; XML:355-375; PM.cpp:11557-11562 |

### 2.10 Replay / Rockstar Editor — `MENU_UNIQUE_ID_SETTINGS_REPLAY` (rows not in snapshot)
| Display | Pref | Ctl | Values / range | Default | Notes | Ref |
|---|---|---|---|---|---|---|
| Replay Mode | PREF_REPLAY_MODE | L | `MENU_OPTION_REPLAY_MODE` | `CONTINUOUS` | — | PM.cpp:11627; PMData.psc:44 |
| Replay Memory Limit | PREF_REPLAY_MEM_LIMIT | L | 250MB..50GB (`eReplayMemoryLimit`, 11 levels, clamped to min/max free disk) | `REPLAY_MEM_25GB` | code-bound handler | PM.cpp:7463-7580, 11628; device_replay.h:30 |
| Auto Resume Recording | PREF_REPLAY_AUTO_RESUME_RECORDING | T | Off/On | OFF | — | PM.cpp:11629 |
| Auto Save Recording | PREF_REPLAY_AUTO_SAVE_RECORDING | T | Off/On | OFF | — | PM.cpp:11630 |
| Video Upload Privacy | PREF_VIDEO_UPLOAD_PRIVACY | L | `MENU_OPTION_VIDEO_UPLOAD_PRIVACY` | PUBLIC | — | PM.cpp:11631; PMData.psc:48 |
| Rockstar Editor Tooltip | PREF_ROCKSTAR_EDITOR_TOOLTIP | T | Off/On | TRUE | — | PM.cpp:11632 |
| Export Graphics Upgrade | PREF_ROCKSTAR_EDITOR_EXPORT_GRAPHICS_UPGRADE | T | Off/On | TRUE | PC | PM.cpp:11634 |
| Restore Defaults | — | A | `RESTORE_DEFAULTS_REPLAY` | — | — | PM.cpp:11969 |

### 2.11 Key Bindings — `MENU_UNIQUE_ID_KEYMAP` (x64; `KM.cpp`)
| Item | Control | Behaviour | Ref |
|---|---|---|---|
| Binding categories (data-driven `m_MappingList` names, e.g. On Foot / In Vehicle) | L (columns) | category list built from control metadata; entries show conflict/unmapped icon | KM.cpp:365-426; control.cpp:5685-5710 |
| One row per input action | B | up to 2 slots per action (primary/secondary; `SF_SECONDARY_INPUT_OFFSET=1000`); deleting resets to unbound; SC hotkey slot 0 not rebindable | KM.cpp:16, 560-590; KM.cpp:574 |
| Conflict / unmapped warning | banner + tab-change warning | lists conflicting actions; `CONFLICT_WARNING` / `UNMAPPED_WARNING`; hint line via `SET_DESCRIPTION` | KM.cpp:365-440 |
| Restore Defaults (`MAPPING_DEFAULTS`) | A + confirm | YES/NO warning then restore initial mappings | KM.cpp:338, 592-607; KM.cpp:597-607 |
| Autosave recovery prompt | confirm | `FE_WARNING_YES_NO_CANCEL`: accept autosaved mappings / reject / cancel | KM.cpp:313-325, 355-372 |
| Save on leave | automatic | saves user controls on LoseFocus only if touched; reloads mappings | KM.cpp:506-533 |

### 2.12 Notifications / Feed — `MENU_UNIQUE_ID_SETTINGS_FEED` (`PM_PANE_FEE`), XML:2487-2502
| Display (label key) | Pref | Ctl | Values | Default | Ref |
|---|---|---|---|---|---|
| Phone (`FEED_PHONE`) | PREF_FEED_PHONE | T | Off/On | TRUE | XML:2493; PM.cpp:11508 |
| Stats (`FEED_STATS`) | PREF_FEED_STATS | T | Off/On | TRUE | XML:2494; PM.cpp:11509 |
| Crew (`FEED_CREW`) | PREF_FEED_CREW | T | Off/On | TRUE | XML:2495; PM.cpp:11510 |
| Friends (`FEED_FRIENDS`) | PREF_FEED_FRIENDS | T | Off/On | TRUE | XML:2496; PM.cpp:11511 |
| Social (`FEED_SOCIAL`) | PREF_FEED_SOCIAL | T | Off/On | TRUE | XML:2497; PM.cpp:11512 |
| Store (`FEED_STORE`) | PREF_FEED_STORE | T | Off/On | TRUE | XML:2498; PM.cpp:11513 |
| Tooltip (`FEED_TOOLTIP`) | PREF_FEED_TOOLTIP | T | Off/On | TRUE | XML:2499; PM.cpp:11514 |
| Feed Delay (`FEED_DELAY`) | PREF_FEED_DELAY | L | 10: No delay, 1, 2, 3, 4, 5, 10, 15, 30 min, 1 hour (`FEED_NO_DELAY..FEED_DELAY_1HOUR`) | 2 (2 MIN) | XML:2500; XML:476-490; PM.cpp:11515 |

### 2.13 Save Game / Start-up — `MENU_UNIQUE_ID_SETTINGS_SAVEGAME` (`PM_PANE_SAV`), XML:2010-2016
| Display (label key) | Pref | Ctl | Values | Default | Notes | Ref |
|---|---|---|---|---|---|---|
| Start-up Flow (`MO_START_PATH`) | PREF_STARTUP_FLOW | L | Load SP, Load MP (`MO_LOAD_SP`, `MO_LOAD_MP`) | 0 (SP) | handler `HandleStartupFlow` | XML:2013; PM.cpp:7415-7460, 11505 |
| Autosave (`MO_AUTOSAV`) | PREF_AUTOSAVE | T | Off/On | TRUE | InSP only | XML:2014; PM.cpp:11435 |
| *PC-extra* Landing Page | PREF_LANDING_PAGE | T | Off/On (`MO_OFF/MO_ON`) | TRUE | handler `HandleSkipLandingPage`; row not in snapshot | PM.cpp:7373-7413, 11506 |

### 2.14 PS4 Sixaxis — `MENU_UNIQUE_ID_SETTINGS_SIXAXIS` (XML:2936-2948)
| Display (label key) | Pref | Ctl | Values | Default | Ref |
|---|---|---|---|---|---|
| Sixaxis Heli (`SIXAXIS_HELI`) | PREF_SIXAXIS_HELI | T | Off/On | 0 (zero-init) | XML:2941; PM.cpp:11425 |
| Sixaxis Bike (`SIXAXIS_BIKE`) | PREF_SIXAXIS_BIKE | T | Off/On | 0 | XML:2942 |
| Sixaxis Boat (`SIXAXIS_BOAT`) | PREF_SIXAXIS_BOAT | T | Off/On | 0 | XML:2943 |
| Sixaxis Reload (`SIXAXIS_LOAD`) | PREF_SIXAXIS_RELOAD | T | Off/On | 0 | XML:2944 |

### 2.15 Facebook — `MENU_UNIQUE_ID_SETTINGS_FACEBOOK` (`PM_PANE_FB`), XML:2020-2033
| Display (label key) | Pref | Ctl | Values | Default | Notes | Ref |
|---|---|---|---|---|---|---|
| Facebook Updates (`MO_FACEBOOK`) | PREF_FACEBOOK_UPDATES | T | Off/On | FALSE | row visible only FB_Ready; link rows gate on sign-up state | XML:2028; PM.cpp:11516 |

### 2.16 Calibration sub-screens
| Screen | Control | Range / stages | Default | Ref |
|---|---|---|---|---|
| Brightness Calibration (`CDisplayCalibration`) | full-screen brightness slider + preview | gamma 0..30 (PREF_GAMMA), arrows step 1 | 18 | PM.cpp:8217-8248; CSM.cpp:410-415, 820-823; DisplayCalibration.cpp |
| Gamepad Calibration (`CPCGamepadCalibration`) | wizard movie | stages: Loading → Select Device → Calibrate → Test & Confirm; completion flag consumed on enter | — | PCGamepadCalibration.h:30-45; CSM.cpp:431-436 |

**Rows counted in §2 tables: 172** across 16 groups (157 distinct `PREF_*` tokens; includes 10 restore-defaults rows, 29 `*PC-extra*`/inferred rows, 6 key-mapping aggregate rows and 2 calibration rows).

## 3. QoL / settings semantics worth borrowing
- **Per-tab reset-to-defaults row**: every settings tab ends with `MO_RDF` → `RESTORE_DEFAULTS_<TAB>` trigger → `CPauseMenu::RestoreDefaults(screen)` dispatches to a per-tab `Restore*Defaults()` and regenerates menu data (`XML:1975, 1841, 1867, 1889, 1915, 1936`; `PM.cpp:8522-8570`; `CSM.cpp:417-421`). Resets are scoped to the tab, not global.
- **Dirty/apply workflow for graphics**: edits only flip `GFX_Dirty`; an explicit Apply button (`INPUT_FRONTEND_X`) commits; the dirty hint shows only on Graphics/Advanced screens (`CSM.cpp:589-600, 683-760`); backing out with dirty changes prompts **Apply / Discard / Cancel** (`GFX_BACK_OUT_BODY`, `CSM.cpp:1140-1170`).
- **Apply confirmation patterns**: 15-second auto-revert countdown for display/resolution changes (`GFX_COUNTDOWN_TIME=15`, `CSM.cpp:1060-1115`); **restart-required** prompt (`GFX_RESTART_HEADER/BODY`, `FE_WARNING_YES_NO`, sets `sm_bWantsToRestartGame`, `CSM.cpp:1028-1055`); apply failure, write failure and **online (MP) apply warning** (`GFX_WARNING_MP`) each have their own warning screen (`CSM.cpp:1117-1232`).
- **Restart vs device-reset classification is data-driven by diffing settings structs**: restart = DX version, Shader, Texture, Particle, Grass quality, plus stereo/windowed (`SM.cpp:2275-2282, 2306-2309`); device reset = shadow/reflection/water quality, reflection MSAA, MSAA, TXAA, sampling mode, ultra shadows, Post FX, SSAO; video = refresh/aspect/windowed/output/adapter/vsync/resolution (`SM.cpp:2258-2273, 2291-2304`).
- **Human-readable proportional storage**: sliders stored 0..10 and divided by 10 into floats (density/variety/LOD/motion blur), MSAA index → {0,2,4,8}, anisotropy index → 2^n, gamma 0..30, mouse scale 0..200 with step 10, sensitivity/FOV 0..14, dialogue boost step 5 (`PM.cpp:8034-8070, 12720-12767`).
- **Dependent-option gating without hiding**: items stay visible but disabled — XML `Contexts` (`*ALL*,x64`, `*NONE*,InMP`) + `InitiallyDisabled` flag (rendered via `SET_DATA_SLOT(..., bActive, ...)`, `PM.cpp:8290-8345`), and runtime handlers force dependent values to 0 (TXAA without MSAA x2/x4; DOF without Post FX > High; MB without Post FX > Normal; shadow distance without Shadow Quality ≥ High; DX10 clears MSAA/tessellation/grass/soft-shadows/DOF) (`PM.cpp:6549, 6800-6835, 4210-4255, 12645-12685`).
- **Tick-box normalisation**: generic toggles all use `MENU_OPTION_DISPLAY_ON_OFF` → `[MO_OFF, MO_ON]` (`XML:171-180`), while semantically worded toggles get their own option type and word pair: `MO_ADB_OFF/ON`, `MO_RETICULE_OF/ON`, multiclass lists (VSync Off/On/Half, Radar Off/On/Blips) (`XML:182-268, 386-438`).
- **Label + description plumbing**: rows carry `cTextId`; value strings come from a `DisplayValues` table keyed by `eMenuOption` (`PM.cpp:8288-8350`; `XML:171-544`); free-text hints use `SET_DESCRIPTION` (keymap, `KM.cpp:439`) and a warning side-column (`ShowColumnWarning_EX`, `CSM.cpp:142-153, 811-814`); dev builds fall back to the raw label key.
- **Profile vs saved settings separation**: gameplay prefs live in profile (`pc_settings.bin` / platform profile; append-only numeric ids with reserved gaps; missing → 0) (`PS.h:50-53, 54-337`; `PS.cpp:1113-1124, 136-137`); graphics/video live in `settings.xml` keyed to the video-card description and auto-regenerated on hardware change (`SM.cpp:38-48, 1212-1320`); the menu layer syncs both (`UpdateMenuOptionsFromProfile`, `UpdateProfileFromMenuOptions`, `PM.cpp:12995+`).
- **Confirm prompts are reusable message objects**: `CWarningMessage::Data { heading, body, flags=FE_WARNING_YES_NO[_CANCEL], closeAfterPress, accept/decline/x callbacks }` (`CSM.cpp:363-370`, `KM.cpp:313-325, 592-607`, `CSM.cpp:619-628`).
- **Memory budget feedback**: video-memory bar shows used/available and colours green/yellow/red; Apply is blocked when usage ≥ available (`PM.cpp:12770-12855`; `sm_bCanApply`).
- **Hardware-derived defaults**: per-vendor (NVIDIA/AMD/Intel) default profiles selected by VRAM/bandwidth/CPU with a downgrade ladder, plus weak-CPU/AVX fallback (`SD.cpp:2387-2930`).

## 4. Mapping hints to skygfx_plus
Keys confirmed by grep of `src/skygfx.h` / `src/core/menu_settings.cpp` (INI key strings in the row registry). `—` = no close existing config key found; do not invent one.

| GTA V option | Closest `skygfx_plus` key | Note |
|---|---|---|
| Graphics/Video Override | — | |
| DirectX Version | — | skygfx is D3D9/SM3 only |
| Population Density | — | |
| Population Variety | — | |
| Distance Scaling | — | |
| Texture Quality | — | no quality tier key (`noiseDetail`, `detailMaps` are texturing, not quality) |
| Shader Quality | — | (`pipeline`, `gta5Mode` are pipeline/mode, not quality) |
| Shadow Quality | `shadowMode` (+ `shadowFilterQuality`) | [Shadows] surface, 0 Off / 1 Legacy / 2 Contract / 3 Map |
| Reflection Quality | `envMapSize` | env-map target resolution is the closest lever |
| Reflection MSAA | `reflectionMsaaLevel` | 0/2/4/8 supersample |
| Water Quality | `waterQuality` | Low/Medium/High/Ultra |
| Soft Shadows | `shadowFilterQuality` | Raw / PCF / Soft PCF |
| Post FX | `tonemapOperator`, `bloomEnable` | plus `bloomQuality`, `colorFilterEnable` |
| FXAA | `fxaaEnable` | |
| MSAA | — | (`smaaEnable` is SMAA, different AA path) |
| TXAA | — | |
| Anisotropic Filtering | — | |
| Ambient Occlusion | `ssaoEnable` | plus `ssaoRadius/Power/KernelSize/SampleCount/Blur*` |
| Tessellation | — | |
| Grass Quality | — | (`grassInstancing`, `grassFixPlacement`, `grassAddAmbient` are not quality tiers) |
| Particles Quality | `gpuParticlesEnable` | enable flag only, no quality tiers |
| Long Shadows | — | |
| Ultra Shadows | — | |
| High Detail Streaming While Flying | — | |
| Extended Distance Scaling | — | |
| Extended Shadows Distance | — | |
| Frame Scaling Mode | — | (`tonemap*`/`grain*` not render scaling) |
| VSync / Resolution / Refresh / Screen Type / Aspect / Monitor | — | window/device config not in skygfx config |
| Pause Game On Focus Loss | — | |
| Motion Blur Strength | `motionBlurStrength` (+ `motionBlurEnable`, `motionBlurRadial`) | |
| Depth of Field (either tab) | `dofEnable` (+ `dofFocusDistance/Range/BokehRadius/MaxBlur`) | |
| Brightness / Gamma | — | (`tonemapBlackLift`, `ivGamma` are tone, not display gamma) |
| Safe Zone / HUD / Radar / Reticle / GPS / Subtitles | — | |
| Language / Measurement | — | |
| SFX / Music / Dialogue Boost / Radio / Speaker layout / Voice chat | — | no audio keys in skygfx config |
| Targeting / Vibration / Invert Look / Sensitivities / Layouts | — | |
| Mouse input method / sensitivity / invert / acceleration / autocenter | — | |
| Key bindings | `keySwitch`, `keyReload` | only menu hotkeys exist; not a rebind system |
| First-person prefs | — | |
| Feed options | — | |
| Replay / Rockstar Editor | — | |
| Sixaxis / Controller light / HDR | — | |

## 5. Coverage caveats / what was read and what is uncertain
- **Missing survey:** `docs/plans/2026-10-29-p1-inventory.md` is absent; license handling follows the task prompt (reference only, never copy). No P1 code was pasted or copied.
- **PC update menu XML not in snapshot:** only the base `build/dev_ng/common/data/ui/pausemenu.XML` exists (contains console-era rows plus x64 contexts). Screens/rows marked `*PC-extra*` and §2.7/§2.9/§2.10 (Advanced Graphics, First Person, Replay) are reconstructed from `SetDefaultValues`, `Restore*Defaults`, `Handle*` functions and `PM.h`/`PMData.psc` enums; their exact on-screen order, labels and option lists could not be verified. `HandleScaling` and `HandleShadowDistMult` explicitly name `MENU_UNIQUE_ID_SETTINGS_ADVANCED_GFX`; the other four advanced items come from `RestoreAdvancedGraphicsDefaults`.
- **Localisation table not available:** English display names are reconstructed from label keys (and public GTA V PC UI names); the text table (`build/dev_ng/x64/data/lang/american.rpf`) is a binary RPF and was not unpacked. Where a display name is inferred I kept the exact key (e.g. `GFX_DENSITY`, `MO_FPS_TOGGLE`).
- **Prefs without an observed row:** `PREF_HDR`, `PREF_SKFX`, `PREF_SHOW_TEXT_CHAT`, `PREF_MEASUREMENT_SYSTEM`, `PREF_LANDING_PAGE`, `PREF_INTERACTIVE_MUSIC`, `PREF_AUDIO_MUTE_ON_FOCUS_LOSS`, `PREF_UR_AUTOSCAN`, `PREF_UR_PLAYMODE`, `PREF_CINEMATIC_SHOOTING` (commented out), `PREF_AIM_*`/`PREF_FPS_AIM_*` (deadzone/acceleration) exist in `PM.h` with defaults in `PM.cpp:11425+`, but their menu rows are absent from the snapshot XML (PC update or removed). Listed as `*PC-extra*` where likely visible.
- **Console-only rows** listed for completeness and flagged (`PREF_VOICE_SPEAKERS` PS3; `PREF_CTRL_SPEAKER*`, `PREF_PULSE_HEADSET`, `PREF_CONTROLLER_LIGHT_EFFECT`, Sixaxis, Facebook PS3-era).
- **Commented-out/dead:** `PREF_VID_STEREO_SEPARATION` (XML:1887 and code commented), `PREF_CINEMATIC_SHOOTING` (XML:1971), `MENU_UNIQUE_ID_SETTINGS_CAMERA` block (XML:1989-2004), `VID_ADAPTER` (XML:1881).
- **Profile persistence:** `pc_settings.bin` write path confirmed (`PS.cpp:533-560`); the full read/merge path (`Read`, `UpdateProfileSettings`, `TOTAL_NUM_PC_SETTINGS=205` filter) was only skimmed — the list of exactly which ids are persisted to PC profile was not enumerated.
- **Where settings were searched:** `game/frontend/` (`CSettingsMenu.*`, `ProfileSettings.*`, `PauseMenu.*`, `KeyMappingMenu.*`, `DisplayCalibration.*`, `PCGamepadCalibration.*`), `game/system/SettingsManager.*`, `SettingsDefaults.*`, `control.cpp` (mapping categories), `control/replay/File/device_replay.h` (replay limits), `build/dev_ng/common/data/ui/pausemenu.XML` + `controls.xml`, `rage/base/src/input/mouse.h`. Not searched: `rage/` grcore config beyond include check, `game/audio/` voice/radio internals, `update.rpf` (absent), localisation RPF contents, network/Social Club code.

---
Fix type: docs | Duration: 2026-12-25 17:43-17:52 UTC | Files: docs/reports/p1-gta5-settings-inventory.md
