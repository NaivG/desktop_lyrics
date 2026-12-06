part of '../desktop_lyrics.dart';

/// Interaction options for the overlay window.
@immutable
class DesktopLyricsInteractionConfig {
  /// Creates interaction configuration.
  const DesktopLyricsInteractionConfig({
    required this.enabled,
    required this.clickThrough,
  });

  final bool enabled;
  final bool clickThrough;

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is DesktopLyricsInteractionConfig &&
          enabled == other.enabled &&
          clickThrough == other.clickThrough;

  @override
  int get hashCode => Object.hash(enabled, clickThrough);

  /// Returns a copy with selective overrides.
  DesktopLyricsInteractionConfig copyWith({bool? enabled, bool? clickThrough}) {
    return DesktopLyricsInteractionConfig(
      enabled: enabled ?? this.enabled,
      clickThrough: clickThrough ?? this.clickThrough,
    );
  }
}

/// Text style configuration for lyrics content.
@immutable
class DesktopLyricsTextConfig {
  /// Creates text style configuration.
  const DesktopLyricsTextConfig({
    required this.fontSize,
    this.textColor,
    this.shadowColor,
    this.strokeColor,
    this.strokeWidth,
    this.fontFamily,
    this.textAlign,
    this.fontWeight,
    this.translationFontSize,
  });

  final double fontSize;
  final Color? textColor;
  final Color? shadowColor;
  final Color? strokeColor;
  final double? strokeWidth;
  final String? fontFamily;
  final TextAlign? textAlign;
  final FontWeight? fontWeight;

  /// 翻译行的字号。为空时由原生端取主歌词字号的 0.55 倍。
  final double? translationFontSize;

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is DesktopLyricsTextConfig &&
          fontSize == other.fontSize &&
          textColor == other.textColor &&
          shadowColor == other.shadowColor &&
          strokeColor == other.strokeColor &&
          strokeWidth == other.strokeWidth &&
          fontFamily == other.fontFamily &&
          textAlign == other.textAlign &&
          fontWeight == other.fontWeight &&
          translationFontSize == other.translationFontSize;

  @override
  int get hashCode => Object.hash(
        fontSize,
        textColor,
        shadowColor,
        strokeColor,
        strokeWidth,
        fontFamily,
        textAlign,
        fontWeight,
        translationFontSize,
      );

  /// Returns a copy with selective overrides.
  DesktopLyricsTextConfig copyWith({
    double? fontSize,
    Color? textColor,
    Color? shadowColor,
    Color? strokeColor,
    double? strokeWidth,
    String? fontFamily,
    TextAlign? textAlign,
    FontWeight? fontWeight,
    double? translationFontSize,
  }) {
    return DesktopLyricsTextConfig(
      fontSize: fontSize ?? this.fontSize,
      textColor: textColor ?? this.textColor,
      shadowColor: shadowColor ?? this.shadowColor,
      strokeColor: strokeColor ?? this.strokeColor,
      strokeWidth: strokeWidth ?? this.strokeWidth,
      fontFamily: fontFamily ?? this.fontFamily,
      textAlign: textAlign ?? this.textAlign,
      fontWeight: fontWeight ?? this.fontWeight,
      translationFontSize: translationFontSize ?? this.translationFontSize,
    );
  }
}

/// Background style configuration for the overlay panel.
@immutable
class DesktopLyricsBackgroundConfig {
  /// Creates background style configuration.
  const DesktopLyricsBackgroundConfig({
    this.opacity = 0.96,
    this.backgroundColor,
    this.backgroundRadius = 16.0,
    this.backgroundPadding = 10.0,
  });

  final double opacity;
  final Color? backgroundColor;
  final double backgroundRadius;
  final double backgroundPadding;

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is DesktopLyricsBackgroundConfig &&
          opacity == other.opacity &&
          backgroundColor == other.backgroundColor &&
          backgroundRadius == other.backgroundRadius &&
          backgroundPadding == other.backgroundPadding;

  @override
  int get hashCode => Object.hash(
        opacity,
        backgroundColor,
        backgroundRadius,
        backgroundPadding,
      );

