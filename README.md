<p align="center"><img src="assets/logo.svg" width="128" alt="A screen with a drop of blood in a viewfinder"></p>

# blood-screen

Take pictures of the screen, one monitor, a part of it or a single window. Read the text in them, and find, compare and wait for things. A [Blood](https://github.com/anomalyco/blood) package for Windows 10 and 11, made to go with [`blood-input`](https://github.com/devyo1/blood-input).

```rust
let shot = screen.take(.MainMonitor, .{})?
std.sys.Fs.write("now.png", shot.picture.to_png()?)?
```

## Install

```sh
blood pkg add github:devyo1/blood-screen@v0.1.1 --name screen --caps Clock --allow-ffi
```

## Use

`main` provides the real screen. Other functions list what they use in `needs`.

```rust
pub fn main() fails { screen.Error, std.sys.IoError } {
    provide { std.sys.Host, screen.Native, screen.Screen.Live } {
        let shot = screen.take(.ActiveWindow, .{})?
        std.sys.Fs.write("window.png", shot.picture.to_png()?)?
    }
}
```

### Choose what to see

```rust
screen.take(.Everything, .{})?                              // all monitors
screen.take(.Monitor { index: 1 }, .{ pointer: true })?     // with the mouse pointer
screen.take(.Area { area }, .{ max_side: .Some(1568) })?    // shrunk to fit
if screen.find_window("notepad")? is .Some(window) {
    screen.take(.Window { id: window.id }, .{})?            // even if others cover it
}
```

### Click what you see

A `Shot` knows where it was taken, so places in the picture turn into places on the screen, on any monitor and after shrinking:

```rust
let at = shot.to_screen(120, 48)
let button = screen.Picture.decode(std.sys.Fs.read("button.png")?)?
if shot.find(button, 8)? is .Some(found) { let middle = found.center() }
```

### Read text

Windows' own text reader does the work on your computer, without the network. Provide `screen.Reader.Live` too.

```rust
let shot = screen.take(.ActiveWindow, .{})?
for line in shot.read(.{})? { let _ = dbg(line.text) }
if shot.find_text("Save as", .{})? is .Some(found) { let middle = found.center() }
let done = screen.wait_for_text("Upload finished", .ActiveWindow, .{}, .{}, std.time.millis(30000))?
```

It makes mistakes now and then, so don't trust it alone with amounts or codes. A full monitor takes around half a second; a small area is much faster.

### Wait for it

```rust
let before = screen.take(.ActiveWindow, .{})?
// ... click something ...
let change = screen.wait_for_change(before, .{ min_pixels: 40 }, std.time.millis(5000))?
let ready = screen.wait_until_still(.ActiveWindow, std.time.millis(500), .{}, std.time.millis(10000))?
```

### Work on pictures

`crop`, `shrink_to`, `enlarge`, `cover` (to hide something private), `outline`, `color_at`, `difference`, `find`, `find_all`, `is_blank`, `to_png`, `to_jpeg`.

### Test

```rust
test "the button is found" {
    provide { screen.Fake } {
        screen.FakeControl.paint(button, 70, 80)
        assert screen.take(.MainMonitor, .{})?.find(button, 0)?.is_some()
    }
}
```

## Examples

```sh
blood run examples.selfcheck.main                          # does it work on this computer?
blood run examples.shot.main -- list                       # monitors and windows
blood run examples.shot.main -- window notepad note.png    # a screenshot tool
blood run examples.shot.main -- read active                # the text in the window in front
blood run examples.changes.main                            # say what changes on the screen
```

## Limits

[SITUATIONS.md](SITUATIONS.md) lists every case it handles, how each was checked, and what it doesn't do yet. The main gaps are games in exclusive fullscreen, displays scaled above 100% (untested), and Linux.

## Privacy

Pictures of the screen can hold passwords, messages and other people's details. Take them only when the user expects it, capture as little as you need, and `cover` what shouldn't be kept. This package never saves or sends anything by itself, and it doesn't get around programs that forbid pictures of their windows.

## Development

```sh
blood check && blood lint && blood test
bash tests/live_win.sh    # the real Windows calls; shows small colored windows for a few seconds
```

Set `BLOOD_CC` to `clang.exe` if it isn't on `PATH`.

[MIT](LICENSE)
