# ngui-hey

Sends scripting messages to a running NewGUI application from the command line, in the language of Haiku's `hey`. It
reads and sets the properties of applications, windows and views: a window's title, a slider's value, a text field's
text, a list's selection. Shell scripts can drive an application with it, for demonstrations, workflows or tests from
outside.

The application must contain the library `ngui::remote` and call `ngui::remote::install()`, and it must allow remote
control, which is off unless the application calls
`Application::enable_remote_control()` or is started with `NGUI_REMOTE_CONTROL=1`. Only processes of the same user
can connect, over a local socket; each connection sends a random token that the application writes to a file only the
user can read. `ngui-hey` finds and sends it by itself.

## Build

The workspace builds `ngui-hey` with every preset, for example:

```sh
cmake --workflow --preset ci
build/ci/ngui_hey/ngui-hey --help
```

On its own, the package builds against an installed libngui, and installs into `bin/` of the prefix:

```sh
cmake -S ngui_hey -B build/ngui_hey -G Ninja -DCMAKE_PREFIX_PATH=<prefix>
cmake --build build/ngui_hey
cmake --install build/ngui_hey --prefix <prefix>
```

## Usage

```text
ngui-hey [-s] [-o] <app> <verb> <specifier> [of <specifier>]* [to <value>] [with name=<value> [and name=<value>]*]
ngui-hey -l
```

| Part | Meaning |
|---|---|
| `<app>` | a process id, a signature (`application/x-vnd.ngui-demo`), or the end of one (`ngui-demo`), ignoring case |
| `<verb>` | `do`, `get`, `set`, `count`, `create`, `delete`, `getsuites` |
| `<specifier>` | `[the] <property>` followed by an index (`0`, `-1` from the end, `[0]`, `[-1]`), a range (`[0 to 3]`), or a name (`slider`, `"Settings window"`) |
| `<value>` | `"string"`, an integer, a float, `true`, `false`, or a typed value: `int8(v)`, `int16(v)`, `int32(v)`, `int64(v)`, `bool(v)`, `float(v)`, `double(v)`, `BPoint(x,y)`, `BRect(x0,y0,x1,y1)`, `rgb_color(r,g,b,a)` |
| `-s` | silent: no output, only the exit status |
| `-o` | the result only, without the reply around it, for scripts |
| `-l` | lists the applications that allow remote control: process id and signature |

When several running applications match `<app>`, `ngui-hey` sends the message to one after the other until one
succeeds, as `hey` does.

## Examples

With the demo started as `NGUI_REMOTE_CONTROL=1 ngui-demo` (see [`ngui_demo/README.md`](../ngui_demo/README.md)):

```console
$ ngui-hey -l
2305738	application/x-vnd.ngui-demo
$ ngui-hey ngui-demo get Title of Window 0
Reply BMessage(B_REPLY):
   "result" (B_STRING_TYPE) : "NewGUI"
   "error" (B_INT32_TYPE) : 0 (0x00000000)
$ ngui-hey ngui-demo set Value of View slider of Window NewGUI to 30
$ ngui-hey -o ngui-demo get Value of View slider of Window NewGUI
30
$ ngui-hey -o ngui-demo count Window
1
```

`getsuites` asks a target which properties and commands it knows:

```sh
ngui-hey ngui-demo getsuites of View slider of Window NewGUI
```

## Exit status

| Status | Meaning |
|---|---|
| 0 | the application answered without an error |
| 1 | no application of that name allows remote control, or every one answered with an error |
| 2 | wrong arguments, or a command that does not parse |

## See also

- The scripting protocol and remote control: [feature overview, chapter 20](../docs/feature-overview.md#20-automating-scripting-remote-control-recording).
- The parser is part of the library (`libngui/libngui/remote/details/hey.hpp`); the client is
  `<libngui/remote/remote_control.hpp>`.
- [`ngui-replay`](../ngui_replay/README.md) shows what a recording of input holds.
