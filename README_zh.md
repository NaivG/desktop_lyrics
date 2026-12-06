# desktop_lyrics

[![pub package](https://img.shields.io/pub/v/desktop_lyrics.svg)](https://pub.dev/packages/desktop_lyrics)
[![Powered by Codex](https://img.shields.io/badge/Powered%20by-Codex-0A84FF?logo=openai&logoColor=white)](https://openai.com)
[![Gemini](https://img.shields.io/badge/Gemini-1A73E8?logo=google&logoColor=white)](https://gemini.google.com)

Flutter 桌面悬浮歌词插件。

[English README](README.md)

## 功能特性

- 桌面置顶悬浮歌词窗口。
- 歌词超过覆盖层宽度时自动横向滚动，不再被窗口两侧截断。
- 支持静态单行歌词与**逐 token/逐字**卡拉 OK 进度渲染（Windows / Linux / macOS）。
- 支持翻译/第二行（Windows / Linux / macOS）。
- 支持运行时样式配置（字体、对齐、描边、阴影、渐变、背景）。
- 悬停时显示背景遮罩，遮罩隐藏时自动淡入黑色文字描边，保证浅色壁纸下的可读性。
- 覆盖层窗口常驻，空歌词时自动点击穿透而不是隐藏重建窗口。
- 支持交互控制（启用/禁用、点击穿透、拖动、双击复位）。
- 支持布局控制（宽度、固定/自动高度、自定义位置、目标显示器）。
- 支持通过 `getPosition()` 与 `layout.overlayX/overlayY/monitorName` 持久化位置。
- Windows 支持按显示器 DPI 缩放；Linux（GTK）与 macOS（Retina）由平台工具包处理缩放。

## 平台支持

- Windows：完整支持（DPI、逐 token、翻译行、位置）。
- Linux：完整支持（逐 token、翻译行、位置持久化）。
  - Wayland：受合成器限制，点击穿透与程序化窗口定位不可用，自定义位置可能无法还原；
    全局指针查询也可能不可用，此时悬停背景不会显示。
- macOS：完整支持（逐 token、翻译行、位置持久化）。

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

`DesktopLyricsFrame` 的 `translation` 会作为第二行显示。可通过
`DesktopLyricsTextConfig.translationFontSize` 覆盖默认字号（主字号的 55%）：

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
`layout.overlayX / overlayY / monitorName` 还原。`monitorName` 的格式由平台决定
（Windows 设备名、Linux 连接器/型号、macOS 屏幕名），应当当作不透明字符串保存：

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
- Linux：Wayland 合成器不允许应用把窗口放到任意屏幕坐标，`overlayX/overlayY`
  与拖动位置还原以 X11 为主；全局指针查询也可能不可用，此时悬停背景不会显示。
