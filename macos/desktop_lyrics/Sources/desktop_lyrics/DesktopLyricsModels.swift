import AppKit

protocol DesktopLyricsOverlayControlling: AnyObject {
  func show()
  func hide()
  func dispose()
  func updateLyricFrame(_ frame: DesktopLyricsFramePayload)
  func updateConfig(_ config: DesktopLyricsOverlayConfig)
  func getPosition() -> DesktopLyricsOverlayPosition
}

/// 覆盖层当前位置（逻辑像素，相对显示器工作区左上角）。
struct DesktopLyricsOverlayPosition: Equatable {
  var x = 0.0
  var y = 0.0
  var monitorName = ""
  var hasCustomPosition = false
}

/// 一个逐字/逐词片段。progress 是片段内部的局部进度。
struct DesktopLyricsToken: Equatable {
  let text: String
  let progress: Double
}

struct DesktopLyricsOverlayConfig: Equatable {
  var enabled = true
  var clickThrough = false
  var fontSize = 38.0
  var translationFontSize = 0.0
  var opacity = 0.96
  var textArgb: UInt32 = 0xFFF6F7FF
  var shadowArgb: UInt32 = 0x00000000
  var strokeArgb: UInt32 = 0x00000000
  var strokeWidth = 0.0
  var backgroundArgb: UInt32 = 0x7A220A35
  var backgroundRadius = 22.0
  var backgroundPadding = 12.0
  var textGradientEnabled = true
  var textGradientStartArgb: UInt32 = 0xFFFFD36E
  var textGradientEndArgb: UInt32 = 0xFFFF4D8D
  var textGradientAngle = 0.0
  var overlayWidth = 980.0
  var overlayHeight = -1.0
  var overlayX = 0.0
  var overlayY = 0.0
  var hasPosition = false
  var monitorName = ""
  var fontFamily = "Segoe UI"
  var textAlign = 1
  var fontWeightValue = 400

  init(arguments: [String: Any]? = nil) {
    guard let arguments else { return }
    enabled = DesktopLyricsArgumentReader.readBool(arguments["enabled"], fallback: enabled)
    clickThrough = DesktopLyricsArgumentReader.readBool(arguments["clickThrough"], fallback: clickThrough)
    fontSize = DesktopLyricsArgumentReader.clamp(
      DesktopLyricsArgumentReader.readDouble(arguments["fontSize"], fallback: fontSize),
      min: 12.0,
      max: 96.0
    )
    translationFontSize = max(
      0.0,
      DesktopLyricsArgumentReader.readDouble(arguments["translationFontSize"], fallback: translationFontSize)
    )
    opacity = DesktopLyricsArgumentReader.clamp(
      DesktopLyricsArgumentReader.readDouble(arguments["opacity"], fallback: opacity),
      min: 0.0,
      max: 1.0
    )
    textArgb = DesktopLyricsArgumentReader.readUInt32(arguments["textColorArgb"], fallback: textArgb)
    shadowArgb = DesktopLyricsArgumentReader.readUInt32(arguments["shadowColorArgb"], fallback: shadowArgb)
    strokeArgb = DesktopLyricsArgumentReader.readUInt32(arguments["strokeColorArgb"], fallback: strokeArgb)
    strokeWidth = DesktopLyricsArgumentReader.clamp(
      DesktopLyricsArgumentReader.readDouble(arguments["strokeWidth"], fallback: strokeWidth),
      min: 0.0,
      max: 8.0
    )
    backgroundArgb = DesktopLyricsArgumentReader.readUInt32(arguments["backgroundColorArgb"], fallback: backgroundArgb)
    backgroundRadius = DesktopLyricsArgumentReader.clamp(
      DesktopLyricsArgumentReader.readDouble(arguments["backgroundRadius"], fallback: backgroundRadius),
      min: 0.0,
      max: 48.0
    )
    backgroundPadding = DesktopLyricsArgumentReader.clamp(
      DesktopLyricsArgumentReader.readDouble(arguments["backgroundPadding"], fallback: backgroundPadding),
      min: 0.0,
      max: 36.0
    )
    textGradientEnabled = DesktopLyricsArgumentReader.readBool(
      arguments["textGradientEnabled"],
      fallback: textGradientEnabled
    )
    textGradientStartArgb = DesktopLyricsArgumentReader.readUInt32(
      arguments["textGradientStartArgb"],
      fallback: textGradientStartArgb
    )
    textGradientEndArgb = DesktopLyricsArgumentReader.readUInt32(
      arguments["textGradientEndArgb"],
      fallback: textGradientEndArgb
    )
    textGradientAngle = DesktopLyricsArgumentReader.readDouble(
      arguments["textGradientAngle"],
      fallback: textGradientAngle
    )
    overlayWidth = DesktopLyricsArgumentReader.clamp(
      DesktopLyricsArgumentReader.readDouble(arguments["overlayWidth"], fallback: overlayWidth),
      min: 480.0,
      max: 2600.0
    )
    overlayHeight = DesktopLyricsArgumentReader.readDouble(arguments["overlayHeight"], fallback: overlayHeight)
    if overlayHeight > 0 {
      overlayHeight = DesktopLyricsArgumentReader.clamp(overlayHeight, min: 90.0, max: 800.0)
    }
    overlayX = DesktopLyricsArgumentReader.readDouble(arguments["overlayX"], fallback: overlayX)
    overlayY = DesktopLyricsArgumentReader.readDouble(arguments["overlayY"], fallback: overlayY)
    hasPosition = DesktopLyricsArgumentReader.readBool(arguments["hasPosition"], fallback: false)
    if let monitor = arguments["monitorName"] as? String {
      monitorName = monitor.trimmingCharacters(in: .whitespacesAndNewlines)
    }
    let family = (arguments["fontFamily"] as? String)?.trimmingCharacters(in: .whitespacesAndNewlines)
    fontFamily = (family?.isEmpty == false) ? family! : fontFamily
    textAlign = Int(DesktopLyricsArgumentReader.clamp(
      Double(DesktopLyricsArgumentReader.readInt(arguments["textAlign"], fallback: textAlign)),
      min: 0.0,
      max: 2.0
    ))
    fontWeightValue = Int(DesktopLyricsArgumentReader.clamp(
      Double(DesktopLyricsArgumentReader.readInt(arguments["fontWeightValue"], fallback: fontWeightValue)),
      min: 100.0,
      max: 900.0
    ))
  }

