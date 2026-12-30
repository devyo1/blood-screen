# blood-screen for coding agents

`screen` is a Blood package that takes pictures of the screen on Windows and looks at them. It can't click or type; that's [`input`](https://github.com/devyo1/blood-input). Window ids are the same in both. `Rect`, `Point` and `Picture` are separate types with the same fields and meaning.

## Which call to use

| Want | Call | `needs` |
|---|---|---|
| A picture of a monitor, area or window | `screen.take(target, options)?` | `Screen` |
| Monitors and windows | `screen.Screen.monitors()?`, `screen.Screen.windows()?`, `screen.find_window("text")?` | `Screen` |
| Where to click for a pixel | `shot.to_screen(x, y)` | none |
| Find a button by its text | `shot.find_text("Save", .{})?`, or wait: `screen.wait_for_text("Save", target, .{}, .{}, timeout)?` | `Reader`; to wait also `Screen`, `std.sys.Clock` |
| All the text, with places | `shot.read(.{})?`, then `screen.find_text(lines, "text")?` for every match | `Reader` |
| Find a button by its picture | `shot.find(picture, 8)?`, or wait: `screen.wait_for_picture(picture, target, .{}, timeout)?` | `Screen`, `std.sys.Clock` to wait |
| See whether an action did something | `screen.wait_for_change(before, .{}, timeout)?` | `Screen`, `std.sys.Clock` |
| Wait for loading to finish | `screen.wait_until_still(target, still_for, .{}, timeout)?` or `screen.wait_until_gone(...)` | `Screen`, `std.sys.Clock` |
| A picture small enough for an AI model | `.{ max_side: .Some(1568) }`, then `to_png` or `to_jpeg` | `Screen` |
| Look closer | `shot.picture.crop(rect)?.enlarge(4)?` | none |
| Put it on the clipboard | `screen.Clipboard.write(shot.picture)?` | `Clipboard` |

Provide `screen.Native` and `screen.Screen.Live` (and `screen.Reader.Live`, `screen.Clipboard.Live`) in `main`, and `screen.Fake` alone in tests.

## Mistakes to avoid

- **Taking `before` after the click.** Take it first, or a fast change is missed.
- **Clicking on a covered window.** `.Window` shows windows that others cover. Focus the window with `input` before clicking a place found that way.
- **Finding in a shrunk shot.** `shot.find` refuses. Shrink what you show; search the full size.
- **Cutting the picture to find from a JPEG.** Use PNG, which keeps exact pixels.
- **Assuming a black picture is a bug.** Check `is_blank()` and `window.protected`.
- **Clicking the first match.** `find_text("Save")` also matches the first word of `Save as`. If both may be there, look at every match and its line.
- **Trusting what was read.** Digits and lookalike letters can be wrong. Compare important values another way.
- **Reading a shrunk shot.** Small letters are lost. Read the full size, and a smaller area if it must be fast.
- **Endless waits.** Every `wait_` function returns `.None` or false when time is up. Handle it.

## Changing this package

| File | Holds |
|---|---|
| `screen.blood` | Errors, rectangles, the `Screen` and `Clipboard` services |
| `shot.blood` | `take`, `Target`, `Shot` and its coordinates |
| `picture.blood` | Everything that only needs pixels |
| `text.blood` | Reading and finding text, and the `Reader` service |
| `labels.blood` | The second look for short text that Windows' reader skips |
| `wait.blood` | The `wait_` functions |
| `live.blood`, `native/` | Windows. One C file per system behind `blood_screen.h` |
| `fake.blood` | Layers for tests |

Before finishing, run `blood check && blood lint && blood test`, and `bash tests/live_win.sh` if `native/` changed. Tell the user first: it shows small windows for a few seconds. A new situation goes in `SITUATIONS.md` with how it was checked; say so if it wasn't.
