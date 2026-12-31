# Fenestra v1.0

**Nikon Zf C 3.01** · [安装与验证 / Installation](#nikon-zf-c-301-thin-port) · [Download ZIP](https://github.com/ZacharyHu0/Fenestra/releases/download/v1.0.0-zf-c301/Fenestra-v1.0-Zf-C3.01-SD.zip)

> **Fenestra v1.0 (`1.0.0`):** Card-boot camera firmware extension runtime with keyless [AnyZCam](https://github.com/AnyZcam) `.zplugin` installation, `FNB3+FPI1` PIE DDR byte-identical universal Core (`BOOT.BIN`, `467,304 B`, `869` dynamic exports, `<= 16 MiB` DDR ceiling) & thin pure-data camera Ports (`FxCorePort v4`, `<= 24 KiB`, `<= 25` Core IAT imports, `0` Core C functions, `"FXPORT-ABI-v4:"` semantic ABI decoupling), declarative 4-tier module lifecycle (`DORMANT` / `ONESHOT` / `ON_DEMAND` / `RESIDENT`) with tiered early-vs-deferred boot barrier (zero-early instant release), single-pass `INDEX.FXC` v2 catalog caching (`152 B` entries, GPR HW CRC-32), and reusable EL0 worker pooling, unified `SOLID + SNOR_USER + Live DDR` `FNOR` v1/v2 overlays, slot 0 (`"A:"`) exclusive multi-camera single-card support, UTF-16LE Safe Format card protection, latched `DataService` internal-NVM guard with Card-Backed Virtual NVM (`A/B` CRC-32), 7-row `About` menu, and decoupled 9/9 `USB Debug` (`op = 9/10/11/12`, `FXP1` `200 B` boot-perf telemetry, `16 × 16 MiB` binary loader, `256 KiB` PTP, `128 KiB` `FXL3` Linux bridge, Windows/Linux/macOS). **Qualification status: `physical_qualified: false`** — offline static, sanitizer, multi-ROM disassembly, Unicorn, and 4-core QEMU verification do not replace physical camera hardware testing.

> **Attribution & Noncommercial Notice:** Fenestra is authored by **R3tr0ooo and the Fenestra contributors** (`Copyright (c) 2026 R3tr0ooo and the Fenestra contributors`) under **[PolyForm Noncommercial 1.0.0](LICENSE)** with the **[Commercial Photography Permission](EXCEPTIONS.md)**. You **must** retain all copyright, author attribution, `Required Notice:`, `LICENSE`, `NOTICE`, `EXCEPTIONS.md`, and in-camera `About` attribution notices. **Removing or obscuring attribution, selling/reselling/renting/paywalling Fenestra or derivative builds/modules, or providing paid flashing, installation, activation, or update services to third parties is strictly prohibited.** See [Attribution, Prohibited Uses, and License](#attribution-prohibited-uses-and-license) below.

**Bricking risk is still there, but we found ways to unbrick your brick😋.**

Fenestra is a camera firmware extension runtime that loads independent `.wlm` modules and `.nor` read-only overlays from a memory card. The Fenestra menu manages activation, Virtual NVM status, modules, `Safe format`, `USB Debug`, and `About`. WonderLantern hosts module pages and settings. Adding or updating a module does not require rebuilding Core or Ports. A character-rain animation is included as `modules/demo/`.

This repository contains the universal Core, thin per-target Ports, standalone C/C++17 module SDK (`64` public headers + `10` standalone libraries), host debugging tools, keyless **[AnyZCam](https://github.com/AnyZcam)** `.zplugin` and card-bundle packaging tools, multi-scale verification suites, and documentation. Build tools extract required original instructions locally from an unencrypted stock `MAIN`/`EG` image or `128 MiB` `P0` SPI NOR dump without secret keys.

## USB Debug

USB Debugging is designed to provide authorized entities with full access to the camera body. `USB Debug` is decoupled from module activation with full 9/9 `FX_PTP_*` capability parity (`FX_PTP_CAPABILITIES = 511`) across all four supported EXPEED 7 camera models (six firmware profiles), and can be enabled independently even when `Enable` is `Off` or the camera is in `Safe mode`.

## Supported targets

Four camera models are supported (Nikon ZR, Z9, Z6III, and Zf); multiple supported firmware versions for the same model are counted separately, giving six firmware profiles below (ZR: 2, Z9: 2, Z6III: 1, Zf: 1).

| Profile | Camera / Firmware | Stock `MAIN`/`EG` bytes | `<TAG6>` | Thin Port (`P_<TAG6>.BIN`) | AnyZCam deliverables |
| --- | --- | ---: | --- | --- | --- |
| `zr-c110` | Nikon ZR C 1.10 | `88,157,349` | `606D61` | `21,328 B` (`22` imports, `52` routes) | `zr-fenestra-c110-loader.zplugin` + `BOOT.BIN` + `PORTS/P_606D61.BIN`, `zr-fenestra-c110.zplugin` |
| `zr-c200` | Nikon ZR C 2.00 | `89,067,221` | `3816AE` | `21,328 B` (`22` imports, `52` routes) | `zr-fenestra-c200-loader.zplugin` + `BOOT.BIN` + `PORTS/P_3816AE.BIN`, `zr-fenestra-c200.zplugin` |
| `z9-c532` | Nikon Z9 C 5.32 | `81,823,629` | `6380DE` | `21,308 B` (`22` imports, `52` routes) | `z9-fenestra-c532-loader.zplugin` + `BOOT.BIN` + `PORTS/P_6380DE.BIN`, `z9-fenestra-c532.zplugin` |
| `z9-c533` | Nikon Z9 C 5.33 | `81,823,629` | `21EE53` | `21,308 B` (`22` imports, `52` routes) | `z9-fenestra-c533-loader.zplugin` + `BOOT.BIN` + `PORTS/P_21EE53.BIN`, `z9-fenestra-c533.zplugin` |
| `z63-c201` | Nikon Z6III C 2.01 | `88,830,367` | `D78E4D` | `21,328 B` (`22` imports, `52` routes) | `z6iii-fenestra-c201-loader.zplugin` + `BOOT.BIN` + `PORTS/P_D78E4D.BIN`, `z6iii-fenestra-c201.zplugin` |
| `zf-c301` | Nikon Zf C 3.01 | `79,144,341` | `6891ED` | `21,284 B` (`22` imports, `52` routes) | `zf-fenestra-c301-loader.zplugin` + `BOOT.BIN` + `PORTS/P_6891ED.BIN`, `zf-fenestra-c301.zplugin` |

Other firmware versions require their own validated declarative profile under `targets/<target>.json`. Fenestra `Enable` (boot-time module activation) defaults to `Off`; existing card settings remain effective, `Settings` (`Virtual` / `Volatile` / `Clearing` / `Cleared` / `Normal` in card-boot mode) reports live Card-Backed Virtual NVM status alongside `Clear virtual NVM`, `About` (`0x7ffc -> 0x7002`) displays the 7-row version/port/license/credits view, and `USB Debug` can be toggled independently while modules are inactive or in `Safe mode`. See [AnyZCam installation and `.zplugin` deliverables](docs/anyzcam.md) for the Card-boot vs. Standalone Embedded feature comparison (`Safe format` and `DataService` NVM guard are Card-boot features).

## Nikon Zf C 3.01 thin port

The [Zf profile](targets/zf-c301.json) uses the shared Core and a 21,284-byte [thin port](src/platform/zf_c301/). **[Download zf-demo.wlm](modules/demo/zf-demo.wlm)** for this firmware. The optional character-rain demo is built from [the SDK example](modules/demo/sdk.c). Keep only one copy if you already have `demo-zf.wlm`. The two files are byte-identical.

### Zf C 3.01 安装与验证

**已安装本版加载器的用户**　2027-01-01 更新已在 Zf C 3.01 真机确认：在原有 64 KiB 对齐大块读的基础上，把 NVM 槽读写、`INDEX.FXC` 索引读写与写入路径也改为对齐缓冲 + cache 维护（对齐大块最多 64 KiB；非对齐、尾部、回退与加载器仍走 511 B 小读写）。请重新下载下方安装包，备份后只替换主 SD 卡中的 `FENESTRA/BOOT.BIN`（SHA-256：`88bc4d0c22aa0d26983875453a476ac44ab819241276b6f7b7c8dd510442c271`）。无需重刷机身或清除虚拟 NVM。若模块仍处于关闭状态，可直接在 Modules 中重新启用，保存后重启。

**[下载 Zf 安装包](https://github.com/ZacharyHu0/Fenestra/releases/download/v1.0.0-zf-c301/Fenestra-v1.0-Zf-C3.01-SD.zip)**，解压到电脑。压缩包顶层的 `zf-fenestra-c301-loader.zplugin` 用于安装机身加载器，`FENESTRA/` 文件夹用于日常插卡启动。无需编译，也无需下载 Source code。

**准备工作**　仅适用于已运行尼康官方 **Zf C 3.01** 的机身。先在相机设置菜单的“固件版本”中核对版本，备份 SD 卡并充满电池。刷写有损坏机身的风险，写入和校验期间请勿关机、断开 USB 或取出电池。若已安装本包的加载器，直接跳到第 3 步。若装有其他机身插件，请先核对安装记录，按原插件的说明恢复官方基线，切勿叠加安装。

#### 1. 进入服务模式

用 [ZFlashKit](https://github.com/AnyZcam/ZFlashKit) 选择 **Zf**，按向导通过读卡器把 ZFlashCore 写到全尺寸 SD 卡。已有适用于 Zf 的 ZFlashCore 服务卡可直接使用。在关机状态下，插入主 SD 卡和满电电池。按住 **i + 删除（垃圾桶）+ OK** 三键，拨至 ON。确认指示灯反复绿闪三次、停顿，再用 USB 数据线连接电脑。

#### 2. 安装机身加载器（任选一种方式）

- **ZFlashKit 图形界面（人工操作推荐方案）**　选择 **Install → Choose File…**，打开解压目录中的 `zf-fenestra-c301-loader.zplugin`。核对机型、固件和检查结果，点击 **Start Install**，等待 **Plugin Installed**，这个过程相当迅速，1s左右即可完成。此后可随时进入服务模式后通过ZFlashKit的“卸载”按钮回到原厂固件状态。
- **[ZFlashCli](https://github.com/AnyZcam/ZFlashCli) 命令行（Agent全自动流程推荐方案）**　先退出 ZFlashKit，避免占用同一串口。以下是 Windows PowerShell 示例。在解压目录打开终端，确保 `ZFlashCli.exe` 位于当前目录或把命令改为实际程序路径。把 `COM3` 换成相机的端口。**逐条执行**，首次 `history` 须显示 `state=empty`，`check` 成功后方可运行 `install`。任一步失败请停止。

```powershell
.\ZFlashCli.exe --tty COM3 history
.\ZFlashCli.exe --tty COM3 check --upload --in .\zf-fenestra-c301-loader.zplugin
.\ZFlashCli.exe --tty COM3 install zf-fenestra-c301-loader.zplugin
.\ZFlashCli.exe --tty COM3 history
```

命令行安装成功后，最后一次 `history` 应显示 `phase=ACTIVE` 和 `pending_tag=none`。[ZFlashCli 操作手册](https://github.com/AnyZcam/ZFlashCli/blob/main/docs/GUIDE-PRODUCTION.md)说明了如何检查记录和回退。首次冷启动修复位于机身加载器中，只替换 `BOOT.BIN` 无法升级旧加载器。

#### 3. 复制文件并正常开机

若刚完成刷写，等工具确认安装和校验成功再断开 USB。拨至 OFF，取出电池和 SD 卡。将解压出的 **整个 `FENESTRA` 文件夹**复制到主 SD 卡根目录。已有同名文件夹时请合并，保留原有配置和虚拟 NVM。无需手动把 `.zplugin` 放进该文件夹。确认卡上路径如下。

```text
FENESTRA/
├── BOOT.BIN
├── PORTS/
│   └── P_6891ED.BIN
└── zf-demo.wlm
```

安全弹出卡，插入 Zf 的**全尺寸 SD 卡槽**（主卡，非 microSD），再装入电池。直接拨至 ON正常开机，**不要按服务模式组合键**。

**运行时文件（自动生成，请勿手动删除）**　`INDEX.FXC`（模块索引缓存，存在已启用 `.wlm` 且缓存缺失时自动生成/更新）、`S_6891ED.0` / `S_6891ED.1`（`Enable` 等启动设置的双槽日志，切换 `Enable` 或 `Reset settings` 时自动交替写入；缺失时默认 `Enable: Off`）、`NVM/6891ED/B_<XX>.0` / `B_<XX>.1`（虚拟 NVM 双槽数据，首个启用模块触发 Virtual NVM 时创建目录、写 NVM 块并 flush 时生成）、`B_6891ED.FLG`（启动中标志，`Enable` 激活时创建、正常关机删除；异常残留会进入 Safe Mode，请在菜单里重新确认 `Enable` 而不是手删）。这些文件由系统自动生成和维护，正常使用中不要手动删除或修改；需要清理请使用相机菜单（`Clear virtual NVM` / `Reset settings`）或正常关机完成。

#### 4. 分别验证框架和演示模块

- **框架**　按 MENU 打开扳手图标的设置菜单（Setup Menu）。同时看到 **Fenestra** 和 **WonderLantern** 两个菜单项，就说明框架已加载。若入口不全，请先检查主卡路径是否多套了一层文件夹，并核对机身加载器版本。
- **模块**　打开 **Fenestra → Enable**，设为开启（可能显示 `Next On`），在 **Fenestra → Modules** 中启用 `zf-demo`。等待保存完成后正常关机再开机。进入 **设置菜单 → WonderLantern → demo**，看到绿色字符雨动画就说明模块加载和显示正常。若只有菜单没有动画，请确认 `zf-demo.wlm` 与 `BOOT.BIN` 同级，并已启用模块、重启相机。旧名 `demo-zf.wlm` 与本包演示相同，只需保留一份。

### Zf quick start in English

**Updating an existing installation** · The 2027-01-01 update was verified on a Zf C 3.01: NVM-slot, `INDEX.FXC` and write I/O now also use the aligned pool with cache maintenance (aligned chunks up to 64 KiB; unaligned, tail, fallback and the loader stay on the 511-byte small path) on top of the existing 64 KiB aligned reads. Download the ZIP again, back up the original `FENESTRA/BOOT.BIN` and replace just that file (`BOOT.BIN` SHA-256: `88bc4d0c22aa0d26983875453a476ac44ab819241276b6f7b7c8dd510442c271`). Keep the loader and virtual NVM intact. Re-enable the module in the menu if needed, wait for saving to finish and restart.

1. [Download and extract the Zf release ZIP](https://github.com/ZacharyHu0/Fenestra/releases/download/v1.0.0-zf-c301/Fenestra-v1.0-Zf-C3.01-SD.zip). Start with stock Nikon Zf **C 3.01**, a backed-up full-size SD card and a fully charged battery. If this exact loader is already installed, skip to step 4. Never install over another patch. Interrupting a firmware write can damage the camera.
2. Use [ZFlashKit](https://github.com/AnyZcam/ZFlashKit) to prepare a Zf service SD card with ZFlashCore. Insert it and the battery with the camera off. Hold **i + Delete + OK** while switching on. Look for repeating groups of three green flashes, then connect USB.
3. In ZFlashKit, select **Install → Choose File…**, select `zf-fenestra-c301-loader.zplugin` from the ZIP's top level, verify the camera and firmware, and choose **Start Install**. Wait for **Plugin Installed**. Alternatively, close ZFlashKit and use the [ZFlashCli](https://github.com/AnyZcam/ZFlashCli) commands above from the extracted directory. Substitute your port for `COM3`. Run one line at a time. Require an empty history and a successful check before installing, then confirm `phase=ACTIVE` and `pending_tag=none`. Keep USB and power connected until verification finishes.
4. Disconnect USB after installation, switch off and remove the battery. Merge **`FENESTRA/`** into the **root of the full-size SD card**, preserving settings and virtual NVM. Reinsert the card, then the battery. Switch on normally without holding any buttons.
5. Under **MENU → Setup Menu** (wrench), look for both **Fenestra** and **WonderLantern**. To test module loading, turn on **Fenestra → Enable**, enable `zf-demo` under **Modules**, wait for saving to finish and restart. Open **WonderLantern → demo** and look for green character rain.

**Runtime-generated files (automatic; do not delete by hand)** · `INDEX.FXC` (module catalog cache), `S_6891ED.0/.1` (dual-slot startup-settings journal), `NVM/6891ED/B_<XX>.0/.1` (Card-Backed Virtual NVM slots), and `B_6891ED.FLG` (boot-in-progress flag) are created and maintained automatically by Core. Do not delete or edit them manually; use the camera menu (`Enable`, `Clear virtual NVM`, `Reset settings`) or a clean shutdown instead. A leftover `B_6891ED.FLG` after an abnormal shutdown puts the next boot into Safe Mode until `Enable` is confirmed in the menu.

### Build the Zf card-boot version from source (optional)

Supply your own stock Zf C 3.01 EG image. Build the loader and card files together so both use the Zf's 511-byte read limit. The build checks the firmware identity.

```sh
python fenestra.py dist --firmware zf-c301=inputs/EGZF301.BIN --no-embedded --output build/zf-c301
```

Use the loader in `build/zf-c301/plugins/` and the folder `build/zf-c301/card/FENESTRA/` in the steps above. The cold-start fix is in the camera loader. Replacing only `BOOT.BIN` leaves an older loader in place.

To rebuild the demo without firmware inputs, run the following command. The output is `build/zf-demo/zf-demo.wlm`.

```sh
python fenestra.py module modules/demo/sdk.c --target zf-c301 --id zf-demo --lifecycle-tier resident --output-dir build/zf-demo
```

**Hardware check.** On one Zf C 3.01 with SD and microSD installed, both menu entries appeared on the first start after battery reinsertion. The camera also restarted after 10 seconds at OFF. The loader recognizes initial card detection while retaining the hot-insertion and mount-error checks. The Zf port keeps the original Setup page and retained code pages intact and stops polling the drive after shutdown. A separate T1 check confirmed that the demo can be switched off and back on. Other features still require hardware testing.

## Getting started

Fenestra installs via **[AnyZCam](https://github.com/AnyZcam)** ([ZFlashKit](https://github.com/AnyZcam/ZFlashKit) GUI or [ZFlashCli](https://github.com/AnyZcam/ZFlashCli) CLI), which flashes verified SAPLUGIN `.zplugin` diffs directly to the application NOR partition (`PATCH_EG`) and maintains an automatic NAND rollback journal (`Revert`).

1. Install the matching `*-loader.zplugin` (`zr-fenestra-c110-loader.zplugin`, `zr-fenestra-c200-loader.zplugin`, `z9-fenestra-c532-loader.zplugin`, `z9-fenestra-c533-loader.zplugin`, `z6iii-fenestra-c201-loader.zplugin`, or `zf-fenestra-c301-loader.zplugin`) onto the camera with **ZFlashKit** or **ZFlashCli** (or install the standalone embedded `*-fenestra-*.zplugin`).
2. Copy the `FENESTRA/` folder (single shared `BOOT.BIN`, per-firmware thin `PORTS/P_<TAG6>.BIN`, and any `.wlm` / `.nor` modules) to the root of your **slot 0 (`"A:"`, primary slot)** memory card (exFAT or FAT32). One shared memory card supports ZR C 1.10/C 2.00, Z9 C 5.32/C 5.33, Z6III C 2.01, and Zf C 3.01 simultaneously; Fenestra boots exclusively from slot 0 (`"A:"`) without scanning slot 1 (`"B:"`), while ordinary dual-card shooting and explicit `"B:"` I/O remain unaffected.

To build the complete AnyZCam deliverable bundle locally from unencrypted stock `MAIN`/`EG` images or `128 MiB` `P0` NOR dumps (for example from `ZFlashCli dump P0`) with **zero keys**:

```sh
python fenestra.py dist \
  --firmware zr-c110=inputs/zr-c110-main.bin \
  --firmware zr-c200=inputs/zr-c200-main.bin \
  --firmware z9-c532=inputs/z9-c532-main.bin \
  --firmware z9-c533=inputs/z9-c533-main.bin \
  --firmware z63-c201=inputs/z63-c201-main.bin \
  --firmware zf-c301=inputs/EGZF301.BIN \
  --output build/dist
```

Developing standalone `.wlm` modules requires neither original firmware nor keys: export the standalone C/C++17 SDK (`64` headers + `10` standalone libraries + `build_module.py`) with `python fenestra.py export-sdk --output build/sdk`, or build directly in-tree with `python fenestra.py module ...` (which dispatches directly to `host/build_sdk_module.py`, including `--portable`, `--native`, `--lifecycle-tier {resident,oneshot,on-demand,dormant}`, and `--trigger-mask`).

### CLI subcommands (`python fenestra.py <command>`)

`fenestra.py` provides **17** subcommands: `build`, `card-loader`, `card-payload`, `card-core`, `card-port`, `export-sdk`, `dist`, `module` (forwards to `host/build_sdk_module.py`), `zplugin`, `zplugin-inspect`, `range-substitution`, `nor-diff`, `nor-inspect`, `nor-module`, `locate-profile`, `manifest`, and `verify`. See [Getting started](docs/getting-started.md), [Module development](docs/module-development.md), and [AnyZCam deliverables](docs/anyzcam.md) for complete usage and all flags.

## Porting quick start

A platform port targets an exact camera model and firmware build. Start with [Architecture and resource lifetimes](docs/architecture.md) and [Engineering lessons and permanent invariants](docs/engineering-lessons.md), then follow the [Platform porting guide](docs/porting.md). Existing profiles illustrate the integration structure; addresses and calling conventions must be established independently for each new target.

1. **Prepare the inputs and toolchain.** Follow [Getting started](docs/getting-started.md) to install Python 3.11+, LLVM (`clang` / `ld.lld` / `llvm-objcopy`), and host dependencies. Obtain the target's unencrypted stock `MAIN`/`EG` image (or `128 MiB` `P0` SPI NOR dump via AnyZCam) and record its SHA-256 identity. Keep firmware dumps local.
2. **Author a declarative target profile (`targets/<target>.json`).** Run `python fenestra.py locate-profile --firmware inputs/new-main.bin` to bootstrap candidate offsets, then create `targets/<target>.json` following the schema loaded by [host/profile_registry.py](host/profile_registry.py) (`host/platform_profiles.py` is a thin compatibility façade). Record the model, firmware identity, image layout, module identity, `port` constants, `about` metadata, `zplugin` metadata, Safe Format / `DataService` NVM Guard / NOR specs, and native binding contracts. Validate all descriptors with `tests/test_profile_registry.py` and `host/verify_target_rom_contracts.py`.
3. **Implement a compliant `FxCorePort v4` thin Port.** Place only pure-data profile tables (`display_profile.c`, `hal_profile.c`, `ui_dispatch_profile.c`, `rtos.c`) and minimal AArch64 displaced hook trampolines (`startup_trampoline.S`, `ptp_trampoline.S`, `rtos_printf.S`) under `src/platform/<target>/`. All shared runtime logic stays in `BOOT.BIN` (`PORT_COMMON_SOURCES == ()`); verify the binary ELF ratchets (`<= 24 KiB`, `<= 25` Core IAT imports, `0` Core C functions) with `host/verify_architecture_boundaries.py --ratchet-check --core-elf ... --port-pair ...`. Report unsupported capabilities as unavailable rather than returning placeholder success, and never add camera-specific capture or trace hooks to Core or Ports.
4. **Build and replay-verify deliverables.** Build the Frozen Card Loader (`<= 8,192 B`, `data_bss = 0`, `simd_fp = 0`), shared `BOOT.BIN`, thin `P_<TAG6>.BIN`, and AnyZCam `.zplugin` bundle via `fenestra.py dist`, verify loader ceilings with `host/verify_frozen_loader.py`, and replay-verify emitted `.zplugin` files with `fenestra.py zplugin-inspect`.
5. **Bring up and validate in stages.** Verify static/ROM contracts, sanitizer/concurrency suites, Unicorn binary lifecycle/chaos, and QEMU full-system tests before hardware bring-up; separate offline verification from physical-device results (`physical_qualified: false` until verified on target hardware). Follow [Testing and compatibility](docs/validation.md) and [Debugging](docs/debugging.md).
6. **Validate modules and prepare clean-room distribution.** Build `examples/hello/` and `modules/demo/` for the new target, verify `verify_source.py --distribution`, and follow [Contributing and releases](docs/publication.md).

For a module targeting an already supported profile, begin with [Module development](docs/module-development.md) and [API reference](docs/api-reference.md). Pure EL0 SDK modules can be built once with `--portable` to run across all supported camera models and firmware versions.

## Documentation

- [AnyZCam installation and `.zplugin` deliverables](docs/anyzcam.md)
- [Installation, builds, and troubleshooting](docs/getting-started.md)
- [Architecture and resource lifetimes](docs/architecture.md)
- [Engineering lessons and permanent invariants](docs/engineering-lessons.md)
- [Intentional design decisions and non-goals](docs/design-decisions.md)
- [Card boot loader, Core, and Port ABI](docs/card-payload.md)
- [SDK, Core, and ABI compatibility policy](docs/compatibility.md)
- [Module development tutorial](docs/module-development.md)
- [`.wlm` file format](docs/module-format.md)
- [Generic module services, providers, streams, and audio](docs/module-services.md)
- [Native resident EL1 extensions (`v4`)](docs/native-extensions.md)
- [File, range, and `.nor` resource substitution](docs/file-substitution.md)
- [NOR Port integration and 8-route architecture](docs/nor-porting.md)
- [SDK and named binding reference](docs/api-reference.md)
- [Platform porting guide](docs/porting.md)
- [USB/PTP, RTOS/Linux, and remote debugging](docs/debugging.md)
- [Testing and compatibility](docs/validation.md)
- [Contributing and releases](docs/publication.md)

## Attribution, Prohibited Uses, and License

Fenestra is created and maintained by **R3tr0ooo and the Fenestra contributors** and is licensed under **[PolyForm Noncommercial License 1.0.0](LICENSE)** (`PolyForm-Noncommercial-1.0.0`), together with the separate **[Commercial Photography Permission](EXCEPTIONS.md)** and **[NOTICE](NOTICE)**.

### Mandatory Attribution (Must Be Retained)

Any copy, redistribution, repackaged memory-card bundle, modified build, or derivative work based on Fenestra **must** preserve all original authorship, copyright, and license notices intact:

- Keep the unmodified [LICENSE](LICENSE) (or, where permitted by PolyForm without `EXCEPTIONS.md`, the verbatim PolyForm license URL), [EXCEPTIONS.md](EXCEPTIONS.md) (mandatory whenever redistributing with the commercial photography permission), and [NOTICE](NOTICE) files with every copy or distribution.
- Retain the mandatory `Required Notice:` line required by the PolyForm `Notices` clause:
  > `Required Notice: Fenestra (Copyright (c) 2026 R3tr0ooo and the Fenestra contributors). Not affiliated with or endorsed by Nikon or RED.`
- Preserve source-file attribution/copyright notices and the in-camera `About` (`0x7002`) contributors, copyright, license, and credits attribution.

### Strictly Prohibited Uses

The following activities are **not authorized** under [LICENSE](LICENSE) or [EXCEPTIONS.md](EXCEPTIONS.md):

- **Removing, stripping, replacing, or hiding attribution:** You may not delete, obscure, or tamper with contributor credits (`R3tr0ooo` and Fenestra contributors), copyright headers, `Required Notice:`, `NOTICE`, `LICENSE`, `EXCEPTIONS.md`, or the in-camera `About` attribution.
- **Commercial resale or distribution of the software:** You may not sell, resell, rent, lease, charge for access to, paywall, bundle for sale (including pre-loaded memory cards or paid download packs), or commercially distribute Fenestra, modified builds, or derivative `.wlm` modules incorporating Fenestra code.
- **Paid flashing, installation, or servicing:** You may not charge third parties for installing, flashing, activating, unlocking, configuring, or updating Fenestra on cameras.
- **Incompatible relicensing:** Derivative `.wlm` modules, patches, and adaptations that incorporate Fenestra project code remain governed by [PolyForm Noncommercial 1.0.0](LICENSE) and [EXCEPTIONS.md](EXCEPTIONS.md) with respect to that project code and may not be relicensed under commercial or incompatible terms.

Under the `Violations` clause of [PolyForm Noncommercial 1.0.0](LICENSE), violating these terms ends your licenses unless you stop all violations and take practical steps to correct past violations within 32 days of first written notice.

### Permitted Uses

- **Noncommercial use:** Personal, hobby, research, educational, and other noncommercial use, modification, and redistribution are permitted under [PolyForm Noncommercial 1.0.0](LICENSE) when all required notices are kept intact.
- **Commercial photography and filmmaking (`EXCEPTIONS.md`):** Installing, running, internally reproducing, and modifying Fenestra to operate cameras you own or operate and produce photographs, video, or audio (including paid assignments, employment, commercial filmmaking, and internal business production) is explicitly permitted. Output photographs, video, and audio created with the camera are not covered by Fenestra's license and require no Fenestra attribution.
- **Independent third-party modules & dependencies:** Independently authored `.wlm` modules that do **not** incorporate Fenestra project code remain under their authors' own rights. Separately licensed dependencies retain their own terms. No rights to Nikon or RED firmware, trademarks, or third-party materials are granted.
