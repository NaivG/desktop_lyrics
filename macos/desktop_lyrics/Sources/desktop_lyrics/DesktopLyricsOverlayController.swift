import AppKit
import CoreText

final class DesktopLyricsOverlayController: NSObject, DesktopLyricsOverlayControlling {
  private static let bottomMargin = 120.0
  private static let minVisible = 80.0

  private lazy var panel: NSPanel = {
    let panel = NSPanel(
      contentRect: NSRect(x: 0, y: 0, width: config.overlayWidth, height: computeAutoOverlayHeight()),
      styleMask: [.borderless, .nonactivatingPanel],
      backing: .buffered,
      defer: false
    )
    panel.level = .statusBar
    panel.isReleasedWhenClosed = false
    panel.backgroundColor = .clear
    panel.isOpaque = false
    panel.hasShadow = false
    panel.hidesOnDeactivate = false
    panel.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .ignoresCycle]
    panel.ignoresMouseEvents = config.clickThrough
    panel.contentView = overlayView
    return panel
  }()

  private let overlayView = DesktopLyricsOverlayView(frame: NSRect(x: 0, y: 0, width: 980, height: 160))
  private var config = DesktopLyricsOverlayConfig()
  private var currentLine = ""
  private var translation = ""
  private var tokens: [DesktopLyricsToken] = []
  private var lineProgress = 1.0
  private var hasCustomPosition = false
  private var customX = 0.0
  private var customY = 0.0
  private var targetMonitorName = ""
  private var observesPanelMove = false
  private var hoverTimer: Timer?

  override init() {
    super.init()
    overlayView.onBeginDrag = { [weak self] in
      guard let self else { return }
      self.hasCustomPosition = true
      self.syncCustomPositionFromPanel()
    }
    NotificationCenter.default.addObserver(
      self,
      selector: #selector(recenterOverlay),
      name: .desktopLyricsRecentreOverlay,
      object: nil
    )
  }

  deinit {
    stopHoverTracking()
    NotificationCenter.default.removeObserver(self)
  }

  func show() {
    guard config.enabled, !currentLine.isEmpty else { return }
    ensureSized()
    present()
  }

  func hide() {
    stopHoverTracking()
    overlayView.backgroundVisibility = 0.0
    panel.orderOut(nil)
  }

  func dispose() {
    config.enabled = false
    hide()
    panel.close()
  }

  func updateLyricFrame(_ frame: DesktopLyricsFramePayload) {
    let line = frame.tokens.isEmpty ? frame.currentLine : frame.joinedTokens
    currentLine = line
    translation = frame.translation
    tokens = frame.tokens
    lineProgress = frame.lineProgress

    overlayView.currentLine = line
    overlayView.translation = frame.translation
    overlayView.tokens = frame.tokens
    overlayView.lineProgress = frame.lineProgress

    if line.isEmpty {
      if !config.enabled {
        hide()
        return
      }
      // 不再因为空行隐藏窗口：窗口常驻，背景由悬停动画淡出。
      panel.ignoresMouseEvents = true
      if panel.isVisible {
        overlayView.needsDisplay = true
      }
      return
    }
    guard config.enabled else { return }
    panel.ignoresMouseEvents = config.clickThrough
    if !panel.isVisible {
      show()
      return
    }
    if config.overlayHeight <= 0 {
      let desiredHeight = computeAutoOverlayHeight()
      if abs(panel.frame.height - desiredHeight) > 0.5 {
        ensureSized()
      }
    }
  }

  func updateConfig(_ config: DesktopLyricsOverlayConfig) {
    self.config = config
    overlayView.config = config
    panel.alphaValue = 1.0
    hasCustomPosition = config.hasPosition
    customX = config.overlayX
    customY = config.overlayY
    targetMonitorName = config.monitorName

    if !config.enabled {
      hide()
      return
    }
    // 窗口保持常驻；空歌词时只把点击穿透打开，背景动画会自动淡出。
    panel.ignoresMouseEvents = config.clickThrough || currentLine.isEmpty
    if currentLine.isEmpty {
      if panel.isVisible {
        overlayView.needsDisplay = true
      }
      return
    }
    ensureSized()
    present()
  }

  func getPosition() -> DesktopLyricsOverlayPosition {
    var position = DesktopLyricsOverlayPosition()
    guard let screen = panel.screen ?? NSScreen.main ?? NSScreen.screens.first else {
      return position
    }
    let visibleFrame = screen.visibleFrame
    position.x = panel.frame.minX - visibleFrame.minX
    position.y = visibleFrame.maxY - panel.frame.maxY
    position.monitorName = screenIdentifier(screen)
    position.hasCustomPosition = hasCustomPosition
    return position
  }

  @objc
  private func recenterOverlay() {
    hasCustomPosition = false
    customX = 0.0
    customY = 0.0
    targetMonitorName = ""
    positionNearBottomCenter(force: true)
  }

  @objc
  private func panelDidMove(_ notification: Notification) {
    guard let movedPanel = notification.object as? NSWindow, movedPanel === panel else {
      return
    }
    guard hasCustomPosition else { return }
    syncCustomPositionFromPanel()
  }

  private func present() {
    panel.ignoresMouseEvents = config.clickThrough || currentLine.isEmpty
    if !panel.isVisible {
      panel.orderFrontRegardless()
    }
    startHoverTracking()
    panel.alphaValue = 1.0
    overlayView.needsDisplay = true
  }

  private func startHoverTracking() {
    guard hoverTimer == nil else { return }
    // 点击穿透窗口收不到 mouseMoved，统一用定时器轮询鼠标位置，
    // 保证锁定/解锁两种状态下悬停表现一致。
    let timer = Timer(timeInterval: 1.0 / 30.0, repeats: true) { [weak self] _ in
      self?.updateHoverAnimation()
    }
    RunLoop.main.add(timer, forMode: .common)
    hoverTimer = timer
  }

  private func stopHoverTracking() {
    hoverTimer?.invalidate()
    hoverTimer = nil
  }

  private func isCursorOverOverlay() -> Bool {
    guard !currentLine.isEmpty, panel.isVisible else { return false }
    return panel.frame.contains(NSEvent.mouseLocation)
  }

  private func updateHoverAnimation() {
    guard panel.isVisible else {
      overlayView.backgroundVisibility = 0.0
      return
    }

    let target = isCursorOverOverlay() ? 1.0 : 0.0
    let previous = overlayView.backgroundVisibility
    var visibility = previous
    if target > visibility {
      visibility = min(1.0, visibility + 0.16)
    } else if target < visibility {
      visibility = max(0.0, visibility - 0.11)
    }
    if visibility != previous {
      overlayView.backgroundVisibility = visibility
    }
  }

  private func ensureSized() {
    if !observesPanelMove {
      NotificationCenter.default.addObserver(
        self,
        selector: #selector(panelDidMove(_:)),
        name: NSWindow.didMoveNotification,
        object: panel
      )
      observesPanelMove = true
    }
    let width = config.overlayWidth
    let height = config.overlayHeight > 0
      ? config.overlayHeight
      : computeAutoOverlayHeight()
    let size = NSSize(width: width, height: height)
    overlayView.frame = NSRect(origin: .zero, size: size)
    if abs(panel.frame.width - width) > 0.5 || abs(panel.frame.height - height) > 0.5 {
      panel.setContentSize(size)
    }
    if hasCustomPosition {
      applyCustomPosition()
    } else {
      positionNearBottomCenter(force: true)
    }
  }

  private func computeAutoOverlayHeight() -> Double {
    let sample = currentLine.isEmpty ? "Ag" : currentLine
    var blockHeight = max(
      lineHeight(text: sample, font: config.resolvedMainFont),
      config.fontSize
    )
    if !translation.isEmpty {
      blockHeight += 6.0 + lineHeight(text: translation, font: config.resolvedTranslationFont)
    }
    let contentHeight = blockHeight + 16.0 + config.backgroundPadding * 2.0 +
      max(0.0, config.strokeWidth) * 2.0 + 4.0
    return max(90.0, min(800.0, ceil(contentHeight)))
  }

  private func lineHeight(text: String, font: NSFont) -> Double {
    let attributed = NSAttributedString(string: text, attributes: [.font: font])
    let line = CTLineCreateWithAttributedString(attributed)
    var ascent: CGFloat = 0
    var descent: CGFloat = 0
    var leading: CGFloat = 0
    CTLineGetTypographicBounds(line, &ascent, &descent, &leading)
    return Double(ascent + descent + leading)
  }

  private func positionNearBottomCenter(force: Bool) {
    guard force || !hasCustomPosition else { return }
    guard let targetScreen = panel.screen ?? NSScreen.main ?? NSScreen.screens.first else {
      return
    }
    let visibleFrame = targetScreen.visibleFrame
    let size = panel.frame.size
    let origin = NSPoint(
      x: visibleFrame.midX - size.width * 0.5,
      y: visibleFrame.minY + Self.bottomMargin
    )
    panel.setFrameOrigin(origin)
    targetMonitorName = screenIdentifier(targetScreen)
  }

  private func applyCustomPosition() {
    guard let targetScreen = screen(named: targetMonitorName) ??
      panel.screen ?? NSScreen.main ?? NSScreen.screens.first else {
      return
    }
    let visibleFrame = targetScreen.visibleFrame
    let size = panel.frame.size
    var x = visibleFrame.minX + customX
    var y = visibleFrame.maxY - customY - size.height
    x = min(max(x, visibleFrame.minX - size.width + Self.minVisible),
            visibleFrame.maxX - Self.minVisible)
    y = min(max(y, visibleFrame.minY), visibleFrame.maxY - 48.0)
    panel.setFrameOrigin(NSPoint(x: x, y: y))
  }

  private func syncCustomPositionFromPanel() {
    guard let screen = panel.screen ?? NSScreen.main ?? NSScreen.screens.first else {
      return
    }
    let visibleFrame = screen.visibleFrame
    customX = panel.frame.minX - visibleFrame.minX
    customY = visibleFrame.maxY - panel.frame.maxY
    targetMonitorName = screenIdentifier(screen)
  }

  private func screenIdentifier(_ screen: NSScreen) -> String {
    let displayID = (screen.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber)?.uint32Value
    let name = screen.localizedName
    if let displayID {
      return name.isEmpty ? "display-\(displayID)" : "\(name)#\(displayID)"
    }
    return name
  }

  private func screen(named name: String) -> NSScreen? {
    guard !name.isEmpty else { return nil }
    return NSScreen.screens.first { screenIdentifier($0) == name }
  }
}
