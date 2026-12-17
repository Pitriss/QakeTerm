# QakeTerm scrcpy embedding PoC host

This is an isolated Qt 6 / X11 experiment. It does not modify QakeTerm's application code.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
```

Dependencies: Qt 6 Widgets development files, X11 development files, CMake and a C++17 compiler.

## Run

The default executable path and ADB serial match the current test workstation. Override them when needed:

```sh
./build/qaketerm-scrcpy-host --scrcpy "$HOME/Stažené/scrcpy-linux-x86_64-v5.1/scrcpy" --serial ZT322K2PNF
```

The host launches scrcpy with a unique window title, locates that X11 window and wraps it using `QWindow::fromWinId()` plus `QWidget::createWindowContainer()`.

This experiment requires X11. It is not expected to work under a Wayland-only session. The first pass deliberately disables audio and uses the UHID keyboard mode. It does not yet implement the QakeTerm provider, audio controls, screen-off controls or session persistence.

## Test sequence

1. Close any separately running scrcpy instance for the same device.
2. Start this host and click **Start scrcpy**.
3. Confirm that the Android view appears inside the large central area, not in a separate top-level window.
4. Resize the host and verify that the Android view follows the container.
5. Click the Android view and test touch/mouse and keyboard input.
6. Click **Stop scrcpy** and confirm the process and embedded view disappear.

The host logs scrcpy output and its detected X11 window ID to the terminal.
