# Changelog

## 0.2.0

- Short text that stands alone, such as `OK` on a button, is found far more often: 120 of 128 test labels instead of 57. Reading a full monitor takes about half as long again.
- Lines of text come in reading order: top to bottom, then left to right.

## 0.1.1

- Fixed: programs that installed the package from GitHub on Windows failed to link, with `undefined symbol: IID_IAsyncInfo`.

## 0.1.0

- `take` captures all monitors, one monitor, an area, or a window even when it's covered, with or without the pointer.
- `Screen.window_at` tells which window a click would reach, and `Window.owner` which window a dialog belongs to.
- `Shot` turns places in a picture into places on the screen, also after shrinking.
- `wait_for_change`, `wait_until_still`, `wait_for_picture` and `wait_until_gone`.
- `Shot.read`, `find_text` and `wait_for_text` read text on the screen, offline, with Windows' own reader.
- Pictures can be cut, shrunk, enlarged, covered, outlined, compared, searched, saved as PNG or JPEG, and copied to the clipboard.
- Locked screens and minimized, protected, closed or stuck windows are reported as errors.
- `screen.Fake` replaces all of it in tests.
- Works on Windows 10 and is meant for 11 too.