  static func argbColor(_ argb: UInt32) -> NSColor {
    let alpha = CGFloat((argb >> 24) & 0xFF) / 255.0
    let red = CGFloat((argb >> 16) & 0xFF) / 255.0
    let green = CGFloat((argb >> 8) & 0xFF) / 255.0
    let blue = CGFloat(argb & 0xFF) / 255.0
    return NSColor(srgbRed: red, green: green, blue: blue, alpha: alpha)
  }
}

struct DesktopLyricsFramePayload: Equatable {
  let currentLine: String
  let lineProgress: Double
  let translation: String
  let tokens: [DesktopLyricsToken]

  init(arguments: [String: Any]? = nil) {
    let line = (arguments?["currentLine"] as? String) ?? ""
    let rawProgress = DesktopLyricsArgumentReader.readDouble(
      arguments?["lineProgress"],
      fallback: 1.0
    )
    let rawTokens = arguments?["tokens"] as? [[String: Any]] ?? []
    var parsedTokens = [DesktopLyricsToken]()
    parsedTokens.reserveCapacity(rawTokens.count)
    for rawToken in rawTokens {
      guard let text = rawToken["text"] as? String, !text.isEmpty else { continue }
      let progress = DesktopLyricsArgumentReader.clamp(
        DesktopLyricsArgumentReader.readDouble(rawToken["progress"], fallback: 0.0),
        min: 0.0,
        max: 1.0
      )
      parsedTokens.append(DesktopLyricsToken(text: text, progress: progress))
    }
    self.currentLine = line
    self.lineProgress = rawProgress.isFinite
      ? Swift.max(0.0, Swift.min(1.0, rawProgress))
      : 1.0
    self.translation = (arguments?["translation"] as? String) ?? ""
    self.tokens = parsedTokens
  }

  /// 当前帧是否有可显示内容。
  var isEmpty: Bool {
    let line = tokens.isEmpty ? currentLine : joinedTokens
    return line.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
  }

  var joinedTokens: String {
    tokens.map(\.text).joined()
  }
}

extension DesktopLyricsOverlayConfig {
  var resolvedMainFont: NSFont {
    let weight = systemWeight
    if let custom = NSFont(name: fontFamily, size: CGFloat(fontSize)) {
      return NSFontManager.shared.convert(
        custom,
        toHaveTrait: NSFontTraitMask(fontWeightValue: fontWeightValue)
      ) ?? custom
    }
    return NSFont.systemFont(ofSize: CGFloat(fontSize), weight: weight)
  }

  var resolvedTranslationFont: NSFont {
    let resolvedSize = translationFontSize > 0 ? translationFontSize : fontSize * 0.55
    if let custom = NSFont(name: fontFamily, size: CGFloat(resolvedSize)) {
      return custom
    }
    return NSFont.systemFont(ofSize: CGFloat(resolvedSize), weight: .regular)
  }

  private var systemWeight: NSFont.Weight {
    switch fontWeightValue {
    case ..<250:
      return .ultraLight
    case ..<350:
      return .light
    case ..<450:
      return .regular
    case ..<550:
      return .medium
    case ..<650:
      return .semibold
    case ..<750:
      return .bold
    case ..<850:
      return .heavy
    default:
      return .black
    }
  }
}

private extension NSFontTraitMask {
  init(fontWeightValue: Int) {
    switch fontWeightValue {
    case 600...:
      self = .boldFontMask
    default:
      self = []
    }
  }
}

private enum DesktopLyricsArgumentReader {
  static func clamp(_ value: Double, min: Double, max: Double) -> Double {
    Swift.max(min, Swift.min(max, value))
  }

  static func readBool(_ value: Any?, fallback: Bool) -> Bool {
    switch value {
    case let value as Bool:
      return value
    case let value as NSNumber:
      return value.boolValue
    default:
      return fallback
    }
  }

  static func readDouble(_ value: Any?, fallback: Double) -> Double {
    switch value {
    case let value as Double:
      return value
    case let value as NSNumber:
      return value.doubleValue
    default:
      return fallback
    }
  }

  static func readInt(_ value: Any?, fallback: Int) -> Int {
    switch value {
    case let value as Int:
      return value
    case let value as NSNumber:
      return value.intValue
    default:
      return fallback
    }
  }

  static func readUInt32(_ value: Any?, fallback: UInt32) -> UInt32 {
    switch value {
    case let value as UInt32:
      return value
    case let value as Int:
      return UInt32(bitPattern: Int32(truncatingIfNeeded: value))
    case let value as Int64:
      return UInt32(truncatingIfNeeded: value)
    case let value as NSNumber:
      return UInt32(truncatingIfNeeded: value.uint64Value)
    default:
      return fallback
    }
  }
}
