# ngui-replay

Shows what a recording of NewGUI holds: the application, its look and languages, the windows at the start, and each
recorded event with its time and fields. Read a recording with it before passing it on, for example as an attachment
to a bug report.

A recording holds a user's input: mouse movements, clicks and key presses, with their times. NewGUI records only on
explicit request: when the application calls `Application::start_recording(file)` after the user has agreed, or when
it is started with `NGUI_RECORD=<file>`. The application needs the library `ngui::remote` for it and calls
`ngui::remote::install()`. Typing into password fields and into views marked with
`View::set_input_private()` is stored masked.

`ngui-replay` does not play a recording back. Tests do that, headless and with a virtual clock, with
`test::Driver::replay()` from the test kit; a bug from the field then becomes a regression test.

## Build

The workspace builds `ngui-replay` with every preset, for example:

```sh
cmake --workflow --preset ci
build/ci/ngui_replay/ngui-replay --help
```

On its own, the package builds against an installed libngui, and installs into `bin/` of the prefix:

```sh
cmake -S ngui_replay -B build/ngui_replay -G Ninja -DCMAKE_PREFIX_PATH=<prefix>
cmake --build build/ngui_replay
cmake --install build/ngui_replay --prefix <prefix>
```

## Usage

```text
ngui-replay --dump <file>
```

To record, start an application with `NGUI_RECORD`, for example the demo (see
[`ngui_demo/README.md`](../ngui_demo/README.md)):

```sh
NGUI_RECORD=demo.rec ngui-demo
ngui-replay --dump demo.rec
```

The fuzz corpus has a small recording to try it on. Its output, shortened:

```console
$ ngui-replay --dump libngui/fuzz/corpus/libngui.remote.recording.fuzz/form
Recording of application/x-vnd.ngui-example-button, look "be", languages de, en
1 window at the start, 8 events:
   window 0: "NewGUI"
     0.000 s  window 0             B_WINDOW_MOVED
      "where" (B_POINT_TYPE) : BPoint(100.0, 100.0)
…
     1.500 s  window 0             B_KEY_DOWN
      "key" (B_INT32_TYPE) : 0 (0x00000000)
      "modifiers" (B_INT32_TYPE) : 0 (0x00000000)
      "bytes" (B_STRING_TYPE) : "a"
      "be:key_repeat" (B_INT32_TYPE) : 0 (0x00000000)
     2.000 s  window 0             B_KEY_DOWN  (masked)
      "key" (B_INT32_TYPE) : 0 (0x00000000)
      "modifiers" (B_INT32_TYPE) : 0 (0x00000000)
      "bytes" (B_STRING_TYPE) : "•"
…
     3.000 s  window 0, popup 0    B_MOUSE_DOWN
…
     4.000 s  application          B_QUIT_REQUESTED
```

Each event shows its time since the start, where it went (the application, a window, or a popup of a window), its
message, and `(masked)` where typing was masked; the message's fields follow, indented.

## Exit status

| Status | Meaning |
|---|---|
| 0 | the recording was shown |
| 1 | the file cannot be read or is no recording |
| 2 | wrong arguments |

## See also

- Recording and replay: [feature overview, section 20.4](../docs/feature-overview.md#204-recording-and-replaying-input), and
  `<libngui/remote/recording.hpp>`.
- [`ngui-hey`](../ngui_hey/README.md) scripts a running application from the command line.
