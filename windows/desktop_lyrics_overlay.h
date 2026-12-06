#ifndef FLUTTER_PLUGIN_DESKTOP_LYRICS_OVERLAY_H_
#define FLUTTER_PLUGIN_DESKTOP_LYRICS_OVERLAY_H_

#ifndef NOMINMAX
#define NOMINMAX
#endif

// GetDpiForWindow / GetDpiForMonitor 需要 Windows 10 SDK 的声明。
// Flutter 的 Windows runner 本来就是 Win10+，这里只兜底避免 SDK 头文件
// 按更老的 WINVER 编译。
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <d2d1.h>
#include <dwrite.h>
#include <shellscalingapi.h>
#include <wrl/client.h>
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace desktop_lyrics {

struct OverlayConfig {
  bool enabled = false;
  bool click_through = false;
  double font_size = 38.0;
  double translation_font_size = 0.0;
  double opacity = 0.96;
  uint32_t text_argb = 0xFFF6F7FF;
  uint32_t shadow_argb = 0x00000000;
  uint32_t stroke_argb = 0x00000000;
  double stroke_width = 0.0;
  uint32_t background_argb = 0x7A220A35;
  double background_radius = 22.0;
  double background_padding = 12.0;
  bool text_gradient_enabled = true;
  uint32_t text_gradient_start_argb = 0xFFFFD36E;
  uint32_t text_gradient_end_argb = 0xFFFF4D8D;
  double text_gradient_angle = 0.0;
  double overlay_width = 980.0;
  double overlay_height = -1.0;
  double overlay_x = 0.0;
  double overlay_y = 0.0;
  bool has_position = false;
  std::wstring monitor_name;
  std::wstring font_family = L"Segoe UI";
  int text_align = 0;
  int font_weight_value = 400;
};

/// 覆盖层当前位置（逻辑像素，相对显示器工作区左上角）。
struct OverlayPosition {
  double x = 0.0;
  double y = 0.0;
  std::wstring monitor_name;
  bool has_custom_position = false;
};

/// 一个逐字/逐词片段。progress 是片段内部的局部进度。
struct TokenSpan {
  std::wstring text;
  double progress = 0.0;
};

class DesktopLyricsOverlay {
 public:
  DesktopLyricsOverlay();
  ~DesktopLyricsOverlay();

  bool Create();
  void Show();
  void Hide();
  void Dispose();

  void UpdateLyricFrame(const std::wstring& current_line,
                        double line_progress,
                        const std::vector<TokenSpan>& tokens,
                        const std::wstring& translation);
  void UpdateConfig(const OverlayConfig& config);
  OverlayPosition GetPosition() const;

 private:
  static LRESULT CALLBACK WndProc(HWND hwnd,
                                  UINT message,
                                  WPARAM wparam,
                                  LPARAM lparam);
  LRESULT HandleMessage(HWND hwnd,
                        UINT message,
                        WPARAM wparam,
                        LPARAM lparam);

  void UpdateDpiScale();
  void ApplyGeometry();
  void PositionNearBottomCenter(bool force = false);
  void UpdateCustomPositionFromWindow();
  HMONITOR FindTargetMonitor() const;
  std::wstring MonitorNameFor(HMONITOR monitor) const;
  int ScaledOverlayWidth() const;
  int ScaledOverlayHeight(int width) const;

  void RequestRepaint();
  void ApplyWindowStyles();
  void StartHoverTracking();
  void StopHoverTracking();
  bool IsCursorOverOverlay() const;
  void UpdateHoverAnimation();
  void UpdateScrollAnimation();
  void UpdateScrollTracking(bool should_scroll);
  void ResetScroll();
  void RenderLayeredWindow();
  int ComputeAutoOverlayHeight(int width) const;
  bool EnsureBackBuffer(HDC screen_dc, int width, int height);
  void ReleaseBackBuffer();
  bool EnsureFactories();
  bool EnsureRenderTarget();
  void ReleaseRenderTarget();
  bool EnsureTextFormats();
  void ResetTextFormats();
  D2D1_COLOR_F ToColorF(uint32_t argb) const;
  DWRITE_FONT_WEIGHT ToFontWeight() const;

  HWND hwnd_ = nullptr;
  std::wstring current_line_;
  std::wstring translation_;
  std::vector<TokenSpan> tokens_;
  double frame_line_progress_ = 1.0;
  bool has_frame_ = false;
  bool enabled_ = false;
  bool click_through_ = false;

  // 背景遮罩只在鼠标悬停时显示；窗口本身常驻，靠逐帧调整背景 alpha
  // 做淡入淡出，避免每句歌词隐藏/重建窗口造成闪烁。
  double background_visibility_ = 0.0;
  bool hover_tracking_ = false;

  // 歌词宽于可用区域时横向滚动（物理像素）。offset 在 0..max 之间来回，
  // 两端各停留一段时间方便看全首尾。仅在确实溢出时运行定时器。
  bool scroll_tracking_ = false;
  bool scroll_overflow_ = false;
  double scroll_offset_ = 0.0;
  double scroll_max_offset_ = 0.0;
  double scroll_direction_ = 1.0;
  uint64_t scroll_pause_until_ms_ = 0;
  uint64_t scroll_last_tick_ms_ = 0;

  // 原生窗口按物理像素布局，配置值是逻辑像素；dpi_scale_ = dpi / 96。
  UINT dpi_ = 96;
  double dpi_scale_ = 1.0;

  double font_size_ = 38.0;
  double translation_font_size_ = 0.0;
  double opacity_ = 0.96;
  bool dragging_ = false;
  bool repositioning_ = false;
  bool rendering_ = false;
  POINT drag_start_cursor_{};
  POINT drag_start_window_{};
  uint32_t text_argb_ = 0xFFF6F7FF;
  uint32_t shadow_argb_ = 0x00000000;
  uint32_t stroke_argb_ = 0x00000000;
  double stroke_width_ = 0.0;
  uint32_t background_argb_ = 0x7A220A35;
  double background_radius_ = 22.0;
  double background_padding_ = 12.0;
  bool text_gradient_enabled_ = true;
  uint32_t text_gradient_start_argb_ = 0xFFFFD36E;
  uint32_t text_gradient_end_argb_ = 0xFFFF4D8D;
  double text_gradient_angle_ = 0.0;
  std::wstring font_family_ = L"Segoe UI";
  int text_align_ = 0;
  int font_weight_value_ = 400;

  double overlay_width_ = 980.0;
  double overlay_height_ = -1.0;
  bool auto_overlay_height_ = true;

  // 用户拖动后的位置，逻辑像素、相对当前显示器工作区。
  double custom_x_ = 0.0;
  double custom_y_ = 0.0;
  bool has_custom_position_ = false;
  std::wstring monitor_name_;

  HDC backbuffer_dc_ = nullptr;
  HBITMAP backbuffer_bitmap_ = nullptr;
  HGDIOBJ backbuffer_old_bitmap_ = nullptr;
  int backbuffer_width_ = 0;
  int backbuffer_height_ = 0;
  void* backbuffer_bits_ = nullptr;

  mutable std::wstring cached_text_for_measure_;
  mutable std::wstring cached_translation_for_measure_;
  mutable int cached_measure_width_ = 0;
  mutable int cached_measure_height_ = 0;

  Microsoft::WRL::ComPtr<ID2D1Factory> d2d_factory_;
  Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_factory_;
  Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> render_target_;
  Microsoft::WRL::ComPtr<IDWriteTextFormat> text_format_;
  Microsoft::WRL::ComPtr<IDWriteTextFormat> measure_text_format_;
  Microsoft::WRL::ComPtr<IDWriteTextFormat> translation_text_format_;
};

}  // namespace desktop_lyrics

#endif  // FLUTTER_PLUGIN_DESKTOP_LYRICS_OVERLAY_H_
