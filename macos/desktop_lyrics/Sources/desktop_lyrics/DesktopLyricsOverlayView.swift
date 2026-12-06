import AppKit
import CoreText

final class DesktopLyricsOverlayView: NSView {
  var onBeginDrag: (() -> Void)?

  var currentLine = "" {
    didSet { needsDisplay = true }
  }

  var translation = "" {
    didSet { needsDisplay = true }
  }

  var tokens: [DesktopLyricsToken] = [] {
    didSet { needsDisplay = true }
  }

  var lineProgress = 1.0 {
    didSet { needsDisplay = true }
  }

  var backgroundVisibility = 0.0 {
    didSet {
      if backgroundVisibility != oldValue {
        needsDisplay = true
      }
    }
  }

  var config = DesktopLyricsOverlayConfig() {
    didSet { needsDisplay = true }
  }

  override var isOpaque: Bool { false }

  private struct TextLine {
    let line: CTLine
    let width: CGFloat
    let ascent: CGFloat
    let descent: CGFloat
    let leading: CGFloat

    var height: CGFloat { ascent + descent + leading }
  }

  override func draw(_ dirtyRect: NSRect) {
    super.draw(dirtyRect)
    guard let context = NSGraphicsContext.current?.cgContext else { return }

    context.clear(bounds)
    drawBackground(in: context, rect: bounds)

    guard !currentLine.isEmpty else { return }

    let textRect = bounds.insetBy(dx: 24.0, dy: 8.0)
    guard let mainText = makeTextLine(currentLine, font: config.resolvedMainFont) else {
      return
    }
    let translationText = translation.isEmpty
      ? nil
      : makeTextLine(translation, font: config.resolvedTranslationFont)

    let gap = translationText == nil ? 0.0 : 6.0
    let blockHeight = mainText.height +
      (translationText.map { gap + $0.height } ?? 0.0)
    let blockTop = textRect.midY + blockHeight * 0.5
    let mainBaseline = blockTop - mainText.ascent
    let translationBaseline = blockTop - mainText.height - gap -
      (translationText?.ascent ?? 0.0)

    let mainPenOffset = penOffset(for: mainText.line, in: textRect)
    let mainPath = buildTextPath(
      line: mainText.line,
      rect: textRect,
      penOffset: mainPenOffset,
      baselineY: mainBaseline
    )
    guard !mainPath.isEmpty else { return }
    let textLeft = textRect.minX + mainPenOffset
    let textRight = textLeft + mainText.width

    if DesktopLyricsOverlayConfig.argbColor(config.shadowArgb).alphaComponent > 0 {
      context.saveGState()
      context.translateBy(x: 2.5, y: -2.5)
      context.addPath(mainPath)
      context.setFillColor(DesktopLyricsOverlayConfig.argbColor(config.shadowArgb).cgColor)
      context.fillPath()
      context.restoreGState()
    }

    drawAutoStroke(
      in: context,
      path: mainPath,
      radius: min(max(CGFloat(config.fontSize) * 0.05, 1.2), 3.0)
    )

    if config.strokeWidth > 0,
       DesktopLyricsOverlayConfig.argbColor(config.strokeArgb).alphaComponent > 0 {
      context.saveGState()
      context.addPath(mainPath)
      context.setStrokeColor(DesktopLyricsOverlayConfig.argbColor(config.strokeArgb).cgColor)
      context.setLineWidth(CGFloat(config.strokeWidth) * 2.0)
      context.setLineJoin(.round)
      context.strokePath()
      context.restoreGState()
    }

    let hasTokens = !tokens.isEmpty && tokens.map(\.text).joined() == currentLine
    if hasTokens {
      fillFull(
        in: context,
        path: mainPath,
        rect: textRect,
        useGradient: false,
        solidColor: dimColor
      )
      var sungRight = textLeft
      var partialLeft: CGFloat?
      var partialRight: CGFloat?
      var offset = 0
      let lineLength = currentLine.utf16.count
      for token in tokens {
        let startOffset = textOffset(tokenStart: offset, line: mainText.line)
        offset += token.text.utf16.count
        let endOffset = offset >= lineLength
          ? mainText.width
          : textOffset(tokenStart: offset, line: mainText.line)
        let startX = textLeft + startOffset
        let endX = textLeft + (endOffset > startOffset ? endOffset : startOffset + 1.0)

        let progress = max(0.0, min(1.0, token.progress))
        if progress >= 0.999 {
          sungRight = endX
          continue
        }
        if progress > 0.001 {
          partialLeft = startX
          partialRight = startX + (endX - startX) * CGFloat(progress)
        }
        // 后续 token 的 progress 只对它们自己有效；不能把前一个 token 的
        // 1.0 继续往后带，否则「第一段唱完、后面还没唱」会显示成整行全亮。
        break
      }
      if sungRight > textLeft {
        fillSlice(
          in: context,
          path: mainPath,
          rect: textRect,
          left: textLeft,
          right: sungRight,
          useGradient: config.textGradientEnabled
        )
      }
      if let partialLeft, let partialRight {
        fillSlice(
          in: context,
          path: mainPath,
          rect: textRect,
          left: partialLeft,
          right: partialRight,
          useGradient: config.textGradientEnabled
        )
      }
    } else if lineProgress < 0.999 {
      fillFull(
        in: context,
        path: mainPath,
        rect: textRect,
        useGradient: false,
        solidColor: dimColor
      )
      let progressRight = textLeft + (textRight - textLeft) * CGFloat(lineProgress)
      fillSlice(
        in: context,
        path: mainPath,
        rect: textRect,
        left: textLeft,
        right: progressRight,
        useGradient: config.textGradientEnabled
      )
    } else {
      fillFull(
        in: context,
        path: mainPath,
        rect: textRect,
        useGradient: config.textGradientEnabled,
        solidColor: color(from: config.textArgb)
      )
    }

    if let translationText, !translation.isEmpty {
      let translationPath = buildTextPath(
        line: translationText.line,
        rect: textRect,
        penOffset: penOffset(for: translationText.line, in: textRect),
        baselineY: translationBaseline
      )
      if !translationPath.isEmpty {
        let translationSize = config.translationFontSize > 0
          ? config.translationFontSize
          : config.fontSize * 0.55
        drawAutoStroke(
          in: context,
          path: translationPath,
          radius: min(max(CGFloat(translationSize) * 0.05, 1.0), 2.0)
        )

        let color = DesktopLyricsOverlayConfig.argbColor(config.textArgb)
        let dimmed = color.withAlphaComponent(
          max(color.alphaComponent * 2.0 / 3.0, 0x66 / 255.0)
        )
        context.saveGState()
        context.clip(to: textRect)
        context.addPath(translationPath)
        context.setFillColor(dimmed.cgColor)
        context.fillPath()
        context.restoreGState()
      }
    }
  }

