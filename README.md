# desktop_lyrics

[![pub package](https://img.shields.io/pub/v/desktop_lyrics.svg)](https://pub.dev/packages/desktop_lyrics)
[![Powered by Codex](https://img.shields.io/badge/Powered%20by-Codex-0A84FF?logo=openai&logoColor=white)](https://openai.com)
[![Gemini](https://img.shields.io/badge/Gemini-1A73E8?logo=google&logoColor=white)](https://gemini.google.com)

Desktop floating lyrics overlay plugin for Flutter.

[中文文档](README_zh.md)

## Features

- Floating top-most lyrics window for desktop.
- Long lyric lines scroll horizontally instead of being clipped at the overlay edges.
- Supports static line rendering, token/timeline karaoke progress, and an optional
  translation/second line on Windows, Linux and macOS.
- Runtime style configuration (font, alignment, stroke, shadow, gradient, background).
- Hover-revealed background mask with an automatic black outline that fades in
  when the mask is hidden, keeping lyrics readable on light wallpapers.
- Resident overlay window that survives empty lines; empty lines become
  click-through instead of hiding or rebuilding the window.
- Overlay interaction controls (enable/disable, click-through, drag, double-click reset).
- Layout controls (width, fixed/auto height, custom position, target monitor).
- Position persistence through `getPosition()` and `layout.overlayX/overlayY/monitorName`.
- Per-monitor DPI scaling on Windows; Linux (GTK) and macOS (Retina) scaling is
  handled by the platform toolkit.

## Platform Support

- Windows: full support (DPI, per-token highlight, translation line, position).
- Linux: full support (per-token highlight, translation line, position persistence).
  - Wayland: click-through and programmatic window positioning are limited by the
    compositor, so custom positions may not restore.
- macOS: full support (per-token highlight, translation line, position persistence).

## Quick Start

```dart
import 'package:desktop_lyrics/desktop_lyrics.dart';

final lyrics = DesktopLyrics();
// Default: disabled. You must enable explicitly before showing overlay.

void onLyricsChanged() {
  final enabled = lyrics.state.interaction.enabled;
  // update UI with state fields
}

lyrics.addListener(onLyricsChanged);

await lyrics.apply(
  lyrics.state.copyWith(
    interaction: lyrics.state.interaction.copyWith(
      enabled: true,
      clickThrough: false,
    ),
    text: lyrics.state.text.copyWith(fontSize: 34),
    background: lyrics.state.background.copyWith(opacity: 0.93),
    layout: lyrics.state.layout.copyWith(overlayWidth: 980),
  ),
);

await lyrics.render(
  const DesktopLyricsFrame.line(
    currentLine: 'Never gonna give you up',
    lineProgress: 1.0,
  ),
);

lyrics.removeListener(onLyricsChanged);
lyrics.dispose();
```

## Karaoke Frames

Use `DesktopLyricsFrame.fromTimedTokens`:

```dart
final frame = DesktopLyricsFrame.fromTimedTokens(
  tokens: const [
    DesktopLyricsTokenTiming(text: 'Never ', duration: Duration(milliseconds: 700)),
    DesktopLyricsTokenTiming(text: 'gonna ', duration: Duration(milliseconds: 600)),
    DesktopLyricsTokenTiming(text: 'give ', duration: Duration(milliseconds: 500)),
    DesktopLyricsTokenTiming(text: 'you up', duration: Duration(milliseconds: 700)),
  ],
  lineProgress: 0.45,
);
await lyrics.render(frame);
```

Or use timeline tokens:

```dart
final frame = DesktopLyricsFrame.fromKaraokeTimeline(
  position: position,
  tokens: const [
    DesktopLyricsTimelineToken(
      text: 'Ne',
      start: Duration.zero,
      end: Duration(milliseconds: 250),
    ),
    DesktopLyricsTimelineToken(
      text: 'ver ',
      start: Duration(milliseconds: 250),
      end: Duration(milliseconds: 700),
    ),
  ],
);
await lyrics.render(frame);
```

## Translation Line

`DesktopLyricsFrame.translation` is rendered as a smaller second line. Set
`DesktopLyricsTextConfig.translationFontSize` to override the default (55% of the
main font size):

```dart
await lyrics.render(
  const DesktopLyricsFrame.line(
    currentLine: 'Never gonna give you up',
    translation: '永远不会放弃你',
    lineProgress: 0.4,
  ),
);
```

## Position Persistence

`getPosition()` returns the logical position relative to the current monitor's
work area; pass it back through `layout.overlayX / overlayY / monitorName` on the
next launch. `monitorName` is platform-specific (Windows device name, Linux
connector/model, macOS screen name) and should be treated as opaque:

```dart
final position = await lyrics.getPosition();
// Persist position.x / position.y / position.monitorName.

await lyrics.apply(
  lyrics.state.copyWith(
    layout: lyrics.state.layout.copyWith(
      overlayX: position?.x,
      overlayY: position?.y,
      monitorName: position?.monitorName,
    ),
  ),
);
```

## API Summary

- `DesktopLyrics.apply(DesktopLyricsConfig config)`
- `DesktopLyrics.state` (single read entry)
- `DesktopLyrics.render(DesktopLyricsFrame frame)`
- `DesktopLyrics.hide()` (disable without disposing)
- `DesktopLyrics.getPosition()` (read the current position)
- `DesktopLyrics.addListener(...)` / `removeListener(...)`
- `DesktopLyrics.dispose()`

## Publish (Tag + Trusted Publisher)

1. Ensure `pubspec.yaml` version matches your target tag version.
2. Create and push tag:
   - `git tag v0.0.1`
   - `git push origin v0.0.1`
3. The `desktop_lyrics_publish` workflow will run and publish automatically.

Trusted Publisher setup (one-time on pub.dev):

1. Go to package admin page on pub.dev.
2. Add trusted publisher for GitHub repository `587626/desktop_lyrics`.
3. Keep workflow permission `id-token: write` (already configured in `publish.yml`).

## Notes

- Default visibility is `enabled: false`. Call `apply(...)` with
  `interaction.enabled: true` before expecting overlay display.
- `apply` / `render` after `dispose` are ignored; identical frames are deduplicated.
- Linux: Wayland compositors do not allow applications to place windows at arbitrary
  screen coordinates, so `overlayX/overlayY` and drag-position restore are X11-first.
  Global pointer polling may also be unavailable there, in which case the hover
  background is not shown.
