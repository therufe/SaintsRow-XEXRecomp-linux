# Saints Row - XEX Recomp

An unofficial native PC port of the Xbox 360 version of Saints Row, with extended graphics options and other enhancements.

This port was created using the [Xbox 360 XEX Recomp](https://github.com/TGP482/Xbox360XEX-Recomp) tool.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game to install or build.

## Installation

- Put your game files, optional Title Update and DLC packages in the `assets` folder. This can be an ISO, or the extracted data files. DLC packages are installed when the game starts.
- Run `SaintsRow.exe`. The first start compiles the game's code for your PC, this only happens once.
- Recomp settings can be adjusted in the in-game options menu while the game is running, or through the Settings overlay, which is opened with F10 by default.
<img width="1920" height="1080" alt="{988AF24A-D7BA-4AD8-B0FC-51F71DAC170E}" src="https://github.com/user-attachments/assets/46256f12-25a6-4801-929a-a5bd617e430f" />

- The USA demo is supported too: put the demo disc's files inside the `demo` folder. 
- Put your own songs in the `music` folder to play them from the in game MP3 player. Each folder inside it is a playlist.
- Put mods in the `mods` folder, each in its own folder. Loose files such as `.xtbl`, `.peg` or `.lua` are supported too, so they don't need to be packed into VPPs.

## Features

### Display
- **Monitor** - Picks the monitor the game shows on, for Fullscreen and Borderless (and where Windowed opens). Lists every connected monitor by its Windows number and desktop resolution.
- **Display Mode** - Switch between Fullscreen, Borderless and Windowed.
- **Resolution** - Lists every mode your monitor reports and defaults to your desktop resolution, replacing the original 1280x720 resolution.
- **Render Resolution** - Renders the game at 20% to 200% of the output resolution, allowing supersampling or downscaling independent of the window size.
- **Field of View** - Sets the horizontal field of view during gameplay from 45 to 140 degrees. 
- **V-Sync** - Reduces screen tearing.
- **HDR Output** - Enables HDR10 output on displays with Windows HDR turned on, detected automatically. Highlights extend up to the display's peak brightness.
- **Max Frame Rate** - Caps the frame rate to your monitor's refresh rate or a custom value, or removes the cap entirely, replacing the Xbox 360's 30 FPS limiter.
- **FPS Counter** - Displays the frame rate on screen.
- **Colour Blind Mode** - Adjusts the colours for Protanopia, Deuteranopia or Tritanopia.

### Graphics
- **Renderer** - Choose between DirectX 12, DirectX 11 and Vulkan, which can be switched while the game is running.
- **Ambient Occlusion** - Adds screen space ambient occlusion, creating soft contact shadows where surfaces meet. Choose between SSAO, GTAO and hardware ray traced RTAO.
- **Volumetric Clouds** - Adds volumetric clouds to the sky, lit by the sun by day and the moon by night.
- **Anti Aliasing** - Enables 2x, 4x or 8x MSAA to smooth jagged edges while preserving a sharp image, TAA or AMD FSR 3.
- **Frame Generation** - Generates one, two or three frames between each two rendered ones (2X, 3X or 4X) with AMD FSR Frame Generation.
- **Subpixel Morphological Antialiasing (SMAA)** - Enables SMAA to smooth jagged edges across the whole frame with a softer image. SMAA also smooths alpha-tested edges such as fences and foliage, and can be combined with MSAA.
- **Anisotropic Filtering** - Forces the selected anisotropic filtering level on all textures.
- **Shadow Resolution** - Sets the sun shadow resolution from 960x960 (default) up to 8192x8192 or turns all shadows off.
- **Item Glow** - Enables or disables the glow on dropped cash and weapons.
- **Depth of Field** - Enables or disables the depth of field effect in cutscenes.
- **Motion Blur** - Enables or disables Saints Row 2 motion blur, which grows stronger when sprinting, falling and driving.
- **HDR Rendering** - Enables or disables Saints Row 2 HDR rendering, which adds a soft glow and a warm colour grade.
- **Shader Compilation** - Compiles the shaders and pipelines on the loading screens so gameplay never stutters, or asynchronously in the background.

### Draw Distance
- **Objects** - Increases how far buildings, lamp posts, street signs, fences and other objects are drawn up to 8x.
- **Level of Detail** - Increases how far models keep their full detail up to 8x.
- **Shadows** - Increases how far shadows are drawn up to 8x.
- **World Culling** - Choose between Chunks, the game's own loading where the area you leave turns low detail or Streaming which keeps the nearest areas loaded and lowers their detail by distance.

### General
- **Skip Intros** - Skips the intro movies.
- **Tutorials** - Enables or disables the tutorial messages that pop up throughout the game.
- **Minimap Size** - Choose between Large (default), Medium, Small and Very Small.
- **Sprint Camera Shake** - Enables or disables camera shake while sprinting.
- **Pause On Focus Loss** - Pauses the game and its sound while the window is in the background or minimized.
- **Language** - Choose between Automatic, which follows the Windows display language, English, French, German, Italian and Spanish.
- **Audio Output** - Choose between Automatic, which follows the speakers set up in Windows, Mono, 2.0 Stereo and 5.1 Surround.

### Textures
- **Texture Replacement** - Replaces the game's textures with the `.dds` or `.png` images in the `textures\replacement` folder beside the exe.
- **Texture Dumping** - Saves every texture the game uses into the `textures\dumps` folder beside the exe as you play.
- **Dump Format** - Choose between PNG or DDS, which keeps the original compression and mipmaps.

### Input
- **Mouse and Keyboard** - Full keyboard and mouse support with raw input, adjustable horizontal and vertical sensitivity, inverted look and rebindable controls.
- **Controller** - Controller with SDL3 support, buttons can be rebound from the Controller page. Defaults match Scheme A.
- **Aim Assist** - Enables or disables controller aim assist.
- **Vibration Strength** - Scales the controller's vibration from 10% to 200%.
- **Custom Controls** - Adds a Custom layout after Scheme C in the game's controller options.
- **Gyro Aiming** - Adds gyro aiming for controllers with motion sensors, such as the DualSense, DualShock 4 and Switch Pro Controller. Works together with the right stick.

### Miscellaneous
- **Custom Menu Cursor** - Place a `cursor.png` (or `cursor.dds`) beside the exe to replace the Windows arrow in the game's menus.
- **Boot Splash** - Place a `splash.png` (or `.bmp`) beside the exe to display a splash screen at launch.

## Playing Online
System Link can be played online by connecting directly to the host's IP address. No third-party programs are needed.
- Press F10 by default to open the Settings overlay.
- Enter the host's IP address in **System Link Join IP**.
- From the System Link menu, select Find Game and join the host's session from the list.

### Hosting a Game Session
As the host, you must port forward the following ports on your router so other players can connect to you:

| Protocol | Port |
|----------|------|
| UDP      | 1000 |
| UDP      | 1001 |

> [!TIP]
> If you're unable to port forward, such as when your connection is behind CGNAT, or would like to keep your IP address private, you can use a virtual LAN service to play together instead.

## System Requirements

### Minimum
- **OS**
  - Windows 10 64-bit
  - Linux with Vulkan 1.3 (native build; X11 or Wayland)
  - For a Linux release that builds the game code at first start: a C++ compiler (`clang++` or `g++`)
- **CPU** with support for SSE4.2 and POPCNT
  - Intel Nehalem (Intel Core 1st Generation)
  - AMD Bulldozer (AMD FX series)
- **GPU** with support for Direct3D 11, Direct3D 12 or Vulkan 1.3
  - NVIDIA GeForce GT 630 (Kepler)
  - AMD Radeon HD 7750
  - Intel HD Graphics 510 (Skylake)

## Building

### 1. Clone the Repository
Clone this repository using [Git](https://git-scm.com/).

### 2. Add the Required Game Files
Place your extracted game data files in the `assets` folder. `default.xex` must be there, with the game's folders beside it.

### 3. Install Dependencies
Install Visual Studio 2022 with **Desktop development with C++**, **C++ Clang tools for Windows** and **C++ CMake tools for Windows** (`build.bat` offers to add the last two).

### 4. Build the Project
Run `build.bat`. The first build recompiles the game and takes a while. The exe is written to `out\build\release`.

### Building on Linux

The Windows executable can be cross-compiled with Clang and LLD, using the MSVC CRT and Windows SDK that
[xwin](https://github.com/Jake-Shadle/xwin) downloads. The build needs `clang`, `lld` (`lld-link`), `cmake`, `ninja` and
`wine`: the recompiler is a Windows executable and runs through Wine during the build, as it does on Windows.

1. Clone the repository and add the game files to `assets` as in the Windows steps above.
2. Prepare the toolchain once. This unpacks the MSVC CRT and Windows SDK into `~/.cache/xwin` (about 1 GB), installs
   LLVM's `lld` if it is missing, and writes the compiler wrappers to `out/toolchain/bin`:
   ```
   tools/setup-windows-cross.sh
   ```
3. Configure and build:
   ```
   cmake --preset windows-cross
   cmake --build out/build/windows-cross
   ```
   The exe is written to `out/build/windows-cross/SaintsRow.exe`.

The recompiled game code is compiled with the same Clang that the build uses. A normal build recompiles it into
`SaintsRow.dll` beside the exe, so the exe runs as on Windows. Only a release without the DLL builds its code on the
first start: that path runs `compiler\clang.exe`, which a cross build fills with the Linux wrappers, so replace
`compiler\clang.exe` and `compiler\lld-link.exe` with Windows builds of Clang and LLD before running such a build
under Wine.

### Native Linux build

The game also builds and runs as a native Linux executable: SDL3 for the window, input and audio, the native Vulkan
renderer, and the recompiled game code linked straight into the executable (no DLL, no Wine). Install `clang`, `lld`,
`cmake`, `ninja`, SDL3, the Vulkan loader and headers, and FFmpeg's development libraries (`libavcodec`,
`libavutil`, `libavformat`, `libswresample`), then:

```
cmake --preset linux
cmake --build out/build/linux
out/build/linux/SaintsRow
```

The first configure downloads toml++, Dear ImGui, Vulkan-Headers and DXC's Linux release into `out/build/linux`.
Shaders are compiled with `libdxcompiler.so` and cached in `cache/shaders_spirv_linux.bin` beside the executable, so
only the first start compiles them. The game finds `assets/` beside the executable or in a folder above the build
output, as on Windows.

#### Release build: the game code is built at the player's first start

As on Windows, a release can carry no recompiled game code. Configure with the runtime preset instead:

```
cmake --preset linux-runtime
cmake --build out/build/linux-runtime
```

`SaintsRow` then ships beside a `compiler` folder holding `xex_recomp`, the configs, the XDK layouts and the headers
the generated code includes. On the first start it translates the player's XEX with `xex_recomp` and compiles the
result into `SaintsRow.so` beside the executable with the first of `CXX`, the compiler that built this binary,
`clang++` or `g++` (about a minute on a desktop CPU), then `dispatch::Load` loads it. Later starts reuse the library
until the XEX, config or title update changes. The same `dispatch` path exposes the executable's overrides to the
library, so hooks and recomp annotations behave as with the development build.

A release folder therefore needs `SaintsRow`, `compiler/`, `FSR/`, `libdxcompiler.so`, `libdxil.so`, the game files
under `assets/`, the SDL3, FFmpeg and Vulkan runtime libraries, and a C++ compiler on the player's PC. The first
start shows a progress window with the translation, compile and link stages; closing it cancels.

The Linux build have almost all features like windows build:

- Only the Vulkan renderer.
- FSR 3.1 upscaling and frame generation run on the FidelityFX Vulkan backend, along with SMAA, TAA, motion blur, draw distance, shadows, volumetric clouds and RTAO (hardware ray traced ambient occlusion, which falls back to GTAO where the driver lacks ray queries).
- HDR not tested

- - output follows SDL's window HDR state: where the display and compositor offer HDR, the swap chain is HDR10; otherwise the output stays SDR. Fullscreen picks the display's closest mode to the chosen resolution; SDL lists no modes of its own, so the RESOLUTION row offers the common resolutions the desktop can hold.


## Credits

- AMD FSR 3, built from the open source [AMD FSR SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) under the MIT license. AMD, FSR and FidelityFX are trademarks of Advanced Micro Devices, Inc.

The Linux build bundles:
- [stb](https://github.com/nothings/stb) (public domain) for PNG/JPEG images
- [bcdec](https://github.com/iOrange/bcdec) (MIT) to decode BC textures when they are dumped as PNG
- the XAudio2 reverb DSP from [FAudio](https://github.com/FNA-XNA/FAudio) (zlib)
- and the AMD FidelityFX SDK's Vulkan backend.
