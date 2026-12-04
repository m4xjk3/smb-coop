# SMB Co-op (Super Meat Boy Online Co-op Mod)

[English](#english) | [Русский](#русский)

---

## English

An experimental **online co-op** modification for **Super Meat Boy** (PC / Steam).

> **Design Note (No Race Mode Overlap):**  
> This project is strictly focused on **cooperative play** (shared level progression, seeing your partner in real time, and finishing levels together). It intentionally **does not** implement Race Mode, competitive timers, leaderboards, or any mechanics from the paid Race Mode DLC.

### Repository Contents
- `src/dllmain.cpp` — Minimal Win32 DLL entry point (hook/proxy stub).
- `CMakeLists.txt` — CMake build configuration (32-bit / x86 target for `SuperMeatBoy.exe`).
- `.gitignore` — Excludes all original game assets and build outputs.

### Target Binary (`SuperMeatBoy.exe`)
- **Architecture:** 32-bit x86 (`0x14C`)
- **Graphics:** Direct3D 9 (`d3d9.dll`, `d3dx9_43.dll`)
- **Input:** `DINPUT8.dll`, `XINPUT9_1_0.dll`
- **Platform / Net:** `steam_api.dll`, `WS2_32.dll`

### Building (Windows, x86)
1. Install **Visual Studio** (with C++ desktop workload) or **MinGW-w64 (i686)** + **CMake**.
2. Configure and build for **Win32 (x86)**:
   ```powershell
   cmake -B build -A Win32
   cmake --build build --config Release
   ```
3. Copy the compiled `smb_coop.dll` into your `Super Meat Boy` folder (next to `SuperMeatBoy.exe`) and load it via a DLL injector or proxy DLL.

---

## Русский

Экспериментальный мод **онлайн-кооператива** для **Super Meat Boy** (PC / Steam).

> **Важно (без пересечений с платным DLC Race Mode):**  
> Проект задуман исключительно как **кооперативный режим** (совместное прохождение уровней, отображение напарника в реальном времени). В моде **намеренно нет** режима гонки, соревновательных таймеров, таблиц рекордов и других механик из платного DLC Race Mode.

### Состав репозитория
- `src/dllmain.cpp` — минимальная точка входа Win32 DLL (заготовка под хуки/прокси).
- `CMakeLists.txt` — конфигурация сборки CMake (целевая архитектура x86 / Win32 под `SuperMeatBoy.exe`).
- `.gitignore` — исключает все оригинальные файлы игры и артефакты сборки.

### Целевой бинарник (`SuperMeatBoy.exe`)
- **Архитектура:** 32-bit x86 (`0x14C`)
- **Графика:** Direct3D 9 (`d3d9.dll`, `d3dx9_43.dll`)
- **Ввод:** `DINPUT8.dll`, `XINPUT9_1_0.dll`
- **Платформа / Сеть:** `steam_api.dll`, `WS2_32.dll`

### Сборка (Windows, x86)
1. Установите **Visual Studio** (C++ для классических приложений) или **MinGW-w64 (i686)** + **CMake**.
2. Соберите проект под **Win32 (x86)**:
   ```powershell
   cmake -B build -A Win32
   cmake --build build --config Release
   ```
3. Скопируйте собранный `smb_coop.dll` в папку с игрой (рядом с `SuperMeatBoy.exe`) и подключите через инжектор или прокси-DLL.