  override func mouseDown(with event: NSEvent) {
    guard !config.clickThrough, !currentLine.isEmpty else { return }
    if event.clickCount >= 2 {
      NotificationCenter.default.post(name: .desktopLyricsRecentreOverlay, object: nil)
      return
    }
    onBeginDrag?()
    window?.performDrag(with: event)
  }

  private var dimColor: NSColor {
    let baseArgb = config.textGradientEnabled
      ? config.textGradientStartArgb
      : config.textArgb
    let base = DesktopLyricsOverlayConfig.argbColor(baseArgb)
    return base.withAlphaComponent(max(base.alphaComponent * 0.5, 0x88 / 255.0))
  }

  private func color(from argb: UInt32) -> NSColor {
    DesktopLyricsOverlayConfig.argbColor(argb)
  }

  private func makeTextLine(_ text: String, font: NSFont) -> TextLine? {
    guard !text.isEmpty else { return nil }
    let attributed = NSAttributedString(string: text, attributes: [.font: font])
    let line = CTLineCreateWithAttributedString(attributed)
    var ascent: CGFloat = 0
    var descent: CGFloat = 0
    var leading: CGFloat = 0
    let width = CGFloat(CTLineGetTypographicBounds(line, &ascent, &descent, &leading))
    return TextLine(
      line: line,
      width: width,
      ascent: ascent,
      descent: descent,
      leading: leading
    )
  }

  private func penOffset(for line: CTLine, in rect: CGRect) -> CGFloat {
    let flush: CGFloat
    switch config.textAlign {
    case 1:
      flush = 0.5
    case 2:
      flush = 1.0
    default:
      flush = 0.0
    }
    return CGFloat(CTLineGetPenOffsetForFlush(line, Double(flush), Double(rect.width)))
  }

  private func textOffset(tokenStart: Int, line: CTLine) -> CGFloat {
    CGFloat(CTLineGetOffsetForStringIndex(line, CFIndex(tokenStart), nil))
  }

  private func buildTextPath(
    line: CTLine,
    rect: CGRect,
    penOffset: CGFloat,
    baselineY: CGFloat
  ) -> CGPath {
    let baselineX = rect.minX + penOffset
    let path = CGMutablePath()
    let runs = CTLineGetGlyphRuns(line) as NSArray
    for case let run as CTRun in runs {
      let runAttributes = CTRunGetAttributes(run) as NSDictionary
      let ctFont = runAttributes[kCTFontAttributeName] as! CTFont

      let glyphCount = CTRunGetGlyphCount(run)
      var glyphs = Array(repeating: CGGlyph(), count: glyphCount)
      var positions = Array(repeating: CGPoint.zero, count: glyphCount)
      CTRunGetGlyphs(run, CFRange(location: 0, length: glyphCount), &glyphs)
      CTRunGetPositions(run, CFRange(location: 0, length: glyphCount), &positions)

      for index in 0..<glyphCount {
        guard let glyphPath = CTFontCreatePathForGlyph(ctFont, glyphs[index], nil) else {
          continue
        }
        let transform = CGAffineTransform(
          translationX: baselineX + positions[index].x,
          y: baselineY + positions[index].y
        )
        path.addPath(glyphPath, transform: transform)
      }
    }
    return path
  }

