# AssassinsCreedBrotherhoodiOS

**Assassin's Creed Brotherhood for Xbox 360, statically recompiled to native ARM64 for iOS with direct Metal rendering.**

ReXGlue translates the campaign executable. The app reads levels, movies and sound from the player's own disc image. This repository contains the build scripts, host code and patches. Keep the image, generated sources, compiled app, signing material and shader recordings private.

## Contents

[Status](#status) · [How it works](#how-it-works) · [What you need](#what-you-need) · [Build](#build) · [Install and run](#install-and-run) · [Controls](#controls-hud-and-settings) · [Performance](#performance) · [Technical notes](#technical-notes) · [Repository layout](#repository-layout) · [License](#license)

## Status

On the iPhone Duo, build 2 returned from Settings and reached the story recap.

On macOS the scripted controller created a Story Mode session, passed the opening prompts and entered Mass Exodus. The test activated Eagle Vision and climbed the vault wall. The same save reloaded in the vault with background shader compilation enabled. Later memories and a full playthrough are outside this test.

The campaign runs from the player's Xbox 360 disc image. Multiplayer and the Uplay browser use separate executables with the same image base as the campaign. Switching to them is unsupported.

## How it works

```mermaid
flowchart LR
  ISO[Disc image] --> V[Verify and stage]
  V --> X[default.xex]
  X --> R[ReXGlue] --> C[C++] --> A[ARM64 app]
  ISO --> A
  A --> M[XeniOS Metal renderer]
```

| Component | Role |
| --- | --- |
| CPU | ReXGlue 0.13.1 translates PowerPC functions ahead of time |
| GPU | The Metal driver translates Xbox 360 shaders and records pipelines |
| System | The patched runtime handles guest memory, files and input. RemoteIO plays sound on iOS |

## What you need

Use an Apple Silicon Mac with Xcode, the iPhoneOS SDK, CMake 3.25 or later, Ninja, Python 3, the ReXGlue 0.13.1 ARM64 SDK, MoltenVK and a Release Ninja build of XeniOS. The Metal driver requires iOS 26 or later. Use your own development signing identity and provisioning profile.

### Verified disc revision

| Title ID | Media ID | Version | Disc |
| --- | --- | --- | --- |
| 5553085D | 6D88AE4F | 0.0.0.2 | 1 of 1 |

[disc-manifest.json](disc-manifest.json) pins the executable hashes.

## Build

Run from the project root. Use a private working directory under `local/`.

### 1. Translate the game code

```sh
rexglue_sdk='/path/to/extracted/rexglue-sdk'
iso="/path/to/Assassin's Creed Brotherhood.iso"
python3 stage.py "$iso"
(cd local && "$rexglue_sdk/bin/rexglue" codegen acb_manifest.toml)
```

### 2. Build the iOS runtime

The released ReXGlue 0.13.1 libraries target macOS, so the runtime is built from source with the [runtime patches](runtime-patches) applied. Set `moltenvk_ios` to the full path of `static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a` in the MoltenVK package.

```sh
git clone --branch v0.13.1 --recurse-submodules \
  https://github.com/rexglue/rexglue-sdk.git local/rexglue-source
for patch in runtime-patches/*.patch; do
  git -C local/rexglue-source apply "$PWD/$patch" || exit 1
done
moltenvk_ios='/path/to/ios-arm64/libMoltenVK.a'
ios_sdk=$(xcrun --sdk iphoneos --show-sdk-path)
cmake -S local/rexglue-source -B local/rexglue-source/out/build/ios-arm64 -G Ninja \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
  -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_MACOSX_BUNDLE=OFF \
  -DCMAKE_BUILD_TYPE=Release -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_ENABLE_TRACY=OFF \
  -DIconv_IS_BUILT_IN=OFF -DIconv_LIBRARY="$ios_sdk/usr/lib/libiconv.tbd" \
  -DREXGLUE_IOS_MOLTENVK_LIBRARY="$moltenvk_ios"
cmake --build local/rexglue-source/out/build/ios-arm64 --parallel 8 --target \
  rexapp rexxam rexxbdm rexfilesystem rexapu rexhid rexui rexgpu-xenos-vulkan \
  rexapu-sdl3 rexhid-sdl3 rexui-sdl3
```

The app expects the finished `.dylib` files in `local/rexglue-source/out/ios-arm64`.

### 3. Build the Metal driver

Build XeniOS for iOS first. The driver applies the [renderer patches](metal-driver/patches) to local copies of the affected source files.

```sh
XENIOS_SOURCE='/path/to/XeniOS' \
XENIOS_BUILD='/path/to/XeniOS/ios-release-build' \
REXGLUE_SDK="$rexglue_sdk" \
  metal-driver/build-ios.sh
```

The result is `local/xenios-gpu/ios/librexgpu-xenos-metal.dylib`.

### 4. Build the app

```sh
cmake -S ios-app -B local/build-ios -G Ninja \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
  -DCMAKE_BUILD_TYPE=Release -DREXGLUE_RECOMP_OPTIMIZATION=O1 \
  -DREXGLUE_SDK="$rexglue_sdk" -DREXGLUE_IOS_SOURCE="$PWD/local/rexglue-source" \
  -DACB_METAL_DRIVER="$PWD/local/xenios-gpu/ios/librexgpu-xenos-metal.dylib"
cmake --build local/build-ios --parallel 8
```


Place your own recorded `5553085D.xsh` and `5553085D.metal.xpso` in `local/shader-store/` before configuring to bundle them. Without recordings the app builds each pipeline on first use. See [Shader compilation](#shader-compilation).

### Windowed macOS build for testing

Build XeniOS for macOS with Ninja and LTO disabled. Set `XENIOS_SOURCE` and `XENIOS_BUILD` to the source and Mac build directories, respectively.

```sh
REXGLUE_SDK="$rexglue_sdk" sh metal-driver/build-mac.sh
cmake -S local -B local/build-mac -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DREXGLUE_RECOMP_OPTIMIZATION=O1 \
  -Drexglue_DIR="$rexglue_sdk/lib/cmake/rexglue"
cmake --build local/build-mac --parallel 8
cp local/xenios-gpu/librexgpu-xenos-metal.dylib local/build-mac/
local/build-mac/acb --app.root="$PWD/local/mac-run" --title.game_root="$iso" \
  --gpu.driver=metal --apu.mute=true --ui.fullscreen=false --hid.shared_pads=true --kernel.headless=true
```

## Install and run

Sign the libraries in `local/build-ios/acb.app/Frameworks` first. Embed a development profile for `org.acbrecomp.ios` and sign the app with matching entitlements. Install the signed app on the provisioned device. Use Finder file sharing to put `Assassin's Creed Brotherhood.iso` in the app's Documents folder. Preserve the apostrophe and spaces.

## Controls, HUD and settings

Use a gamepad or the touch controls. Press Start, dismiss the Uplay notice with A if it appears, then choose Story Mode and select an empty session. The HUD shows frame rate, memory and thermal status.

In Settings, **Background shader compilation** takes effect after fully closing and reopening the game. It defaults to off. Turning it on can reduce pauses when new effects appear, but some draws still have to wait and effects can briefly look wrong. Both modes prebuild recorded pipelines at launch.

## Performance

On Duo build 3, a 4 minute 37 second session covering startup and play used strict visibility checks with background shader compilation off. At heat 2, the 300-frame windows with zero compilations averaged 29.9–30.0 FPS. The slowest window averaged 21.0 FPS with 91 compilations, 21% GPU use and a 2.085-second longest frame. The player reported flicker on arrival in town. The timing log does not identify individual scenes or the cause of the flicker.

The first 84 seconds of the Duo log include shader preparation, startup, the switch to Settings and the start of the story recap. The GPU became idle in the background and resumed in the same process after 10.03 seconds. The two full 300-frame samples immediately after the interrupted window measured 30.0 and 29.7 FPS at heat 2. GPU use was 2% and 17% respectively. The longest frames were 37 ms and 155 ms. These samples cover startup and the recap.

On the muted Mac at heat 1, four consecutive 300-frame samples during the opening button prompts measured 30.0 FPS over 40 seconds. This includes time waiting for input. During the first transition into the opening memory, a 300-frame window with 316 pipeline compilations averaged 20.4 FPS with a longest frame of 1.79 seconds.

The Mac renderer reached idle on all four pause requests. The first two full 300-frame windows after the 45-second pause ran at 30.0 FPS with 17% GPU use at heat 1, with a longest frame of 37 ms. This 20-second interval includes camera movement and time standing still.

## Technical notes

### Visibility in the vault

Build 3 sets [strict occlusion queries](renderer_options.h) on both platforms. With the iOS default of fast queries reproduced on the Mac, entire walls and floor sections disappeared in Mass Exodus. In 35 captures of the same stationary view per mode, the median number of pixels changing by more than 30 gray levels between successive 256 × 144 frames went from 9,651.5 to zero. Walking, Eagle Vision and climbing also rendered correctly in the Mac test. The Duo measurements above are from build 2.

For media `6D88AE4F`, version `0.0.0.2`, the [manifest](acb_manifest.toml) targets `default.xex` and maps register save and restore routines at `0x83654190` and `0x83653C30`.

[Thread startup](thread_start.cpp) skips early cross-thread debugger labels until the target enters the XAPI start routine. This prevents the creator and the newly started thread from changing the same name concurrently. [Audio event hooks](audio_events.cpp) synchronize the host event when the guest initializes or clears its event header directly.

### Shader compilation

Build 4 bundles 665 shaders and 3,052 pipelines. The Duo session added 184 shaders and 1,254 pipelines over build 3. Mac recordings supplied the remaining 4 shaders and 85 pipelines.

On a muted Mac at heat 1, the first load of a Mass Exodus checkpoint inside the chapel averaged 13.0 FPS in the slowest 300-frame window, with 95 compilations and a 4.122-second longest frame. After a restart with the recordings available, three consecutive 300-frame windows on the same checkpoint measured 29.8–30.0 FPS over 30 seconds. The longest frame took 66 ms. Both tests sampled 100 pictures during loading and entry into the chapel. These measurements cover the checkpoint reload.

The first Duo launch installed 475 shaders and 1,694 pipelines (2,077,904 bytes in total) in 15 ms and prebuilt them in 34.058 seconds. On the second Duo launch the cache check took 11 ms and prebuilding took 194 ms. The first recording pulled after the recap began added no unique entries.

Metal prebuilds the stored pipelines before the first draw. Use [the merge tool](tools/merge_shader_store.py) with this game's own recordings. Keep them private because they contain game code. A new area may still pause when it first appears.

### Runtime patches

| Patch | Purpose |
| --- | --- |
| [0001](runtime-patches/0001-darwin-vm-region.patch) | Memory region queries on Darwin |
| [0002](runtime-patches/0002-ios-runtime-build.patch) | Build the runtime libraries for iPhoneOS |
| [0003](runtime-patches/0003-ios-metal-presentation.patch) | Present through the UIKit window's Metal layer |
| [0004](runtime-patches/0004-ios-guest-memory.patch) | Guest memory backing on iOS |
| [0005](runtime-patches/0005-stream-large-disc-images.patch) | Read large disc images in chunks when a whole-file mapping fails |
| [0006](runtime-patches/0006-ios-gpu-timing.patch) | GPU timing for the HUD |
| [0007](runtime-patches/0007-sdl-display-pixel-density.patch) | Selectable output pixel density |
| [0008](runtime-patches/0008-integer-resolve-destinations.patch) | Correct integer-format render-target copies |
| [0009](runtime-patches/0009-readback-size-limit.patch) | `gpu.xenos.readback_resolve_max_kb` |
| [0010](runtime-patches/0010-idle-yield-sleep.patch) | Idle workers sleep instead of spinning |
| [0011](runtime-patches/0011-guest-memory-uploads-at-submission-start.patch) | `gpu.vulkan.upload_guest_memory_at_submission_start` |
| [0012](runtime-patches/0012-pause-gpu-while-inactive.patch) | Stop GPU work while the app is not active |
| [0013](runtime-patches/0013-resolve-to-texture.patch) | `gpu.xenos.resolve_to_texture` |
| [0014](runtime-patches/0014-no-placeholder-pipelines.patch) | No render-thread stalls for shader compilation |
| [0015](runtime-patches/0015-reset-gpu-ring-on-initialization.patch) | Reset both GPU ring positions when a ring is initialized again |
| [0016](runtime-patches/0016-memexport-readback-changed-words.patch) | Copy back only the words a shader export changed |
| [0017](runtime-patches/0017-stream-large-packages.patch) | Read large STFS packages in chunks when a whole-file mapping fails |

Patches 0007–0016 apply to the Vulkan fallback. On Metal, the app calls `RexMetalSetPaused` when it loses foreground access.

## Repository layout

| Path | Contents |
| --- | --- |
| `ios-app/`, `ios-cpu/` | UIKit host, controls, audio and CPU build |
| `mac-app/` | Windowed test host and scripted SDL gamepad |
| `metal-driver/` | Renderer adapter, patches and build scripts |
| `tools/`, `templates/` | Disc verification, shader merging and registration template |
| `local/` | Ignored private build files |

## License

The runtime patches and registration template retain the [ReXGlue license](third-party/ReXGlue-LICENSE). The driver headers mirror XeniOS and Xenia interfaces and retain their [license notice](third-party/XeniOS-LICENSE). The game and its assets belong to their respective owners.
