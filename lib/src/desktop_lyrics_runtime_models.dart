part of '../desktop_lyrics.dart';

/// Complete configuration object for desktop lyrics overlay.
@immutable
class DesktopLyricsConfig {
  /// Creates full overlay configuration.
  const DesktopLyricsConfig({
    required this.interaction,
    required this.text,
    this.background = const DesktopLyricsBackgroundConfig(),
    this.gradient = const DesktopLyricsGradientConfig(),
    this.layout = const DesktopLyricsLayoutConfig(),
  });

  final DesktopLyricsInteractionConfig interaction;
  final DesktopLyricsTextConfig text;
  final DesktopLyricsBackgroundConfig background;
  final DesktopLyricsGradientConfig gradient;
  final DesktopLyricsLayoutConfig layout;

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is DesktopLyricsConfig &&
          interaction == other.interaction &&
          text == other.text &&
          background == other.background &&
          gradient == other.gradient &&
          layout == other.layout;

  @override
  int get hashCode =>
      Object.hash(interaction, text, background, gradient, layout);

  /// Returns a copy with selective overrides.
  DesktopLyricsConfig copyWith({
    DesktopLyricsInteractionConfig? interaction,
    DesktopLyricsTextConfig? text,
    DesktopLyricsBackgroundConfig? background,
    DesktopLyricsGradientConfig? gradient,
    DesktopLyricsLayoutConfig? layout,
  }) {
    return DesktopLyricsConfig(
      interaction: interaction ?? this.interaction,
      text: text ?? this.text,
      background: background ?? this.background,
      gradient: gradient ?? this.gradient,
      layout: layout ?? this.layout,
    );
  }
}

/// Read-only snapshot of current runtime state.
@immutable
class DesktopLyricsStateSnapshot {
  /// Creates a state snapshot.
  const DesktopLyricsStateSnapshot({
    required this.interaction,
    required this.text,
    required this.background,
    required this.gradient,
    required this.layout,
  });

  final DesktopLyricsInteractionConfig interaction;
  final DesktopLyricsTextConfig text;
  final DesktopLyricsBackgroundConfig background;
  final DesktopLyricsGradientConfig gradient;
  final DesktopLyricsLayoutConfig layout;

  /// Converts current snapshot into a full config object.
  DesktopLyricsConfig toConfig() {
    return DesktopLyricsConfig(
      interaction: interaction,
      text: text,
      background: background,
      gradient: gradient,
      layout: layout,
    );
  }

  /// Creates a config from this snapshot with selective overrides.
  DesktopLyricsConfig copyWith({
    DesktopLyricsInteractionConfig? interaction,
    DesktopLyricsTextConfig? text,
    DesktopLyricsBackgroundConfig? background,
    DesktopLyricsGradientConfig? gradient,
    DesktopLyricsLayoutConfig? layout,
  }) {
    return toConfig().copyWith(
      interaction: interaction,
      text: text,
      background: background,
      gradient: gradient,
      layout: layout,
    );
  }

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is DesktopLyricsStateSnapshot &&
          interaction == other.interaction &&
          text == other.text &&
          background == other.background &&
          gradient == other.gradient &&
          layout == other.layout;

  @override
  int get hashCode =>
      Object.hash(interaction, text, background, gradient, layout);
}

/// 覆盖层当前所在位置（逻辑像素，相对目标显示器工作区左上角）。
@immutable
class DesktopLyricsOverlayPosition {
  /// 创建位置快照。
  const DesktopLyricsOverlayPosition({
    required this.x,
    required this.y,
    required this.monitorName,
    required this.hasCustomPosition,
  });

  /// 相对显示器工作区左上角的横坐标。
  final double x;

  /// 相对显示器工作区左上角的纵坐标。
  final double y;

  /// 显示器设备名，例如 `\\.\DISPLAY2`。
  final String monitorName;

  /// 用户是否手动拖动过；为 false 时表示当前是默认底部居中位置。
  final bool hasCustomPosition;

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is DesktopLyricsOverlayPosition &&
          x == other.x &&
          y == other.y &&
          monitorName == other.monitorName &&
          hasCustomPosition == other.hasCustomPosition;

  @override
  int get hashCode => Object.hash(x, y, monitorName, hasCustomPosition);
}
