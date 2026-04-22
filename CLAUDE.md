# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

This is **COOLDRIVE** - a Premium AI-powered Windows application that combines advanced memory scanning, computer vision, and local AI (Ollama) to create high-end game trainers. The application uses:

- **libmem** for deep memory access, scanning, and manipulation
- **DirectX 11** for a premium, low-latency overlay
- **Windows API** for robust process detection and privilege management
- **Ollama Integration** for intelligent, context-aware cheat suggestions
- **Modular architecture** for maximum stability and performance
- **Premium UI** with localized German interface and high-end styling

## Key Directories

- `src/` - Main source code
  - `core/` - Memory engine and process detection
  - `vision/` - Visual agent for HUD detection
  - `ui/` - Overlay manager for rendering
  - `logic/` - Logic hub coordinating memory and vision
  - `include/` - Shared headers
- `vendor/` - Third-party libraries (libmem, imgui)
- `build/` - Compiled artifacts and build files

## Development Commands

### Building the Project

The project uses CMake for build configuration. To build:

```bash
# From the project root
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

### Automatic Sync
The build process automatically synchronizes the executable to:
`C:/Users/rene_/Documents/NEW_TRAINER/build/AutonomousAIO.exe`
as per project guidelines.

### Running the Application

After building, the executable is located at:
```
build/AutonomousAIO.exe
```

**Important**: This application requires administrator privileges to access game memory. Always run as Administrator.

### Console Commands

The application now includes a simple command-line interface. Available commands:
- `help` - Shows available commands
- `status` - Shows current connection and system status
- `cheats` - Lists all discovered cheat possibilities
- `scan <value>` - Searches for a specific memory value (e.g. `scan 100`)
- `quit` or `exit` - Terminates the application

### Cleaning Build Artifacts

```bash
rm -rf build/*
```

## Code Architecture

### Core Components

1. **MemoryEngine** (`src/core/MemoryEngine.*`)
   - Handles memory scanning and manipulation using libmem
   - Provides value scanning, refinement, range scanning, and initial scanning
   - Supports multiple data types (int, float, byte)
   - Includes comprehensive error handling to prevent crashes
   - Manages process attachment and memory access

2. **ProcessDetector** (`src/core/ProcessDetector.*`)
   - Detects active game processes
   - Provides process information (name, PID, path)

3. **VisualAgent** (`src/vision/VisualAgent.*`)
   - Captures game screenshots via DXGI
   - Detects HUD elements using computer vision (YOLO model placeholder)
   - Extracts HUD data for logic processing

4. **OverlayManager** (`src/ui/OverlayManager.*`)
   - Initializes and manages DirectX 11 overlay
   - Renders UI elements on top of game window
   - Handles ImGui integration

5. **LogicHub** (`src/logic/LogicHub.*`)
   - Coordinates between memory engine and vision agent
   - Implements cheat logic and automation with multi-type support
   - Processes detected HUD values and converts them to cheat values
   - Features background worker thread to prevent UI lag during scans

6. **Global State** (`include/Common.hpp`)
   - Thread-safe global state shared between all components
   - Contains process info, cheat database, logs, and synchronization primitives

### Key Patterns

- **Immutability**: Prefer creating new objects over mutating existing ones
- **Thread Safety**: Extensive use of mutexes and atomic variables for shared state
- **Error Handling**: Comprehensive error checking with logging and user feedback
- **Modularity**: Each component has a single responsibility and communicates through well-defined interfaces

## Important Files

- `src/main.cpp` - Application entry point and main loop
- `include/Common.hpp` - Shared types, constants, and global state
- `CMakeLists.txt` - Build configuration and dependencies

## Safety Notes

- This application manipulates game memory and may trigger anti-cheat systems
- Always test in offline/single-player environments
- Requires administrator privileges for memory access
- Uses stealth techniques (sleep delays, RW page scanning) to reduce detection risk

## Stability and Security Features

- Comprehensive error handling prevents crashes from invalid memory access
- Type-safe cheat value handling prevents memory corruption
- Background scanning threads keep UI responsive during memory operations
- Validation checks ensure memory operations are within valid ranges
- Detailed logging helps diagnose issues without exposing sensitive information

## Enhanced Cheat Functionality

- Supports multiple data types: integers, floats, and bytes
- Range scanning to find values within specific boundaries
- Initial scanning to discover all accessible memory locations
- Improved address resolution with ASLR compensation
- Smart candidate reduction through iterative refinement
- Console interface for easy cheat discovery and management

## AI-Powered Features

- **Ollama Integration**: Nutzt lokale Large Language Models für intelligente Cheat-Vorschläge
- **Proaktive Cheat-Erkennung**: Sucht ständig nach ungewöhnlichen Werten und Mustern
- **Kontextuelle Analyse**: Berücksichtigt Spielname, aktuelle HUD-Werte und Speichermuster
- **Regelmäßige Updates**: Fordert alle 30 Minuten neue KI-Vorschläge an um aktuelle Spielsituationen zu berücksichtigen
- **Einfache Ollama-Einrichtung**: Funktioniert mit jedem lokal laufenden Ollama-Instance (Standard: localhost:11434)

## Enhanced Overlay Interface

- **KI-Vorschlags-Panel**: Zeigt intelligente Cheat-Empfehlungen der KI an
- **Proaktive Cheats-Panel**: Shows automatisch gefundene ungewöhnliche Werte und Muster
- **Echtzeit-Status**: Zeigt Verfügbarkeit und Status der KI-Verbindung an
- **Manuelle Aktualisierung**: Button zum manuellen Anfordern neuer KI-Vorschläge
- **Informative Popups**: Detaillierte Erklärungen und Hilfetexte bei Bedarf

## System Requirements for AI Features

- **Ollama Installation**: Besuche https://ollama.com um Ollama zu installieren
- **Modell-Download**: Nach der Installation führe aus: `ollama pull llama2` (oder ein anderes Modell deiner Wahl)
- **Server starten**: Starte Ollama mit `ollama serve` im Hintergrund
- **Standardkonfiguration**: Der Trainer verbindet sich automatisch mit http://localhost:11434
- **Anpassbare URL**: Die Ollama-URL kann im Quellcode geändert werden falls ein anderer Port oder Host verwendet wird
