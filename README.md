# SDL Reader

SDL Reader is a lightweight, cross-platform document viewer built with SDL2 and MuPDF. It supports viewing PDF, CBZ/ZIP & CBR/RAR comic archives, EPUB books, MOBI e-books, plain text files, and standalone image files with intuitive navigation, zooming, rotation, and mirroring features. It supports TG5040, TG5050, MY355, and H700 handhelds running [NextUI](https://github.com/LoveRetro/NextUI). It also runs on desktop platforms including macOS and Linux, and is a work in progress as Wii U homebrew.

## Table of Contents
* [Features](#features)
* [Supported Document Types](#supported-document-types)
* [TrimUI Control Scheme](#trimui-control-scheme)
* [Build Instructions](#build-instructions)
* [Usage](#usage)
* [TrimUI Deployment](#trimui-deployment)
* [User Inputs](#user-inputs)
* [Project Structure](#project-structure)
* [Architecture](#architecture)

## Features
* View PDF documents, comic book archives (CBZ/ZIP & CBR/RAR), EPUB books, MOBI e-books, plain text files, and standalone images.
* Built-in heads-up display with page, zoom, edge-turn, minimap, and error indicators — now including an optional **Document Minimap Overlay** that mirrors your zoomed-in viewport (toggleable in the font/reading style panel).
* Integrated Nuklear-powered file browser (`--browse`) with:
  - Controller support
  - Persistent last directory
  - Asynchronous multi-threaded thumbnail grid (toggle with **X**)
  - Color-coded tile badges for file types
  - Smarter auto-scroll and restore behavior for faster navigation
  - TrimUI Brick/Smart Pro-friendly layout
* **Stateful Home Directory Usage**: runtime assets (config, fonts list, and `reading_history.json`) now live under `$SDL_READER_STATE_DIR` (default `$HOME`) so settings persist across firmware/app updates and can be redirected per device.
* Custom font picker with reading style themes, MuPDF-backed CSS injection, controller-friendly navigation, hold-to-scroll, inline tooltips, info glyphs, and persistent highlights.
* On-screen number pad for page jumps when navigating with a controller.
* Automatic reading history tracking with resume-on-open for the last 50 documents.
* Page navigation (next/previous page) with **Smart Edge Navigation**: directional edge turns support a configurable hold duration, instant turning, double-tap turning, or a fully disabled mode to prevent accidental flips while panning.
* Quick page jumping (±10 pages) and arbitrary page entry.
* Zoom in/out, fit-to-width, high-maximum zoom levels, optimized downsampling paths, and improved caching for smoother zoom/pan performance (notably on TrimUI Brick/Smart Pro devices).
* Page rotation (90° increments) and horizontal/vertical mirroring.
* Smooth scrolling within pages (if zoomed in or if the page is larger than the viewport).
* Toggle fullscreen mode (desktop platforms).
* TrimUI Brick/Smart Pro power button integration with a dedicated handler, fake sleep fallback, resume cleanup, and on-screen messaging for console-like behavior.

## Screenshots
<table>
  <tr>
    <td><img src=".github/resources/Screenshot.2025-11-15-20-37-26.png" alt="File browser list view" width="360"></td>
    <td><img src=".github/resources/Screenshot.2025-11-15-23-27-12.png" alt="Thumbnail grid with badges" width="360"></td>
  </tr>
  <tr>
    <td><img src=".github/resources/Screenshot.2025-11-15-23-27-17.png" alt="Document minimap overlay" width="360"></td>
    <td><img src=".github/resources/Screenshot.2025-11-15-23-40-52.png" alt="Font and theme picker" width="360"></td>
  </tr>
</table>

## Supported Document Types
* **PDF** (`.pdf`)
* **Comic Book Archive** (`.cbz`, `.cbr`, `.rar`, `.zip` containing images)
  * **Enhanced WebP Support**: Supports WebP images within comic book archives
* **EPUB** (`.epub`)
* **MOBI** (`.mobi`)
* **Plain Text** (`.txt`)
* **Standalone Images** (`.png`, `.jpg`, `.jpeg`, `.gif`, `.bmp`, `.tif`, `.tiff`, `.webp`)

## TrimUI Brick Control Scheme
![TrimUI Brick](.github/resources/tg5040%20controls.png)

## Miyoo Flip Control Scheme
![Miyoo Flip Controls](.github/resources/my355%20controls.png)

## TrimUI Smart Pro (S) Control Scheme
![Smart Pro Controls](.github/resources/smart%20pro%20controls.png)

## Build Instructions
This project supports multiple platforms with a unified build system.

### Supported Platforms
- **TG5040** - TrimUI Brick and TrimUI Smart Pro - Embedded Linux devices (default)
- **TG5050** - TrimUI Smart Pro S - Embedded Linux device
- **MY355** - Miyoo Flip - Embedded Linux device (640x480, same controls as Smart Pro)
- **H700** - Anbernic H700 family - Embedded Linux devices with evdev input
- **MLP1** - Miniloong Pocket 1 running stock firmware and Leaf 0.14
- **MLP1-Xylem** - Miniloong Pocket 1 running Leaf 1.0 on Xylem (960x720)
- **RGDSPLUS-Xylem** - RG DS Plus running Leaf 1.0 on Xylem (1024x768)
- **macOS** - Desktop development and testing
- **Wii U** - Nintendo Wii U homebrew (requires devkitPro)
- **Linux** - Desktop Linux distributions (tested on Ubuntu 24.04)

### Quick Start
```bash
# Build for default platform (TG5040)
make

# Build for the current host OS (macOS/Linux)
make native

# Build and run on the current host OS
make run-native

# Build for specific platform
make tg5040    # TG5040 embedded device (TrimUI Brick and Smart Pro)
make tg5050    # TG5050 embedded device (TrimUI Smart Pro S)
make my355     # MY355 embedded device (Miyoo Flip)
make universal # One AArch64 executable for all four NextUI platforms
make mlp1      # Miniloong Pocket 1 (stock firmware / Leaf 0.14)
make mlp1-xylem      # Miniloong Pocket 1 (Leaf 1.0 on Xylem)
make rgdsplus-xylem  # RG DS Plus (Leaf 1.0 on Xylem)
make mac       # macOS
make wiiu      # Wii U (requires devkitPro environment)
make linux     # Linux desktop

# Export distribution bundles
make export-tg5040    # Build and create complete TG5040 package
make export-tg5050    # Build and create complete TG5050 package
make export-my355     # Build and create complete MY355 package
make export-trimui    # Build and create complete pakz for TG5040, TG5050, and MY355
make export-all       # Build once and package for TG5040, TG5050, MY355, and H700
make package-platform PLATFORM=mlp1            # Stage stock MLP1 pak
make package-platform PLATFORM=mlp1-xylem      # Stage MLP1 Xylem pak
make package-platform PLATFORM=rgdsplus-xylem  # Stage RG DS Plus Xylem pak
make dist-pakrat      # Build and zip the Leaf 1.0 packages with SHA-256 sums

# List available platforms
make list-platforms

# Clean all build artifacts
make clean

# Show help
make help
```

### Platform-Specific Requirements

#### TG5040 (Embedded Linux)
* Prebuilt cross-compilation toolchain container: `ghcr.io/loveretro/tg5040-toolchain`
* Docker environment available (see `ports/tg5040/` for Compose/Makefile helpers)
* **Limited external dependencies**: MuPDF & libarchive built automatically for optimal bundle size

#### TG5050 (Embedded Linux)
* Prebuilt cross-compilation toolchain container: `ghcr.io/loveretro/tg5050-toolchain`
* Docker environment available (see `ports/tg5050/` for Compose/Makefile helpers)
* **Shares power management code** with TG5040 (identical hardware interface)
* **Limited external dependencies**: MuPDF & libarchive built automatically for optimal bundle size

#### MY355 (Embedded Linux - Miyoo Flip)
* Prebuilt cross-compilation toolchain container: `ghcr.io/loveretro/my355-toolchain`
* Docker environment available (see `ports/my355/` for build configuration)
* **Same control scheme** as TrimUI Smart Pro; keyboard scancode duplicates are filtered to prevent double-processing
* **Custom power management**: Dynamic input device discovery and direct sysfs suspend
* **640x480 resolution** (4:3 aspect ratio)
* **Limited external dependencies**: MuPDF & libarchive built automatically for optimal bundle size

#### Leaf (MLP1 and Xylem)
* Use `make package-platform PLATFORM=mlp1` to stage the stock firmware / Leaf 0.14 package (`ghcr.io/utility-muffin-research-kitchen/mlp1-toolchain`). It is no longer released: [v2.5.3](https://github.com/Helaas/SDLReader-brick/releases/tag/v2.5.3) was the last version for Leaf 0.14.
* Use `make package-platform PLATFORM=mlp1-xylem` or `make package-platform PLATFORM=rgdsplus-xylem` to stage Leaf 1.0 on Xylem packages (`XYLEM_IMAGE`, pinned by digest in the root `Makefile`). Static dependencies build once under `ports/xylem/` and are reused for both boards.
* Run `make dist-pakrat` with Docker, `jq`, and `zip` to build both Leaf 1.0 archives under `dist/`, run the metadata check, and print SHA-256 sums.
* Xylem packages use Xylem's system SDL2 and SDL2_ttf libraries (nothing from Xylem's root is bundled), query display resolution from SDL, and leave sleep and power off to Leaf.

#### macOS
* A C++17 compatible compiler (e.g., g++, clang++)
* `SDL2` and `SDL2_ttf` development libraries
* `libarchive` development library (for CBR support)
* `libwebp` development library (for WebP image support)
* `git` (for automatic MuPDF download)
* `pkg-config`

**Install dependencies using Homebrew:**
```bash
brew install sdl2 sdl2_ttf libarchive webp libarchive git pkg-config
```

**Note**: MuPDF is now built automatically from source with CBR and WebP support - no system MuPDF packages needed.

#### Linux
* A C++17 compatible compiler (e.g., g++, clang++)
* `SDL2` and `SDL2_ttf` development libraries
* `libarchive` development library (for CBR support)
* `libwebp` development library (for WebP image support)
* `git` (for automatic MuPDF download)
* `pkg-config`

**Tested on Ubuntu 24.04. Other distributions may require different packages.**

**Install dependencies (Ubuntu/Debian):**
```bash
sudo apt install build-essential pkg-config libsdl2-dev libsdl2-ttf-dev libfreetype6-dev libharfbuzz-dev libjpeg-dev libopenjp2-7-dev libjbig2dec0-dev libgumbo-dev libmujs-dev libarchive-dev libwebp-dev git
```

**Note**: MuPDF is now built automatically from source with CBR and WebP support - no system MuPDF packages needed.

Or use the automated installer:
```bash
cd ports/linux && make install-deps
```

#### Wii U
* devkitPro toolchain with WUT (Wii U Toolchain)
* See `ports/wiiu/` for Wii U-specific build instructions
* **Note**: WebP support may be limited due to devkitPro library availability

### Build-time Patches

All `make` targets download MuPDF 1.26.7 and apply `webp-upstream-697749.patch` (sourced from KOReader) to enable modern WebP decoding and fix upstream regressions. Platform exports embed Nuklear for UI rendering. See each port README for platform-specific details.

## Platform-Specific Features

### TrimUI & Miyoo Embedded Devices (TG5040, TG5050 & MY355)

The TG5040 (TrimUI Brick & Smart Pro), TG5050 (TrimUI Smart Pro S), and MY355 (Miyoo Flip) share the same feature set:

- **Advanced Power Management**: NextUI-compatible power button integration
  - Short press: Intelligent sleep with fallback to fake sleep mode
  - Fake sleep: Black screen with input blocking when hardware sleep unavailable
  - Automatic deep sleep attempts in background during fake sleep
  - Long press (2+ seconds): Safe shutdown
  - Smart error handling: No immediate errors, 30-second timeout before user notification
  - Event flushing on wake to prevent phantom button presses
- **System Integration**: NextUI-compatible suspend/shutdown scripts
- **Bundle Export**: Complete distribution package creation
  - Self-contained bundle with all dependencies
  - Automated library bundling and RPATH setup
  - Includes utilities (jq, minui-list) and resources
  - Ready for device deployment via `make export-tg5040`, `make export-tg5050`, `make export-my355`, or `make export-trimui`

### macOS
- **Desktop Environment**: Standard desktop window management
- **Development Platform**: Full debugging and development tools available
- **Cross-platform Testing**: Verify functionality before deployment

### Linux
- **Desktop Environment**: Standard Linux desktop window management
- **Package Management**: Easy dependency installation via system package managers
- **Development Platform**: Full debugging and development tools available
- **Tested Platform**: Ubuntu 24.04 (other distributions may require additional setup)

### Wii U
- **Homebrew Environment**: Nintendo Wii U specific adaptations
- **Custom Input Handling**: Gamepad and touch screen support

## Usage
After building, you can either launch straight into a document or drop into the integrated browser:

```bash
# Open a specific file directly
./bin/sdl_reader_cli path/to/your_document.pdf
./bin/sdl_reader_cli path/to/your_comic.cbz
./bin/sdl_reader_cli path/to/your_book.epub
./bin/sdl_reader_cli path/to/your_ebook.mobi
./bin/sdl_reader_cli path/to/your_image.webp

# Launch the controller-friendly file browser (saves last directory)
./bin/sdl_reader_cli --browse

# Force standalone image files to appear in browse mode for this session
./bin/sdl_reader_cli --browse --show-filebrowser-images

# Start browse mode in the thumbnail grid for this session
./bin/sdl_reader_cli --browse --filebrowser-thumbnail-view
```

When using `--browse`, SDL Reader will remember the last directory you visited (stored in `config.json`) and automatically resume the last page you read for each document (stored in `reading_history.json`). Both files live in the reader state directory (`$SDL_READER_STATE_DIR`, defaulting to `$HOME`).

Standalone image files are hidden in the file browser by default. Enable them in Settings → File Browser, set `"showImagesInFileBrowser": true` in `config.json`, or pass `--show-filebrowser-images` to force them visible for the current launch only. Pass `--filebrowser-thumbnail-view` to make browse mode start in the thumbnail grid for the current launch; you can still press `X` to switch views afterward. Both flags are browse-only and require `--browse`.

### File Browser Enhancements
- Press `X` (or the controller `X` button) to toggle a high-performance thumbnail grid that previews covers and caches results in the background.
- Pass `--filebrowser-thumbnail-view` if you want browse mode to open in the thumbnail grid without changing any saved preference.
- Thumbnails are generated asynchronously so scrolling stays responsive even on large folders.
- The browser respects `SDL_READER_DEFAULT_DIR`; set this environment variable to confine browsing to a specific root directory.
- Standalone images use the same thumbnail pipeline as documents when image entries are enabled.

## Configuration

SDL Reader uses a `config.json` file (stored under `$SDL_READER_STATE_DIR`, defaulting to `$HOME/config.json`) for customizing font settings and display options.

### Setting up Configuration
1. Copy the example configuration file:
   ```bash
   cp config.json.example "$HOME/config.json"
   ```

2. Edit `config.json` to customize settings:
   ```json
   {
     "fontPath": "./fonts/JetBrainsMono-Bold.ttf",
     "fontName": "JetBrains Mono Bold",
     "fontSize": 16,
     "zoomStep": 10,
     "readingStyle": 0,
     "showImagesInFileBrowser": false,
     "edgeTurnHoldDurationMs": 300,
     "edgePageTurnsMode": "automatic",
     "showDocumentMinimap": true,
     "lastBrowseDirectory": "/path/to/library"
   }
   ```

### Configuration Options
- **fontPath**: Path to the TTF/OTF font file to use for documents that support CSS/reflow (EPUB/MOBI/TXT)
- **fontName**: Display name for the font (shown in the font menu)
- **fontSize**: Default font size in points applied by the CSS generator
- **zoomStep**: Percentage increment for zoom operations and controller zoom buttons
- **readingStyle**: Numeric identifier for the active reading theme (see table below)
- **lastBrowseDirectory**: Directory the file browser should open by default when launched with `--browse`
- **showImagesInFileBrowser**: When `true`, the file browser includes supported standalone image files. Default: `false`.
- **edgeTurnHoldDurationMs**: Hold time in milliseconds before a directional page-edge press turns the page when `edgePageTurnsMode` is `automatic`. `0` means instant page turns. Default: `300`.
- **edgePageTurnsMode**: Controls how directional presses behave at page edges. Use `automatic`, `doubleTap`, or `disable`. Default: `automatic`.
- **showDocumentMinimap**: Toggle the zoomed-in minimap overlay; set to `false` to hide it.
- **State directory override**: Set `SDL_READER_STATE_DIR` to relocate `config.json`, `reading_history.json`, and other runtime assets. Defaults to your `$HOME` directory.
- **Environment override**: Set `SDL_READER_DEFAULT_DIR` to control the starting directory for the browser. If unset, the reader defaults to `$HOME`.
- **CLI overrides**: `--show-filebrowser-images` forces image visibility in the file browser for the current run, hides that setting from the in-app menu, and does not write the override back to `config.json`. `--filebrowser-thumbnail-view` starts browse mode in the thumbnail grid for the current run only. Both flags require `--browse`, and users can still toggle back to list view with `X`.

| `readingStyle` | Theme          | Background | Text Color |
| :------------- | :------------- | :--------- | :--------- |
| 0              | Document Default | Unchanged  | Unchanged  |
| 1              | Sepia          | #f4ecd8    | #5c4a3a    |
| 2              | Dark Mode      | #1e1e1e    | #d4d4d4    |
| 3              | High Contrast  | #ffffff    | #000000    |
| 4              | Paper Texture  | #faf8f3    | #2c2c2c    |
| 5              | Soft Gray      | #e8e8e8    | #333333    |
| 6              | Night Mode     | #0d0d0d    | #c9c9c9    |

All configuration values are saved automatically when you apply changes from the in-app font menu.

**Note**: Runtime `config.json` files are stored outside the repository (in the reader state directory) and are ignored by Git so you can personalize settings without affecting the repo.

**Adding new fonts:** Drop any `.ttf` or `.otf` files into the top-level `fonts/` directory (either on desktop or inside a TG5040 bundle). The Options → Font & Reading Style menu will automatically discover them, let you preview the typography, and persist your selection for EPUB/MOBI/TXT documents.

### Bundled Fonts & Licensing

The packaged builds include curated open fonts:

- Inter (Regular, Bold) — SIL Open Font License 1.1
- JetBrains Mono (Regular, Bold) — SIL Open Font License 1.1
- Noto Serif Condensed (Regular, Bold) — SIL Open Font License 1.1
- Roboto (Regular, Bold) — Apache License 2.0

Full license texts are provided in [`fonts/LICENSES.md`](fonts/LICENSES.md). Keep these notices with any redistributed bundle.

## Reading History

SDL Reader keeps a lightweight `reading_history.json` file in the reader state directory (`$SDL_READER_STATE_DIR`, defaulting to `$HOME/reading_history.json`). Every time you change pages, the current document path and page number are persisted so the next launch resumes automatically. The history remembers the most recent 50 documents. Delete the file if you want to reset all progress.

## TrimUI Deployment

For NextUI device deployment, use the universal export. It builds one platform-neutral Pak Store archive and relies on each firmware's native SDL, C++, and compression runtime.

### Creating Distribution Package
```bash
# TG5040 (TrimUI Brick & Smart Pro)
make export-tg5040

# TG5050 (TrimUI Smart Pro S)
make export-tg5050

# MY355 (Miyoo Flip)
make export-my355

# Recommended Pak Store archive for all platforms
make export-all
```

### Bundle Contents
The universal `SDLReader.pak.zip` contains the files installed directly into `Tools/<platform>/SDLReader.pak`:
- **bin/**: the same `sdl_reader_cli` executable
- **fonts/**: All bundled font files ready for the runtime picker
- **res/**: Optional resources (e.g., documentation PDFs)
- **launch.sh**: Main launcher script that boots straight into the Nuklear file browser
- **pak.json**: Package metadata

### Deployment to Device
1. Install `SDLReader.pak.zip` through Pak Store, or extract its contents into `Tools/<platform>/SDLReader.pak`
2. Ensure the package has executable permissions
3. Run via the launch script or execute the binary directly

The universal bundle deliberately does not include private SDL, zlib, or C++ libraries. Those libraries are supplied by each platform's NextUI runtime so GPU and codec ABI requirements cannot conflict across devices.

## User Inputs
The SDL Reader supports the following keyboard, mouse, and game controller inputs:

### TrimUI Brick Controls
| Button/Input                               | Action                                               |
| :----------------------------------------  | :-----------------------------------                 |
| **D-Pad**                                  |                                                      |
| `D-Pad Up/Down/Left/Right`                 | Scroll/Pan in direction                              |
| `D-Pad (at page edge)`                     | Hold for configured duration (default 300ms) to turn page |
| **Shoulder Buttons**                       |                                                      |
| `L1 (Left Shoulder)`                       | Previous page                                        |
| `R1 (Right Shoulder)`                      | Next page                                            |
| `L1 + R1 (Both Shoulders)`                  | Toggle font & reading style menu                     |
| `L2 (Left Trigger)`                        | Jump back 10 pages                                   |
| `R2 (Right Trigger)`                       | Jump forward 10 pages                                |
| `L2 + R2 (Both Triggers)`                   | Reset page view                                      |
| **Face Buttons**                           |                                                      |
| `B`                                        | Fit page to width                                    |
| `A`                                        | Zoom out                                             |
| `X`                                        | Zoom in                                              |
| `Y`                                        | Rotate page clockwise (90°)                          |
| **Function Buttons**                       |                                                      |
| `F1`                                       | Reset page view                                      |
| `F2`                                       | Zoom to 200%                                         |
| **System Buttons**                         |                                                      |
| `Start`                                    | Toggle horizontal mirror                             |
| `Select`                                   | Toggle vertical mirror                               |
| `Menu (button 10)`                         | Toggle font & reading style menu                     |
| `Home (Guide)`                             | Quit application                                     |

### Keyboard Controls
| Input                                     | Action                                                |
| :---------------------------------------- | :---------------------------------------------------- |
| `Q` or `Esc`                              | Quit application                                      |
| `Right Arrow`                             | Scroll right                                          |
| `Left Arrow`                              | Scroll left                                           |
| `Up Arrow`                                | Scroll up                                             |
| `Down Arrow`                              | Scroll down                                           |
| `Page Down`                               | Go to next page                                       |
| `Page Up`                                 | Go to previous page                                   |
| `+` (Plus)                                | Zoom in                                               |
| `-` (Minus)                               | Zoom out                                              |
| `Numpad +` / `Numpad -`                   | Zoom in/out (numpad support)                          |
| `F`                                       | Toggle Fullscreen                                     |
| `G`                                       | Jump to Page                                          |
| `M`                                       | Toggle font & reading style menu                      |
| `W`                                       | Fit page to width                                     |
| `R`                                       | Reset page view                                       |
| `Shift + R`                               | Rotate page clockwise (90°)                           |
| `H`                                       | Toggle horizontal mirror                              |
| `V`                                       | Toggle vertical mirror                                |
| `[` (Left Bracket)                        | Jump back 10 pages                                    |
| `]` (Right Bracket)                       | Jump forward 10 pages                                 |

### Mouse Controls
| Input                                     | Action                                                |
| :---------------------------------------- | :---------------------------------------------------- |
| `Mouse Wheel Up`                          | Scroll up                                             |
| `Mouse Wheel Down`                        | Scroll down                                           |
| `Ctrl + Mouse Wheel Up`                   | Zoom in                                               |
| `Ctrl + Mouse Wheel Down`                 | Zoom out                                              |
| `Left Click + Drag`                       | Pan/Scroll                                            |

### SDL2 Game Controller Controls
The Miniloong Pocket 1 and the RG DS Plus (Leaf) use this table too, by the labels on their buttons. In a document opened from the file browser, `Menu` goes back to the browser; in the browser, it quits.

| Button/Input                              | Action                                                |
| :---------------------------------------- | :---------------------------------------------------- |
| **D-Pad**                                 |                                                       |
| `D-Pad Up/Down/Left/Right`                | Scroll/Pan in direction                               |
| `D-Pad (zoomed ≥ 100% & at page edge)`    | Hold for configured duration (default 300ms) to turn page |
| **Shoulder Buttons**                      |                                                       |
| `L1 (Left Shoulder)`                      | Previous page                                         |
| `R1 (Right Shoulder)`                     | Next page                                             |
| `L1 + R1 (Both Shoulders)`                | Toggle font & reading style menu                      |
| `L2 (Left Trigger)`                       | Jump back 10 pages                                    |
| `R2 (Right Trigger)`                      | Jump forward 10 pages                                 |
| `L2 + R2 (Both Triggers)`                 | Reset page view                                       |
| **Face Buttons**                          |                                                       |
| `A`                                       | Fit page to width                                     |
| `B`                                       | Zoom out                                              |
| `X`                                       | Rotate page clockwise (90°)                           |
| `Y`                                       | Zoom in                                               |
| **System Buttons**                        |                                                       |
| `Start`                                   | Toggle font & reading style menu                      |
| `Back/Select`                             | Toggle vertical mirror                                |
| `Guide/Menu`                              | Quit application                                      |
| **Analog Sticks**                         |                                                       |
| `Left/Right Stick X-Axis`                 | Scroll horizontally                                   |
| `Left/Right Stick Y-Axis`                 | Scroll vertically                                     |

### File Browser Controls (--browse mode)
| Button/Input                              | Action                                                |
| :---------------------------------------- | :---------------------------------------------------- |
| **D-Pad**                                 |                                                       |
| `D-Pad Up/Down`                           | Move selection up/down                                |
| `D-Pad Left/Right (List View)`            | Jump pages in file list                               |
| `D-Pad Left/Right (Thumbnail View)`       | Move selection horizontally in grid                   |
| **Shoulder Buttons**                      |                                                       |
| `L1 (Left Shoulder)`                      | Jump selection backward by first letter               |
| `R1 (Right Shoulder)`                     | Jump selection forward by first letter                |
| **Face Buttons**                          |                                                       |
| `A`                                       | Select/Open file or directory                         |
| `B`                                       | Go to parent directory                                |
| `X`                                       | Toggle between list and thumbnail view                |
| **System Buttons**                        |                                                       |
| `Guide/Menu`                              | Quit application                                      |

*Note: Controller button names may vary depending on your controller type (Xbox, PlayStation, etc.). The mappings above use SDL2's standardized button names.*

*Note 2: When using an Xbox controller, D-Pad Left & Right appear to trigger the Brick F1 & F2 functionality in addition to nudging.*

## Smart Edge Navigation

SDL Reader includes an intelligent edge navigation system for smooth page turning with held directional input:

### How It Works
- **Edge Detection**: With a held direction, the system detects either that the page already fits fully in the window or that you've reached a scroll edge (left, right, top, or bottom)
- **Hold to Turn**: Continue holding the D-pad direction for the configured duration (300ms by default) to initiate page turning
- **Visual Feedback**: A progress bar appears showing:
  - Direction of pending page change (e.g., "Next Page", "Previous Page")
  - Progress indicator that fills as you approach the configured threshold
  - Color transitions from yellow to green as the timer progresses
- **Immediate Cancellation**: Release the D-pad before the threshold to stay on the current page
- **Seamless Transition**: After page change, you appear at the appropriate edge of the new page for continuous navigation

### Edge-Turn Modes
You can choose between three behaviors for directional presses at page edges:
- **Automatic**: Set `edgePageTurnsMode` to `automatic`. Use `edgeTurnHoldDurationMs` above `0` to keep the delayed edge-turn behavior with a progress bar, or set it to `0` for instant page turns.
- **Double Tap**: Set `edgePageTurnsMode` to `doubleTap` to require a second directional press at the edge before the page turns.
- **Disable**: Set `edgePageTurnsMode` to `disable` to suppress both the progress bar and automatic page turns while panning.
- **Via Settings Menu**: Open Settings (Menu button on TG5040, `M` key on desktop) → Page Navigation → Panning.
- **Via config.json**: Set `"edgeTurnHoldDurationMs"` and `"edgePageTurnsMode"` in your configuration file.

### When It Activates
- **Fully Visible Page**: When the page already fits entirely within the window, holding a direction can immediately begin the edge-turn timer
- **At Scroll Limits**: When zoomed or panned, continuing to hold the direction after reaching the maximum scroll position begins the edge-turn timer
- **Directional Holds**: This feature responds to both game controller D-pads and keyboard arrow keys

### Benefits
- **Prevents Accidental Page Changes**: No more accidentally flipping pages when trying to scroll
- **Intuitive Control**: Natural feel for gaming device users
- **Visual Clarity**: Always know when a page change is about to happen
- **Opt-out available**: Disable automatic edge turns entirely if you only want shoulder buttons or other explicit page-turn controls

## Project Structure
```
SDLReader-brick/
├── Makefile                      # Main multi-platform build system
├── src/                          # Shared source code
├── include/                      # Shared header files
├── cli/                          # Command-line interface
├── fonts/                        # Font files (available to the font picker)
├── config.json.example           # Sample runtime configuration
├── reading_history.json          # Runtime cache (stored in the reader state directory)
└── ports/                        # Platform-specific builds
    ├── tg5040/                   # TG5040 embedded device (TrimUI Brick & Smart Pro)
    │   ├── Makefile              # TG5040 build configuration
    │   ├── Makefile.docker       # Docker environment (pulls ghcr.io/loveretro/tg5040-toolchain)
    │   ├── docker-compose.yml    # Docker Compose setup (prebuilt toolchain)
    │   ├── Dockerfile            # Thin wrapper for the GHCR toolchain image
    │   ├── export_bundle.sh      # Bundle export script
    │   ├── make_bundle.sh        # Library dependency bundler
    │   ├── pak/                  # Distribution bundle (created by export)
    │   ├── include/              # TrimUI-specific headers (shared with TG5050)
    │   │   └── power_handler.h   # Power management for TrimUI devices
    │   └── src/                  # TrimUI-specific source code (shared with TG5050)
    │       └── power_handler.cpp # Power button handling implementation
    ├── tg5050/                   # TG5050 embedded device (TrimUI Smart Pro S)
    │   ├── Makefile              # TG5050 build configuration
    │   ├── Makefile.docker       # Docker environment (pulls ghcr.io/loveretro/tg5050-toolchain)
    │   ├── docker-compose.yml    # Docker Compose setup (prebuilt toolchain)
    │   ├── Dockerfile            # Thin wrapper for the GHCR toolchain image
    │   ├── export_bundle.sh      # Bundle export script
    │   └── make_bundle.sh        # Library dependency bundler
    ├── my355/                    # MY355 embedded device (Miyoo Flip)
    │   ├── makefile              # MY355 build configuration
    │   ├── Dockerfile            # Thin wrapper for the GHCR toolchain image
    │   ├── export_bundle.sh      # Bundle export script
    │   ├── make_bundle.sh        # Library dependency bundler
    │   ├── include/              # MY355-specific headers
    │   │   └── power_handler.h   # Power management with dynamic device discovery
    │   └── src/                  # MY355-specific source code
    │       └── power_handler.cpp # Power button handling with EVIOCGBIT scan
    ├── mac/                      # macOS desktop
    │   └── Makefile              # macOS build configuration
    ├── linux/                    # Linux desktop
    │   ├── Makefile              # Linux build configuration
    │   └── README.md             # Linux-specific instructions
    └── wiiu/                     # Nintendo Wii U homebrew
        └── Makefile              # Wii U build configuration
```

### Development Workflow
- **Cross-platform code**: Modify files in `src/`, `include/`, `cli/`
- **Platform-specific code**: Use conditional compilation (`#ifdef TRIMUI_PLATFORM`) or create port-specific implementations in `ports/{platform}/`
- **Power management**: TrimUI devices (TG5040/TG5050) share hardware-specific power button handling in `ports/tg5040/`; MY355 has its own power handler with dynamic device discovery in `ports/my355/`
- **Build system**: Each platform has its own Makefile in `ports/{platform}/`
- **Docker development**: Use `ports/tg5040/docker-compose.yml` or `ports/tg5050/docker-compose.yml` for the respective toolchain
- **TrimUI distribution**: Use `make export-tg5040`, `make export-tg5050`, or `make export-my355` to create complete deployment packages for a device, or `make export-trimui` to create a single package for all platforms

## Architecture

For detailed information about the multi-platform design, conditional compilation strategies, and guidelines for adding new platforms, see [ARCHITECTURE.md](ARCHITECTURE.md).

Key architectural highlights:
- **Clean separation** between shared and platform-specific code
- **Conditional compilation** for platform-specific features
- **Port-specific implementations** for hardware integration (e.g., TrimUI power management shared across TG5040/TG5050)
- **Unified build system** with platform-specific Makefiles
- **Scalable design** for easy addition of new platforms

# Acknowledgements
- <a href="https://github.com/hito16" target="_blank" rel="noopener noreferrer"><img src="https://github.com/hito16.png" alt="@hito16" width="18" height="18" style="border-radius:50%"> hito16</a>, for starting the original SDL Reader project.
- [LoveRetro/NextUI](https://github.com/LoveRetro/NextUI), for creating an excellent launcher for the TrimUI Brick.
- <a href="https://github.com/josegonzalez" target="_blank" rel="noopener noreferrer"><img src="https://github.com/josegonzalez.png" alt="@josegonzalez" width="18" height="18" style="border-radius:50%"> josegonzalez</a>, for minui-list and countless other tools.
- [UncleJunVIP/nextui-pak-store](https://github.com/UncleJunVIP/nextui-pak-store) for the Pak Store
- [Immediate-Mode-UI/Nuklear](https://github.com/Immediate-Mode-UI/Nuklear), for the Nuklear UI framework powering the overlay, browser, and font menus.
- [koreader/koreader](https://github.com/koreader/koreader), for the MuPDF WebP Patch.
- [Claude.ai](https://claude.ai), for creating Sonnet 4. I’m not a C++ programmer, but Sonnet gave me a fighting chance at getting this done in a reasonable timeframe.

# License
In order to comply with the MuPDF license, this project is licensed under the GNU Affero General Public License v3.0 (AGPL-3.0). See the [LICENSE](LICENSE) file for details.
