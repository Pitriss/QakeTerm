# QakeTerm

QakeTerm is a standalone Qt 6 terminal workspace manager with persistent sessions and pluggable terminal providers.

The application must remain useful without KDE Frameworks. Plasma integration is optional; the core UI, workspace model, session manager, monitoring and configuration are desktop-independent.

## Project status

**Bootstrap stage.** This repository starts with the project skeleton and design decisions. Terminal backends, persistent PTY recovery and desktop integration are not implemented yet.

## Terminal providers

| Provider | Mode | Role |
| --- | --- | --- |
| [QTermWidget](https://github.com/lxqt/qtermwidget) | Embedded Qt widget | Default embedded terminal |
| Konsole KPart | Embedded KDE component | Optional backend, loaded only when available |
| [kitty](https://github.com/kovidgoyal/kitty) | External process/provider | Experimental integration through kitty Remote Control |

The core must not depend on a particular terminal engine. kitty is an external provider, not an embedded QWidget.

## Main goals

- Qt 6 Widgets application with no mandatory KDE Frameworks dependency.
- Optional Plasma 6 integration through D-Bus, global shortcuts, notifications and desktop-specific window behavior.
- Session/workspace persistence and recovery after a GUI crash.
- Session runtime independent of the GUI and terminal renderer.
- Tab bar placement: left, bottom or right.
- Rename tabs using F2, double-click or the context menu.
- Lock tabs against accidental close, including close actions and Ctrl+D/EOF where the provider can enforce it.
- Separate read-only mode.
- CPU and RAM tooltip based on the complete session process tree.
- Theme support that respects the active Qt desktop style; terminal color schemes remain provider-specific.
- Optional split views, workspaces, templates and activity notifications.

## Session recovery constraint

Restoring tab metadata is not the same as preserving a running process. QakeTerm must not claim crash-safe sessions until a persistent PTY/session runtime has been demonstrated.

The first technical proof of concept must verify:

1. A shell and foreground process can outlive the GUI.
2. A restarted GUI can reconnect to the same PTY.
3. Input, output, resize and scrollback work after reconnect.
4. Killing the GUI does not silently restart or replay the last command.

The choice between a dedicated PTY broker and an existing session manager remains open until this proof is complete.

## Build

The initial skeleton requires Qt 6 Widgets and CMake.

```sh
cmake -S . -B .tmp/build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build .tmp/build
ctest --test-dir .tmp/build --output-on-failure
```

## Development targets

- Primary development platform: Debian 13 (Trixie), Qt 6.
- Plasma 6 integration is optional.
- X11 is the initial desktop integration validation target; Wayland behavior requires separate validation.
- The core application must not depend on systemd.

See [`.ai/README.md`](.ai/README.md) for project instructions and [`.ai/ARCHITECTURE.md`](.ai/ARCHITECTURE.md) for architecture and open technical questions.

## License

QakeTerm is released under the WTFPL, version 2. See [LICENSE](LICENSE).
