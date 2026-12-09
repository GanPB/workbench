# Build Workbench 3D from source

## Requirements

- CMake 3.21 or newer and Ninja
- A C++20 compiler (GCC 10+ or Clang 12+)
- Qt 6.4 or newer with Widgets, OpenGL, and OpenGLWidgets
- GLM
- OpenGL 3.3-capable graphics at runtime

## Install dependencies

Arch Linux:

```bash
sudo pacman -S --needed base-devel cmake ninja qt6-base glm mesa
```

Debian / Ubuntu:

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev libglm-dev libgl-dev libgl1-mesa-dri
```

Fedora:

```bash
sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel glm-devel mesa-libGL-devel mesa-dri-drivers
```

## Configure and build

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/workbench
```

Run the tests with:

```bash
ctest --test-dir build --output-on-failure
```

The render smoke test needs an offscreen OpenGL context. On a headless Linux machine, run the tests
under Xvfb:

```bash
xvfb-run -a ctest --test-dir build --output-on-failure
```

For Windows builds and installer packaging, see the [Windows guide](WINDOWS.md).
