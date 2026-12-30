# Situations

Every case this package was designed around, and what it does. "Live" means `tests/live_win.c` checks it on a real screen; "fake" means the Blood tests check it.

## What to look at

| Situation | What happens | Checked |
|---|---|---|
| One monitor, all of them, or the one with the pointer | `.MainMonitor`, `.Monitor`, `.Everything`, `.PointerMonitor` | live, fake |
| Monitors left of or above the main one | Their coordinates are negative, and work everywhere | live, fake |
| Monitors that don't line up | `.Everything` is black where there is no monitor | fake |
| Part of the screen | `.Area` | live, fake |
| An area partly past the edge | Trimmed; `shot.area` says what you got | fake |
| An area on no monitor | `OffScreen` | live, fake |
| A window covered by others | `.Window` shows it whole | live |
| What a person sees where a window is | `.WindowOnScreen` | fake |
| Windows' invisible borders | Left out, so places in the picture match the screen | live |
| Tiny text | `picture.crop(...)`, then `enlarge(4)` | fake |

## What can go wrong

| Situation | What happens | Checked |
|---|---|---|
| Minimized window | `Minimized`, not a black picture | live, fake |
| Window closes meanwhile | `NoWindow` | live, fake |
| Window is resized while being captured | Tried again with the new size, up to 10 times | the size check: live |
| Program is stuck | `NotResponding` within about 2 seconds, not a hang | live |
| Program forbids pictures (password managers, some video) | `Protected`. It is black or missing in pictures of the screen; `window.protected` tells you | live, fake |
| Computer locked, or asking for administrator permission | `Blocked` | live, with another desktop standing in for the lock screen |
| A picture that comes out all one color | `picture.is_blank()` | fake |
| No monitor | `Blocked` | fake |

## Acting on what you see

| Situation | What happens | Checked |
|---|---|---|
| Click on something found in a picture | `shot.to_screen(x, y)`; `shot.find` already gives screen places | fake |
| Picture shrunk to save space or AI tokens | `max_side`; `to_screen` still gives the right place | fake |
| Did my click do anything? | Take a shot, click, `wait_for_change(before, ...)`. Nothing is missed in between | fake |
| Wait for a page or menu to settle | `wait_until_still` | fake |
| Wait for a button, or for a loading sign to go | `wait_for_picture`, `wait_until_gone` | fake |
| Blinking cursors and small noise | `min_pixels` and `tolerance` | fake |
| The same button in several places | `find_all` | fake |
| Pointer in the way, or wanted | Left out unless `pointer: true` | live |

## Reading text

| Situation | What happens | Checked |
|---|---|---|
| Read a window, area or monitor | `shot.read(.{})`, on this computer and offline | live, fake |
| Click a button by its name | `shot.find_text("Save", .{})`, then its `center()` | fake; tried on a real window |
| Wait for a message | `wait_for_text`; it reads again only when something changed | fake; tried on a real window |
| Dark mode | Read as well as light | live |
| Small letters | Enlarged 3 times first. In a test with three fonts, that got 89% of words exactly right at 11 pixels and 94% at 12 | measured once |
| Short text alone, such as `OK` on a button | Windows' reader skips more than half of these, so what it missed is read again, repeated in a line. That found 120 of 128 button labels in fonts and words it wasn't tuned on, up from 57 | measured once, fake |
| Letters that look alike, such as `0` and `O` | Count as the same if there is no better match | fake |
| `Save` next to `Saved` and `Save as` | `Saved` doesn't match. `Save as` does, so look at all of `find_text` when it matters | fake |
| A language that isn't installed | `NoLanguage`; `Reader.languages()` lists the ones that are | live, fake |
| Two columns side by side | May come out as one line. Capture a smaller area | not checked |

## Sharing it

| Situation | What happens | Checked |
|---|---|---|
| Sharp text or small files | `to_png`, `to_jpeg(quality)` | fake |
| Paste into another program | `Clipboard.write` | live |
| Something private in the picture | `picture.cover(rect, color)` before saving or sending | fake |
| Point something out | `picture.outline(rect, color, 3)` | fake |

## Not handled yet

- **Display scaling above 100%.** The code asks Windows for physical pixels, but it has only run on monitors at 100%. A window of an old program that Windows itself enlarges may come out small in `.Window`; `.WindowOnScreen` avoids that.
- **Games in exclusive fullscreen.** They can come out black. Borderless windowed mode should work. Fixing it needs a second way of capturing (DXGI desktop duplication).
- **Video or many pictures a second.** One monitor takes about 30 to 40 ms here.
- **Knowing what is a button.** Text is found wherever it is, whether or not it can be clicked. Asking programs for their controls (UI Automation) would be a separate piece.
- **Finding a picture at another size.** `find` compares pixels.
- **HDR monitors** haven't been tried.
- **Linux and macOS.** Every call fails with `Unsupported`; the fakes work.
