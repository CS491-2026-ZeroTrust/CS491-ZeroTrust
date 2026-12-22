# ZeroTrust

Secure and reliable messaging and file sharing. Anywhere, anytime. No internet, no cloud, no server.

ZeroTrust is a local, peer-to-peer, encrypted communication and collaboration platform. Devices on the same
local network (a Wi-Fi network, a phone hotspot, any router) find each other, verify each other in person,
and then exchange messages and keep shared folders in sync. The network itself, including the router, is
treated as untrusted. There are no accounts and no servers.

ZeroTrust is the CS491/492 Senior Design Project of team T2615 at Bilkent University.
Project page: https://cs491-2026-zerotrust.github.io/CS491-ZeroTrust/

## Project status

The project is in early development. Different parts live on different branches until they are merged:

| Branch | Contents |
|---|---|
| `main` | Qt/QML application with peer discovery, pairing and encrypted one-to-one messaging. The group and folder sync screens are not yet connected to a backend. |
| `network` | Networking layer (`NetworkManager`): peer discovery over UDP multicast and messaging over TCP, built on standalone Asio. |
| `ansar/file-sync` | File synchronisation prototype: content-defined chunking, Merkle roots, resumable transfers and conflict detection, using Botan. |
| `web` | Project web page and course reports (specification, analysis and requirements). |

## Tech stack

- **C++** with **CMake** as the build system
- **Qt 6 (Qt Quick / QML)** for the user interface
- **Asio** for networking
- **Botan 3** for cryptography

## Building on `main`

### Prerequisites

- **Qt 6.5 or newer** with the *Qt Quick*, *Qt Quick Controls* and *Qt SVG* modules
- **CMake 3.16 or newer**
- A C++20 compiler
- **Ninja** (recommended)

The easiest way to get all of these is the [Qt Online Installer](https://www.qt.io/download-qt-installer-oss).
Select a Qt 6 version (for example 6.12) with a desktop kit. On Windows, also select the matching MinGW
compiler, CMake and Ninja under *Developer and Designer Tools*. Qt Creator is installed by default.

> **Linux note:** Ubuntu 24.04 and older ship Qt versions below 6.5, which are too old. Use the Qt Online
> Installer, or a distribution with Qt 6.5+ in its packages (for example `qt6-base-dev qt6-declarative-dev
> qt6-svg-dev` on a recent Debian/Ubuntu release).

### Option A: Qt Creator

1. Open Qt Creator, then **File → Open File or Project** and select `CMakeLists.txt` in the repository root.
2. Pick the Qt 6 kit you installed and click **Configure Project**.
3. Click **Run**.

### Option B: Command line on Linux

```bash
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=~/Qt/6.12.1/gcc_64
cmake --build build
./build/ZeroTrust
```

Change `CMAKE_PREFIX_PATH` to where your Qt is installed. You can leave it out if Qt comes from your
system packages.

To try it with two peers on one machine, give the second one its own data directory:

```bash
./build/ZeroTrust --name second --data-dir /tmp/zerotrust-second
```

### Option C: Command line on Windows (MinGW)

Run this in PowerShell. Adjust the version numbers to match your Qt installation:

```powershell
$env:PATH = "C:\Qt\6.12.1\mingw_64\bin;C:\Qt\Tools\mingw1510_64\bin;C:\Qt\Tools\Ninja;C:\Qt\Tools\CMake_64\bin;$env:PATH"
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.12.1/mingw_64
cmake --build build
.\build\ZeroTrust.exe
```

## Repository layout

```
CMakeLists.txt          Top-level build file
src/main.cpp            Application entry point; loads the QML UI
src/Backend.cpp         Connects the QML UI to the secure messaging layer
qml/
  main.qml              Main window and page navigation
  ChatInterface/        Chat screens: sidebar, conversation view, add-peer and create-group dialogs, theme
  SyncFolder/           Shared folder view with per-file sync state
  JoinButton/           "Join room" button
  CreateButton/         "Create room" button
tests/                  Automated tests
cmake/                  CMake helper modules
```

## Documentation

The project reports are on the `web` branch and linked from the [project page](https://cs491-2026-zerotrust.github.io/CS491-ZeroTrust/):
