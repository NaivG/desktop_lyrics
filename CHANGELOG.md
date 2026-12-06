## Unreleased

* All platforms: lyric lines wider than the overlay now scroll horizontally
  (ping-pong with pauses at both ends) instead of being clipped at the window
  edges. Karaoke highlighting and the translation line move with the text.
* All platforms: the overlay window now stays resident between lines. The
  background mask appears only while hovering and empty lines become
  click-through instead of hiding the window.
* All platforms: an automatic black text stroke fades in as the hover background
  mask fades out, keeping lyrics readable on light wallpapers.

## 0.1.0

* Windows: per-monitor DPI scaling for window size, font size, padding, stroke and radius.
* Windows: real per-token karaoke highlighting. Token progress is sent over the
  channel and the native renderer clips each token instead of flattening the line
  into a single sweep.
* Windows: optional translation / second line (`DesktopLyricsFrame.translation`).
* Windows: custom overlay position (`layout.overlayX/overlayY/monitorName`) and
  `DesktopLyrics.getPosition()` so the host can persist drag position; dragging
  updates the reported logical position.
* Windows: auto-height resize moved back into the paint path with a re-entrancy
  guard, avoiding the crash caused by resizing inside the platform-channel callback.
* Windows: no longer re-asserts `HWND_TOPMOST` or repaints twice on every frame.
* Linux: per-token karaoke highlighting via Pango token boundaries, translation /
  second line, custom position (`overlayX/overlayY/monitorName`) and
  `getPosition()`. Auto height now accounts for the translation line.
* macOS: per-token karaoke highlighting via CoreText token offsets, translation /
  second line, custom position across screens and `getPosition()`.
* Dart: `apply`/`render` are ignored after `dispose`, identical frames are
  deduplicated, and `hide()` is available for disabling without disposing.

## 0.0.8

* Fixed Windows karaoke progress clip alignment: the highlight clip was sized against the full overlay text rect, but centered/aligned text only occupies part of it, so the line lit up fully before `lineProgress` reached 1.0. The clip is now narrowed to the measured text bounds (via `IDWriteTextLayout`), so the sweep boundary tracks the vocal precisely.

## 0.0.7

* Split core Dart models and controller code into focused source files.
* Split Windows and Linux native rendering into dedicated renderer and resource units.
* Fixed Windows CMake after the native source split.
* Fixed desktop lyrics slider state sync and background opacity rendering.
* Centered desktop lyrics text by default and fixed default alignment behavior.
* Fixed macOS opacity clamping to allow fully transparent values.
* Resolved Linux overlay build warnings.

## 0.0.6

* Added macOS native implementation with AppKit overlay window support.
* Added macOS example host project and XCTest coverage.
* Added an extra Windows native unit test for `updateLyricFrame`.

## 0.0.5

* Refactored `DesktopLyrics` to default to a shared singleton instance.
* Prevented state split between `apply` and `render` when called from different app layers.
* Added singleton lifecycle tests (`same instance`, `dispose -> recreate`, `shared state across references`).

## 0.0.4

* Changed default visibility to disabled (`enabled: false`) to avoid showing overlay during app startup.
* Aligned Windows/Linux native default `enabled` behavior with Dart-side default.
* Updated README usage notes for explicit enable flow.
* Added tests for default disabled state and adjusted toggle tests.

## 0.0.3

* Added GitHub Actions tag-based publish workflow for pub.dev.
* Added public API dartdoc comments to improve pub.dev documentation score.
* Updated README with Trusted Publisher + tag release instructions.

## 0.0.1

* Initial desktop floating lyrics implementation (Windows/Linux).
* Added public Dart API:
  * `DesktopLyricsFrame`
  * `DesktopLyricsConfig`
  * `DesktopLyrics.apply`
  * `DesktopLyrics.state` (read-only, single state entry)
  * `DesktopLyrics.render`
  * `DesktopLyrics.dispose`
* Added desktop overlay behavior:
  * top-most transparent layered window
  * click-through toggle
  * drag and double-click reset position
  * text/shadow/stroke style controls