  private func fillFull(
    in context: CGContext,
    path: CGPath,
    rect: CGRect,
    useGradient: Bool,
    solidColor: NSColor
  ) {
    context.saveGState()
    context.clip(to: rect)
    context.addPath(path)
    context.clip()
    if useGradient {
      drawGradient(in: context, rect: rect)
    } else {
      context.setFillColor(solidColor.cgColor)
      context.fill(rect)
    }
    context.restoreGState()
  }

  private func fillSlice(
    in context: CGContext,
    path: CGPath,
    rect: CGRect,
    left: CGFloat,
    right: CGFloat,
    useGradient: Bool
  ) {
    guard right > left else { return }
    let slice = CGRect(
      x: left,
      y: rect.minY,
      width: right - left,
      height: rect.height
    )
    context.saveGState()
    context.clip(to: rect)
    context.addPath(path)
    context.clip()
    context.clip(to: slice)
    if useGradient {
      drawGradient(in: context, rect: rect)
    } else {
      context.setFillColor(DesktopLyricsOverlayConfig.argbColor(config.textArgb).cgColor)
      context.fill(slice)
    }
    context.restoreGState()
  }

  private var effectiveBackgroundAlpha: CGFloat {
    let base = DesktopLyricsOverlayConfig.argbColor(config.backgroundArgb)
    return base.alphaComponent * CGFloat(config.opacity) *
      CGFloat(backgroundVisibility)
  }

  private var autoStrokeAlpha: CGFloat {
    // 背景遮罩只在悬停时可见；遮罩淡出后白字在浅色壁纸上会失去对比度。
    // 让黑色描边随遮罩透明度反向淡入：遮罩足够明显时不加描边，遮罩接近
    // 透明时描边完整显示。0.35 是遮罩仍能提供足够底色的阈值。
    let strength = max(0.0, min(1.0, (0.35 - effectiveBackgroundAlpha) / 0.35))
    return CGFloat(216.0 / 255.0) * strength
  }

  private func drawAutoStroke(
    in context: CGContext,
    path: CGPath,
    radius: CGFloat
  ) {
    guard autoStrokeAlpha > 0.001, !path.isEmpty else { return }
    context.saveGState()
    context.addPath(path)
    context.setStrokeColor(NSColor.black.withAlphaComponent(autoStrokeAlpha).cgColor)
    context.setLineWidth(radius * 2.0)
    context.setLineJoin(.round)
    context.strokePath()
    context.restoreGState()
  }

  private func drawBackground(in context: CGContext, rect: CGRect) {
    let baseColor = DesktopLyricsOverlayConfig.argbColor(config.backgroundArgb)
    let color = baseColor.withAlphaComponent(effectiveBackgroundAlpha)
    guard color.alphaComponent > 0.001 else { return }
    let inset = CGFloat(config.backgroundPadding)
    let backgroundRect = rect.insetBy(dx: inset, dy: inset)
    let path = NSBezierPath(
      roundedRect: backgroundRect,
      xRadius: CGFloat(config.backgroundRadius),
      yRadius: CGFloat(config.backgroundRadius)
    )
    context.addPath(path.cgPath)
    context.setFillColor(color.cgColor)
    context.fillPath()
  }

  private func drawGradient(in context: CGContext, rect: CGRect) {
    let startColor = DesktopLyricsOverlayConfig.argbColor(config.textGradientStartArgb).cgColor
    let endColor = DesktopLyricsOverlayConfig.argbColor(config.textGradientEndArgb).cgColor
    guard let gradient = CGGradient(
      colorsSpace: CGColorSpace(name: CGColorSpace.sRGB),
      colors: [startColor, endColor] as CFArray,
      locations: [0.0, 1.0]
    ) else {
      context.setFillColor(startColor)
      context.fill(rect)
      return
    }
    let radians = CGFloat(config.textGradientAngle) * .pi / 180.0
    let radius = max(rect.width, rect.height)
    let center = CGPoint(x: rect.midX, y: rect.midY)
    let start = CGPoint(
      x: center.x - cos(radians) * radius,
      y: center.y - sin(radians) * radius
    )
    let end = CGPoint(
      x: center.x + cos(radians) * radius,
      y: center.y + sin(radians) * radius
    )
    context.drawLinearGradient(gradient, start: start, end: end, options: [])
  }
}

private extension NSBezierPath {
  var cgPath: CGPath {
    let path = CGMutablePath()
    var points = [NSPoint](repeating: .zero, count: 3)
    for index in 0..<elementCount {
      switch element(at: index, associatedPoints: &points) {
      case .moveTo:
        path.move(to: points[0])
      case .lineTo:
        path.addLine(to: points[0])
      case .curveTo:
        path.addCurve(to: points[2], control1: points[0], control2: points[1])
      case .closePath:
        path.closeSubpath()
      @unknown default:
        break
      }
    }
    return path
  }
}

extension Notification.Name {
  static let desktopLyricsRecentreOverlay = Notification.Name("desktopLyricsRecentreOverlay")
}
