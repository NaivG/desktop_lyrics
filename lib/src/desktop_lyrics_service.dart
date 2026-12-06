part of '../desktop_lyrics.dart';

class _DesktopLyricsService {
  _DesktopLyricsService({MethodChannel? channel})
      : _channel = channel ?? const MethodChannel(_channelName);

  static const _channelName = 'desktop_lyrics';

  final MethodChannel _channel;
  final _perf = _PerformanceTracker();

  bool _disposed = false;

  // 最近一次真正发给原生的帧。播放器按帧采样时同一句/同一进度会重复
  // 到达，原生端每次都要走一遍 Direct2D 绘制；这里先做一次去重。
  String? _lastLine;
  String? _lastTranslation;
  double? _lastProgress;
  List<DesktopLyricsToken>? _lastTokens;

  Future<void> dispose() async {
    if (_disposed) return;
    _disposed = true;
    _lastLine = null;
    _lastTranslation = null;
    _lastProgress = null;
    _lastTokens = null;
    await _invoke('dispose');
  }

  Future<void> render(DesktopLyricsFrame frame) async {
    if (_disposed) return;

    final currentLine = frame.effectiveLine;
    final rawProgress = frame.lineProgress;
    final double currentProgress = (rawProgress != null && rawProgress.isFinite)
        ? rawProgress.clamp(0.0, 1.0).toDouble()
        : 1.0;
    final translation = frame.translation ?? '';
    final tokens = frame.tokens;

    if (_isDuplicate(currentLine, currentProgress, translation, tokens)) {
      _perf.recordThrottled();
      _perf.maybeLog();
      return;
    }
    _lastLine = currentLine;
    _lastTranslation = translation;
    _lastProgress = currentProgress;
    _lastTokens = tokens.isEmpty
        ? const <DesktopLyricsToken>[]
        : List<DesktopLyricsToken>.unmodifiable(tokens);

    final sw = _perf.startAttempt();
    final result = await _invoke('updateLyricFrame', {
      'currentLine': currentLine,
      'lineProgress': currentProgress,
      if (translation.isNotEmpty) 'translation': translation,
      if (tokens.isNotEmpty)
        'tokens': <Map<String, Object?>>[
          for (final token in tokens)
            <String, Object?>{
              'text': token.text,
              'progress': token.progress.isFinite
                  ? token.progress.clamp(0.0, 1.0).toDouble()
                  : 0.0,
            },
        ],
    });
    _perf.recordResult(sw, success: result != null);
    _perf.maybeLog();
  }

  bool _isDuplicate(
    String line,
    double progress,
    String translation,
    List<DesktopLyricsToken> tokens,
  ) {
    if (_lastLine != line ||
        _lastProgress != progress ||
        _lastTranslation != translation) {
      return false;
    }
    final last = _lastTokens;
    if (last == null || last.length != tokens.length) return false;
    for (var i = 0; i < tokens.length; i++) {
      if (last[i].text != tokens[i].text ||
          last[i].progress != tokens[i].progress) {
        return false;
      }
    }
    return true;
  }

  @visibleForTesting
  void setPerformanceProbe({
    required bool enabled,
    int targetFps = 0,
    String mode = 'line',
    bool gradient = false,
  }) {
    _perf.configure(
      enabled: enabled,
      targetFps: targetFps,
      mode: mode,
      gradient: gradient,
    );
  }

  Future<void> configure(DesktopLyricsConfig config) async {
    if (_disposed) return;
    final layout = config.layout;
    final hasPosition = layout.overlayX != null && layout.overlayY != null;
    await _invoke('updateConfig', {
      'enabled': config.interaction.enabled,
      'clickThrough': config.interaction.clickThrough,
      'fontSize': config.text.fontSize,
      'opacity': config.background.opacity,
      'textColorArgb': config.text.textColor?.toARGB32() ?? 0xFFF6F7FF,
      'shadowColorArgb': config.text.shadowColor?.toARGB32() ?? 0x00000000,
      'strokeColorArgb': config.text.strokeColor?.toARGB32() ?? 0x00000000,
      'strokeWidth': config.text.strokeWidth ?? 0.0,
      'backgroundColorArgb':
          config.background.backgroundColor?.toARGB32() ?? 0x7A220A35,
      'backgroundRadius': config.background.backgroundRadius,
      'backgroundPadding': config.background.backgroundPadding,
      'textGradientEnabled': config.gradient.textGradientEnabled,
      'textGradientStartArgb':
          config.gradient.textGradientStartColor?.toARGB32() ?? 0xFFFFD36E,
      'textGradientEndArgb':
          config.gradient.textGradientEndColor?.toARGB32() ?? 0xFFFF4D8D,
      'textGradientAngle': config.gradient.textGradientAngle,
      'overlayWidth': layout.overlayWidth ?? 980.0,
      if (layout.overlayHeight != null) 'overlayHeight': layout.overlayHeight,
      if (hasPosition) ...<String, Object?>{
        'overlayX': layout.overlayX,
        'overlayY': layout.overlayY,
        'hasPosition': true,
      },
      if (layout.monitorName != null && layout.monitorName!.isNotEmpty)
        'monitorName': layout.monitorName,
      'fontFamily': config.text.fontFamily ?? 'Segoe UI',
      'textAlign': _toNativeTextAlign(
        config.text.textAlign ?? TextAlign.center,
      ),
      'fontWeightValue': config.text.fontWeight?.value ?? FontWeight.w400.value,
      if (config.text.translationFontSize != null)
        'translationFontSize': config.text.translationFontSize,
    });
  }

  /// 读取覆盖层当前所在位置，供 App 侧持久化。
  Future<DesktopLyricsOverlayPosition?> getPosition() async {
    if (_disposed) return null;
    final raw = await _invoke<Map<Object?, Object?>>('getPosition');
    if (raw == null) return null;
    final x = (raw['x'] as num?)?.toDouble();
    final y = (raw['y'] as num?)?.toDouble();
    if (x == null || y == null) return null;
    return DesktopLyricsOverlayPosition(
      x: x,
      y: y,
      monitorName: raw['monitorName']?.toString() ?? '',
      hasCustomPosition: raw['hasCustomPosition'] == true,
    );
  }

  int _toNativeTextAlign(TextAlign value) {
    switch (value) {
      case TextAlign.center:
        return 1;
      case TextAlign.end:
      case TextAlign.right:
        return 2;
      default:
        return 0;
    }
  }

  Future<T?> _invoke<T>(String method, [Object? arguments]) async {
    try {
      return await _channel.invokeMethod<T>(method, arguments);
    } on MissingPluginException {
      return null;
    } on PlatformException catch (err) {
      debugPrint('desktop_lyrics $method failed: ${err.message}');
      return null;
    }
  }
}
