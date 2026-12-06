# desktop_lyrics

[![pub package](https://img.shields.io/pub/v/desktop_lyrics.svg)](https://pub.dev/packages/desktop_lyrics)
[![Powered by Codex](https://img.shields.io/badge/Powered%20by-Codex-0A84FF?logo=openai&logoColor=white)](https://openai.com)
[![Gemini](https://img.shields.io/badge/Gemini-1A73E8?logo=google&logoColor=white)](https://gemini.google.com)

Flutter 桌面悬浮歌词插件。

[English README](README.md)

## 功能特性

- 桌面置顶悬浮歌词窗口。
- 支持静态单行歌词与**逐 token/逐字**卡拉 OK 进度渲染（Windows）。
- 支持翻译/第二行（Windows）。
- 支持运行时样式配置（字体、对齐、描边、阴影、渐变、背景）。
- 支持交互控制（启用/禁用、点击穿透、拖动、双击复位）。
- 支持布局控制（宽度、固定/自动高度、自定义位置、目标显示器）。
- 支持按显示器 DPI 缩放（Windows）。

## 平台支持

- Windows：完整支持（DPI、逐 token、翻译行、位置）。
- Linux：已支持（行级进度；token/翻译行会退化为整行进度）。
  - Wayland：由于技术原因，暂不支持点击穿透。
- macOS：已支持（行级进度；token/翻译行会退化为整行进度）。

## 快速开始

```dart
import 'package:desktop_lyrics/desktop_lyrics.dart';

final lyrics = DesktopLyrics();
// 默认 disabled，需要先 apply(enabled: true) 才会显示悬浮歌词。

void onLyricsChanged() {
  final enabled = lyrics.state.interaction.enabled;
  // 使用 state 字段更新 UI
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

## 卡拉 OK 帧构建

使用 `DesktopLyricsFrame.fromTimedTokens`：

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

或使用时间轴 token：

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

## 翻译行

`DesktopLyricsFrame` 的 `translation` 会作为第二行显示（Windows）：

```dart
await lyrics.render(
  const DesktopLyricsFrame.line(
    currentLine: 'Never gonna give you up',
    translation: '永远不会放弃你',
    lineProgress: 0.4,
  ),
);
```

## 位置持久化

`getPosition()` 返回相对当前显示器工作区的逻辑坐标；App 侧保存后，下次通过
`layout.overlayX / overlayY / monitorName` 还原：

```dart
final position = await lyrics.getPosition();
// 保存 position.x / position.y / position.monitorName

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

## API 摘要

- `DesktopLyrics.apply(DesktopLyricsConfig config)`
- `DesktopLyrics.state`（单一读取入口）
- `DesktopLyrics.render(DesktopLyricsFrame frame)`
- `DesktopLyrics.hide()`（关闭但保留控制器）
- `DesktopLyrics.getPosition()`（读取当前位置）
- `DesktopLyrics.addListener(...)` / `removeListener(...)`
- `DesktopLyrics.dispose()`

## 说明

- 默认可见状态是 `enabled: false`。显示前请先 `apply(...)` 并设置 `interaction.enabled: true`。
- `dispose()` 之后再调用 `apply` / `render` 会被忽略；同一帧重复 `render` 会自动去重。
- Linux 已知问题：悬浮窗不会自动跟随系统缩放或分辨率变化（X11 与 Wayland 都可能出现）。
