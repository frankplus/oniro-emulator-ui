# Oniro emulator window

The window of the Oniro emulator: a device body around the guest's screen, with
its buttons and a toolbar. It shows the picture of QEMU's VNC server and sends
the input back, so it works with an unmodified QEMU.

    oniro-emulator-ui --port 5901 [--skin watch|phone] [--screen 720x1440] [--title TEXT] [--zoom N]

The emulator's `run.sh` starts it when it is in `ui/<system>-<cpu>/` beside the images.

| Input | Guest |
|---|---|
| Left button on the screen | Touch |
| Wheel, arrow keys, or dragging the crown | Turn the crown (watch) |
| Click on the crown, middle button, Home key | Press the crown (watch) |
| Home key, toolbar | Home (phone) |
| Lower button of the watch, right button, Esc | Back |
| Side keys of the phone | Power, volume |
| Toolbar | Close, minimise, power, volume, rotate (phone), screenshot (Pictures folder), size |
| Ctrl or Cmd with + - S Q, Left, Right | Larger, smaller, screenshot, close, rotate left, rotate right |
| Other keys | Typed into the guest |
| Drag the body | Move the window |

## Rotation

The guest's screen keeps its shape; the window turns the body and the picture,
and tells the guest which side is up: it holds the middle button and turns the
wheel down by the number of quarter turns to the left (4 for upright). The
guest's `emulator_touch` (device_soc_oniro) passes that to its virtual
accelerometer. Apps that allow it, such as Photos, then rotate as on a phone.

## Build

C++17 and SDL 3.4, which is linked in. Linux and Windows, both in containers:

    docker/build.sh PATH_TO_SDL_SOURCE      # results in dist/

Elsewhere (macOS has not been tried yet): `cmake -B build && cmake --build build`.

## Skins

`skins/<name>/layout.txt` places the images, the buttons and the screen (a
`circle` or a `rect`). A `frame` stretches between its corners to fit the shape
of the guest's screen (`--screen`); the phone has one, the watch has one size.
What follows the line `toolbar` stays upright when the device turns.
The bodies are drawn in `tools/<name>-skin.html`, with the toolbar in
`tools/common.js`; `node tools/render-skin.mjs CHROME <name>` renders them again.

## Licence

Apache-2.0, see [LICENSE](LICENSE). The binaries contain [SDL](https://libsdl.org)
(zlib licence).
