<div align="center">
  <img src="moonlight.ico" alt="Moonlight Logo" width="128"/>
  <h1>Moonlight</h1>
  <p><strong>A hardware-aware, highly-optimized Native Windows AI Assistant built with C++</strong></p>
  
  [![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](https://opensource.org/licenses/MIT)
  [![Platform](https://img.shields.io/badge/Platform-Windows-0078D6.svg)]()
</div>

<hr/>

Moonlight is a completely native, blazing fast AI assistant designed for Windows. It features spatial hand-gesture navigation (via MediaPipe), real-time speech-to-text (via Whisper.cpp), and local LLM inference (via Llama.cpp), all orchestrated entirely offline.

##  Features

-  **Hardware-Aware Auto-Config:** Automatically detects your CPU cores and RAM to balance performance. Whether you have an old dual-core laptop or a 16-core gaming rig, Moonlight scales its thread counts and framerates dynamically.
-  **Auto Model Downloader:** No manual downloading required. Moonlight automatically fetches the most optimal Whisper and LLM models from HuggingFace based on your system specs.
   **Blazing Fast Native C++:** Built completely in C++ (MSYS2 / UCRT64). Zero Electron, zero Node.js overhead.
-  **Spatial Hand Navigation:** Uses your webcam to control your PC mouse through the air via MediaPipe MNN inference.
-  **Dynamic Lua Plugin System:** Extend Moonlight's voice commands by writing simple `.lua` scripts! Tie voice intents to keyboard macros, app launchers, and more.
-  **Contextual Memory:** Moonlight remembers your past conversations utilizing a local SQLite database to maintain context.

## Gesture Controls

Moonlight allows you to control your PC purely through hand tracking via your webcam or via voice command to the local model. 

**Right Hand (Navigation & Clicks)**
- **Index Pinch:** Left Click
- **Middle Pinch:** Right Click
- **Fist Hold (1 sec):** Toggle Voice Assistant

**Left Hand (Media & Scrolling)**
- **Index Pinch:** Scroll (Move hand up/down)
- **Middle Pinch:** Volume Control
- **Ring Pinch:** Swipe Navigation
- **Thumb Out:** Media Play/Pause

## Installation & Build

Moonlight is built using the MSYS2 UCRT64 toolchain on Windows.

### Requirements
1. Install [MSYS2](https://www.msys2.org/).
2. Open the **MSYS2 UCRT64** terminal and install the required dependencies:
   ```bash
   pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
   ```

### Building
Clone the repository and run the build script from the root directory:
```cmd
.\build.bat
```

### Deployment
To create a standalone folder with all the required DLLs, run:
```cmd
.\release.bat
```
This will generate a `deploy/` folder. You can run `moonlight.exe` from there. On the first launch, it will auto-detect your hardware, generate a `config.json`, and download the AI models!

##  Lua Plugins

Moonlight supports dynamically loaded Lua plugins. Drop a `.lua` file into the `plugins/` folder to add custom intents!

```lua
-- Example Plugin: Open Notepad
moonlight.register_intent("open_notepad", {
    "open notepad",
    "launch notepad"
})

function on_intent(intent_name)
    if intent_name == "open_notepad" then
        moonlight.speak("Opening Notepad for you.")
        os.execute("start notepad.exe")
        return true
    end
    return false
end
```

##  License
This project is licensed under the MIT License.