  /// Returns a copy with selective overrides.
  DesktopLyricsBackgroundConfig copyWith({
    double? opacity,
    Color? backgroundColor,
    double? backgroundRadius,
    double? backgroundPadding,
  }) {
    return DesktopLyricsBackgroundConfig(
      opacity: opacity ?? this.opacity,
      backgroundColor: backgroundColor ?? this.backgroundColor,
      backgroundRadius: backgroundRadius ?? this.backgroundRadius,
      backgroundPadding: backgroundPadding ?? this.backgroundPadding,
    );
  }
}

/// Gradient configuration for lyric text fill.
@immutable
class DesktopLyricsGradientConfig {
  /// Creates gradient style configuration.
  const DesktopLyricsGradientConfig({
    this.textGradientEnabled = false,
    this.textGradientStartColor,
    this.textGradientEndColor,
    this.textGradientAngle = 0.0,
  });

  final bool textGradientEnabled;
  final Color? textGradientStartColor;
  final Color? textGradientEndColor;
  final double textGradientAngle;

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is DesktopLyricsGradientConfig &&
          textGradientEnabled == other.textGradientEnabled &&
          textGradientStartColor == other.textGradientStartColor &&
          textGradientEndColor == other.textGradientEndColor &&
          textGradientAngle == other.textGradientAngle;

  @override
  int get hashCode => Object.hash(
        textGradientEnabled,
        textGradientStartColor,
        textGradientEndColor,
        textGradientAngle,
      );

  /// Returns a copy with selective overrides.
  DesktopLyricsGradientConfig copyWith({
    bool? textGradientEnabled,
    Color? textGradientStartColor,
    Color? textGradientEndColor,
    double? textGradientAngle,
  }) {
    return DesktopLyricsGradientConfig(
      textGradientEnabled: textGradientEnabled ?? this.textGradientEnabled,
      textGradientStartColor:
          textGradientStartColor ?? this.textGradientStartColor,
      textGradientEndColor: textGradientEndColor ?? this.textGradientEndColor,
      textGradientAngle: textGradientAngle ?? this.textGradientAngle,
    );
  }
}

/// Layout configuration for the overlay window.
@immutable
class DesktopLyricsLayoutConfig {
  /// Creates layout configuration.
  const DesktopLyricsLayoutConfig({
    this.overlayWidth,
    this.overlayHeight,
    this.overlayX,
    this.overlayY,
    this.monitorName,
  });

  /// 覆盖层宽度（逻辑像素）。
  final double? overlayWidth;

  /// 固定高度（逻辑像素）。为空时按歌词/翻译行数自动计算。
  final double? overlayHeight;

  /// 覆盖层左上角相对显示器工作区的逻辑横坐标。
  ///
  /// [overlayX] 与 [overlayY] 同时非空时才会启用自定义位置；否则原生端
  /// 默认把歌词放在主屏底部居中。
  final double? overlayX;

  /// 覆盖层左上角相对显示器工作区的逻辑纵坐标。
  final double? overlayY;

  /// 目标显示器设备名，例如 `\\.\DISPLAY2`。
  ///
  /// 为空时使用覆盖层当前所在/最近的显示器。配合 [overlayX] /
  /// [overlayY] 可以在多屏环境下恢复上次拖动到的位置。
  final String? monitorName;

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is DesktopLyricsLayoutConfig &&
          overlayWidth == other.overlayWidth &&
          overlayHeight == other.overlayHeight &&
          overlayX == other.overlayX &&
          overlayY == other.overlayY &&
          monitorName == other.monitorName;

  @override
  int get hashCode =>
      Object.hash(overlayWidth, overlayHeight, overlayX, overlayY, monitorName);

  /// Returns a copy with selective overrides.
  DesktopLyricsLayoutConfig copyWith({
    double? overlayWidth,
    double? overlayHeight,
    double? overlayX,
    double? overlayY,
    String? monitorName,
  }) {
    return DesktopLyricsLayoutConfig(
      overlayWidth: overlayWidth ?? this.overlayWidth,
      overlayHeight: overlayHeight ?? this.overlayHeight,
      overlayX: overlayX ?? this.overlayX,
      overlayY: overlayY ?? this.overlayY,
      monitorName: monitorName ?? this.monitorName,
    );
  }
}
