import Cocoa
import FlutterMacOS
import XCTest
@testable import desktop_lyrics

class RunnerTests: XCTestCase {
  private final class MockOverlay: DesktopLyricsOverlayControlling {
    var didShow = false
    var didHide = false
    var didDispose = false
    var lastFrame: DesktopLyricsFramePayload?
    var lastConfig: DesktopLyricsOverlayConfig?
    var position = DesktopLyricsOverlayPosition()

    func show() {
      didShow = true
    }

    func hide() {
      didHide = true
    }

    func dispose() {
      didDispose = true
    }

    func updateLyricFrame(_ frame: DesktopLyricsFramePayload) {
      lastFrame = frame
    }

    func updateConfig(_ config: DesktopLyricsOverlayConfig) {
      lastConfig = config
    }

    func getPosition() -> DesktopLyricsOverlayPosition {
      position
    }
  }

  func testUpdateConfigParsesAndClampsPayload() {
    let overlay = MockOverlay()
    let handler = DesktopLyricsMethodHandler(overlay: overlay)

    let response = handler.handle(method: "updateConfig", arguments: [
      "enabled": false,
      "clickThrough": true,
      "fontSize": 120.0,
      "translationFontSize": 18.0,
      "opacity": 0.1,
      "textColorArgb": UInt64(0xFF123456),
      "overlayWidth": 320.0,
      "overlayHeight": 1200.0,
      "overlayX": 40.0,
      "overlayY": 60.0,
      "hasPosition": true,
      "monitorName": "DELL U2720Q",
      "textAlign": 9,
      "fontWeightValue": 950,
      "fontFamily": "PingFang SC"
    ])

    guard case .success = response else {
      XCTFail("Expected success response")
      return
    }
    XCTAssertEqual(overlay.lastConfig?.enabled, false)
    XCTAssertEqual(overlay.lastConfig?.clickThrough, true)
    XCTAssertEqual(overlay.lastConfig?.fontSize, 96.0)
    XCTAssertEqual(overlay.lastConfig?.translationFontSize, 18.0)
    XCTAssertEqual(overlay.lastConfig?.opacity, 0.1)
    XCTAssertEqual(overlay.lastConfig?.textArgb, 0xFF123456)
    XCTAssertEqual(overlay.lastConfig?.overlayWidth, 480.0)
    XCTAssertEqual(overlay.lastConfig?.overlayHeight, 800.0)
    XCTAssertEqual(overlay.lastConfig?.overlayX, 40.0)
    XCTAssertEqual(overlay.lastConfig?.overlayY, 60.0)
    XCTAssertEqual(overlay.lastConfig?.hasPosition, true)
    XCTAssertEqual(overlay.lastConfig?.monitorName, "DELL U2720Q")
    XCTAssertEqual(overlay.lastConfig?.textAlign, 2)
    XCTAssertEqual(overlay.lastConfig?.fontWeightValue, 900)
    XCTAssertEqual(overlay.lastConfig?.fontFamily, "PingFang SC")
  }

  func testUpdateLyricFrameParsesTokensAndTranslation() {
    let overlay = MockOverlay()
    let handler = DesktopLyricsMethodHandler(overlay: overlay)

    let response = handler.handle(method: "updateLyricFrame", arguments: [
      "currentLine": "hello",
      "translation": "你好",
      "lineProgress": 5.0,
      "tokens": [
        ["text": "he", "progress": 0.5],
        ["text": "llo", "progress": 2.0]
      ]
    ])

    guard case .success = response else {
      XCTFail("Expected success response")
      return
    }
    XCTAssertEqual(overlay.lastFrame?.currentLine, "hello")
    XCTAssertEqual(overlay.lastFrame?.translation, "你好")
    XCTAssertEqual(overlay.lastFrame?.lineProgress, 1.0)
    XCTAssertEqual(overlay.lastFrame?.tokens.count, 2)
    XCTAssertEqual(overlay.lastFrame?.tokens.first?.text, "he")
    XCTAssertEqual(overlay.lastFrame?.tokens.first?.progress, 0.5)
    XCTAssertEqual(overlay.lastFrame?.tokens.last?.progress, 1.0)
    XCTAssertEqual(overlay.lastFrame?.joinedTokens, "hello")
  }

  func testGetPositionReturnsNativePayload() {
    let overlay = MockOverlay()
    overlay.position = DesktopLyricsOverlayPosition(
      x: 12.5,
      y: 34.0,
      monitorName: "DELL U2720Q",
      hasCustomPosition: true
    )
    let handler = DesktopLyricsMethodHandler(overlay: overlay)

    let response = handler.handle(method: "getPosition", arguments: nil)
    guard case let .success(value) = response,
          let map = value as? [String: Any] else {
      XCTFail("Expected position map")
      return
    }
    XCTAssertEqual(map["x"] as? Double, 12.5)
    XCTAssertEqual(map["y"] as? Double, 34.0)
    XCTAssertEqual(map["monitorName"] as? String, "DELL U2720Q")
    XCTAssertEqual(map["hasCustomPosition"] as? Bool, true)
  }

  func testShowHideAndDisposeDispatchToOverlay() {
    let overlay = MockOverlay()
    let handler = DesktopLyricsMethodHandler(overlay: overlay)

    _ = handler.handle(method: "show", arguments: nil)
    _ = handler.handle(method: "hide", arguments: nil)
    _ = handler.handle(method: "dispose", arguments: nil)

    XCTAssertTrue(overlay.didShow)
    XCTAssertTrue(overlay.didHide)
    XCTAssertTrue(overlay.didDispose)
  }

  func testGetPlatformVersionReturnsMacPrefix() {
    let overlay = MockOverlay()
    let handler = DesktopLyricsMethodHandler(overlay: overlay)

    let response = handler.handle(method: "getPlatformVersion", arguments: nil)
    guard case let .success(value) = response else {
      XCTFail("Expected success response")
      return
    }
    let version = value as? String
    XCTAssertTrue(version?.hasPrefix("macOS ") == true)
  }
}
