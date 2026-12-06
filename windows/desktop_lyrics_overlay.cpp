#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "desktop_lyrics_overlay.h"

#include <algorithm>
#include <cmath>

namespace desktop_lyrics {
namespace {

constexpr const wchar_t kLyricsWindowClassName[] = L"DESKTOP_LYRICS_OVERLAY";
constexpr UINT_PTR kHoverTimerId = 0x4C595249;  // 'LYRI'
constexpr UINT kHoverTimerIntervalMs = 33;
constexpr UINT_PTR kScrollTimerId = 0x4C595253;  // 'LYRS'
constexpr UINT kScrollTimerIntervalMs = 16;
// 逻辑像素/秒；乘 dpi_scale_ 后用于物理像素世界。
constexpr double kScrollSpeedLogical = 110.0;
constexpr uint64_t kScrollEndPauseMs = 800;
constexpr double kBottomMargin = 120.0;
constexpr double kMinOverlayWidth = 480.0;
constexpr double kMaxOverlayWidth = 2600.0;
constexpr double kMinOverlayHeight = 90.0;
constexpr double kMaxOverlayHeight = 800.0;

template <typename T>
T ClampValue(T value, T min, T max) {
  return (std::max)(min, (std::min)(value, max));
}

int RoundToInt(double value) {
  return static_cast<int>(std::lround(value));
}

}  // namespace

DesktopLyricsOverlay::DesktopLyricsOverlay() = default;
DesktopLyricsOverlay::~DesktopLyricsOverlay() { Dispose(); }

bool DesktopLyricsOverlay::Create() {
  if (hwnd_) return true;

  WNDCLASSW wc{};
  wc.lpfnWndProc = DesktopLyricsOverlay::WndProc;
  wc.hInstance = GetModuleHandle(nullptr);
  wc.lpszClassName = kLyricsWindowClassName;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  RegisterClassW(&wc);

  const int initial_width = ScaledOverlayWidth();
  const int initial_height = ScaledOverlayHeight(initial_width);
  hwnd_ = CreateWindowExW(
      WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_NOACTIVATE |
          WS_EX_TRANSPARENT,
      kLyricsWindowClassName, L"DesktopLyrics", WS_POPUP, CW_USEDEFAULT,
      CW_USEDEFAULT, initial_width, initial_height, nullptr, nullptr,
      GetModuleHandle(nullptr), this);
  if (!hwnd_) return false;

  UpdateDpiScale();
  ApplyWindowStyles();
  ApplyGeometry();
  return true;
}

void DesktopLyricsOverlay::Show() {
  if (!enabled_ || current_line_.empty()) return;
  if (!hwnd_ && !Create()) return;
  if (!IsWindowVisible(hwnd_)) {
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    // 只在真正显示时重新声明置顶。旧实现每帧都 SetWindowPos(HWND_TOPMOST)，
    // 会和其他置顶窗口（例如 App 自己的 PiP）反复抢 Z 序。
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    // 隐藏窗口在 CW_USEDEFAULT 下可能按 96 DPI 报告；真正显示后再取一次
    // 所在显示器的 DPI，并重新排版。
    const double previous_scale = dpi_scale_;
    UpdateDpiScale();
    if (dpi_scale_ != previous_scale) {
      ResetTextFormats();
      cached_measure_width_ = 0;
      cached_measure_height_ = 0;
      ApplyGeometry();
    }
  }
  StartHoverTracking();
  ApplyWindowStyles();
  RequestRepaint();
}

void DesktopLyricsOverlay::Hide() {
  if (!hwnd_) return;
  dragging_ = false;
  StopHoverTracking();
  UpdateScrollTracking(false);
  background_visibility_ = 0.0;
  ShowWindow(hwnd_, SW_HIDE);
}

void DesktopLyricsOverlay::Dispose() {
  StopHoverTracking();
  UpdateScrollTracking(false);
  ResetScroll();
  ReleaseRenderTarget();
  ReleaseBackBuffer();
  ResetTextFormats();
  enabled_ = false;
  dragging_ = false;
  has_frame_ = false;
  background_visibility_ = 0.0;
  current_line_.clear();
  translation_.clear();
  tokens_.clear();
  cached_text_for_measure_.clear();
  cached_translation_for_measure_.clear();
  cached_measure_width_ = 0;
  cached_measure_height_ = 0;
  if (!hwnd_) return;
  DestroyWindow(hwnd_);
  hwnd_ = nullptr;
}

void DesktopLyricsOverlay::UpdateLyricFrame(
    const std::wstring& current_line,
    double line_progress,
    const std::vector<TokenSpan>& tokens,
    const std::wstring& translation) {
  const bool had_content = !current_line_.empty();
  const bool text_changed =
      current_line_ != current_line || translation_ != translation;
  has_frame_ = true;
  frame_line_progress_ = ClampValue(line_progress, 0.0, 1.0);
  current_line_ = current_line;
  translation_ = translation;
  tokens_ = tokens;
  cached_measure_width_ = 0;
  cached_measure_height_ = 0;
  // 换句后从行首开始滚动，避免新歌词沿用上一句的偏移。
  if (text_changed) ResetScroll();

  if (!enabled_) {
    if (hwnd_) Hide();
    return;
  }

  const bool has_content = !current_line_.empty();
  if (had_content != has_content) {
    ApplyWindowStyles();
  }

  if (!has_content) {
    // 不再因为空行隐藏窗口：窗口常驻，背景由悬停动画淡出。
    if (hwnd_ && IsWindowVisible(hwnd_)) RequestRepaint();
    return;
  }

  if (!hwnd_ && !Create()) return;
  if (!IsWindowVisible(hwnd_)) {
    Show();
  } else {
    RequestRepaint();
  }
}

void DesktopLyricsOverlay::UpdateConfig(const OverlayConfig& config) {
  enabled_ = config.enabled;
  click_through_ = config.click_through;
  font_size_ = ClampValue(config.font_size, 12.0, 96.0);
  translation_font_size_ = config.translation_font_size;
  opacity_ = ClampValue(config.opacity, 0.0, 1.0);
  text_argb_ = config.text_argb;
  shadow_argb_ = config.shadow_argb;
  stroke_argb_ = config.stroke_argb;
  stroke_width_ = ClampValue(config.stroke_width, 0.0, 8.0);
  background_argb_ = config.background_argb;
  background_radius_ = ClampValue(config.background_radius, 0.0, 48.0);
  background_padding_ = ClampValue(config.background_padding, 0.0, 36.0);
  text_gradient_enabled_ = config.text_gradient_enabled;
  text_gradient_start_argb_ = config.text_gradient_start_argb;
  text_gradient_end_argb_ = config.text_gradient_end_argb;
  text_gradient_angle_ = config.text_gradient_angle;
  overlay_width_ = ClampValue(config.overlay_width, kMinOverlayWidth,
                              kMaxOverlayWidth);
  auto_overlay_height_ = config.overlay_height <= 0.0;
  overlay_height_ = auto_overlay_height_
                        ? -1.0
                        : ClampValue(config.overlay_height, kMinOverlayHeight,
                                     kMaxOverlayHeight);
  has_custom_position_ = config.has_position;
  custom_x_ = config.overlay_x;
  custom_y_ = config.overlay_y;
  monitor_name_ = config.monitor_name;
  font_family_ = config.font_family.empty() ? L"Segoe UI" : config.font_family;
  text_align_ = ClampValue(config.text_align, 0, 2);
  font_weight_value_ = ClampValue(config.font_weight_value, 100, 900);

  ResetTextFormats();
  ResetScroll();
  cached_text_for_measure_.clear();
  cached_translation_for_measure_.clear();
  cached_measure_width_ = 0;
  cached_measure_height_ = 0;

  if (!enabled_) {
    if (hwnd_) Hide();
    return;
  }
  if (current_line_.empty()) {
    // 窗口保持常驻；空歌词时只把点击穿透打开，背景动画会自动淡出。
    if (hwnd_) {
      ApplyWindowStyles();
      if (IsWindowVisible(hwnd_)) RequestRepaint();
    }
    return;
  }
  if (!hwnd_ && !Create()) return;

  ApplyWindowStyles();
  ApplyGeometry();
  Show();
}

OverlayPosition DesktopLyricsOverlay::GetPosition() const {
  OverlayPosition result;
  if (!hwnd_) return result;

  HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
  MONITORINFO info{};
  info.cbSize = sizeof(info);
  if (!GetMonitorInfoW(monitor, &info)) return result;

  RECT rect{};
  if (!GetWindowRect(hwnd_, &rect)) return result;

  result.monitor_name = MonitorNameFor(monitor);
  result.x =
      static_cast<double>(rect.left - info.rcWork.left) / dpi_scale_;
  result.y = static_cast<double>(rect.top - info.rcWork.top) / dpi_scale_;
  result.has_custom_position = has_custom_position_;
  return result;
}

void DesktopLyricsOverlay::UpdateDpiScale() {
  if (!hwnd_) return;
  UINT dpi = GetDpiForWindow(hwnd_);
  if (dpi == 0) dpi = 96;
  dpi_ = dpi;
  dpi_scale_ = static_cast<double>(dpi_) / 96.0;
}

void DesktopLyricsOverlay::ApplyGeometry() {
  if (!hwnd_ || repositioning_) return;
  repositioning_ = true;

  HMONITOR monitor = FindTargetMonitor();
  MONITORINFO info{};
  info.cbSize = sizeof(info);
  if (!GetMonitorInfoW(monitor, &info)) {
    repositioning_ = false;
    return;
  }

  // 目标显示器可能和窗口当前所在显示器不同（恢复上次拖动位置 / 多屏），
  // 先按目标显示器的有效 DPI 重新缩放，再算窗口尺寸。
  UINT dpi_x = 96;
  UINT dpi_y = 96;
  if (SUCCEEDED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi_x, &dpi_y)) &&
      dpi_x > 0) {
    if (dpi_x != dpi_) {
      dpi_ = dpi_x;
      dpi_scale_ = static_cast<double>(dpi_) / 96.0;
      ResetTextFormats();
      cached_measure_width_ = 0;
      cached_measure_height_ = 0;
    }
  } else {
    // 某些远程桌面 / 旧 Shcore 环境下 GetDpiForMonitor 会返回 E_HANDLE。
    // 窗口已经创建出来，退回 GetDpiForWindow。
    const double previous_scale = dpi_scale_;
    UpdateDpiScale();
    if (dpi_scale_ != previous_scale) {
      ResetTextFormats();
      cached_measure_width_ = 0;
      cached_measure_height_ = 0;
    }
  }

  const int width = ScaledOverlayWidth();
  const int height = ScaledOverlayHeight(width);
  const int work_width = info.rcWork.right - info.rcWork.left;
  const int work_height = info.rcWork.bottom - info.rcWork.top;

  int left = 0;
  int top = 0;
  if (has_custom_position_) {
    left = info.rcWork.left + RoundToInt(custom_x_ * dpi_scale_);
    top = info.rcWork.top + RoundToInt(custom_y_ * dpi_scale_);
    // 恢复位置时显示器可能已经拔掉 / 分辨率变了，至少保证窗口有一部分可见。
    const int min_visible = RoundToInt(80.0 * dpi_scale_);
    left = ClampValue<int>(left,
                           static_cast<int>(info.rcWork.left) - width +
                               min_visible,
                           static_cast<int>(info.rcWork.right) - min_visible);
    top = ClampValue<int>(
        top, static_cast<int>(info.rcWork.top),
        static_cast<int>(info.rcWork.bottom) -
            RoundToInt(48.0 * dpi_scale_));
  } else {
    left = info.rcWork.left + (work_width - width) / 2;
    top = info.rcWork.top + work_height - height -
          RoundToInt(kBottomMargin * dpi_scale_);
  }

  SetWindowPos(hwnd_, HWND_TOPMOST, left, top, width, height, SWP_NOACTIVATE);
  repositioning_ = false;
}

void DesktopLyricsOverlay::PositionNearBottomCenter(bool force) {
  if (force) {
    has_custom_position_ = false;
    custom_x_ = 0.0;
    custom_y_ = 0.0;
    monitor_name_.clear();
  }
  ApplyGeometry();
}

void DesktopLyricsOverlay::UpdateCustomPositionFromWindow() {
  if (!hwnd_) return;
  HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
  MONITORINFO info{};
  info.cbSize = sizeof(info);
  if (!GetMonitorInfoW(monitor, &info)) return;
  RECT rect{};
  if (!GetWindowRect(hwnd_, &rect)) return;

  UpdateDpiScale();
  monitor_name_ = MonitorNameFor(monitor);
  custom_x_ = static_cast<double>(rect.left - info.rcWork.left) / dpi_scale_;
  custom_y_ = static_cast<double>(rect.top - info.rcWork.top) / dpi_scale_;
  has_custom_position_ = true;
}

HMONITOR DesktopLyricsOverlay::FindTargetMonitor() const {
  if (!monitor_name_.empty()) {
    struct Search {
      const std::wstring* name;
      HMONITOR monitor;
    };
    Search search{&monitor_name_, nullptr};
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
          auto* current = reinterpret_cast<Search*>(data);
          MONITORINFOEXW info{};
          info.cbSize = sizeof(info);
          if (GetMonitorInfoW(monitor, &info) &&
              *current->name == info.szDevice) {
            current->monitor = monitor;
            return FALSE;
          }
          return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    if (search.monitor) return search.monitor;
  }
  if (hwnd_) return MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
  return MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
}

std::wstring DesktopLyricsOverlay::MonitorNameFor(HMONITOR monitor) const {
  MONITORINFOEXW info{};
  info.cbSize = sizeof(info);
  if (!GetMonitorInfoW(monitor, &info)) return std::wstring();
  return std::wstring(info.szDevice);
}

int DesktopLyricsOverlay::ScaledOverlayWidth() const {
  const int width = RoundToInt(
      ClampValue(overlay_width_, kMinOverlayWidth, kMaxOverlayWidth) *
      dpi_scale_);
  return (std::max)(width, 1);
}

int DesktopLyricsOverlay::ScaledOverlayHeight(int width) const {
  if (auto_overlay_height_) {
    return (std::max)(ComputeAutoOverlayHeight(width), 1);
  }
  const int height = RoundToInt(
      ClampValue(overlay_height_, kMinOverlayHeight, kMaxOverlayHeight) *
      dpi_scale_);
  return (std::max)(height, 1);
}

int DesktopLyricsOverlay::ComputeAutoOverlayHeight(int width) const {
  if (width <= 0) return RoundToInt(kMinOverlayHeight * dpi_scale_);
  const std::wstring sample =
      current_line_.empty() ? std::wstring(L"Ag") : current_line_;
  if (sample == cached_text_for_measure_ &&
      translation_ == cached_translation_for_measure_ &&
      width == cached_measure_width_ && cached_measure_height_ > 0) {
    return cached_measure_height_;
  }

  auto self = const_cast<DesktopLyricsOverlay*>(this);
  if (!self->EnsureFactories() || !self->EnsureTextFormats()) {
    return RoundToInt(kMinOverlayHeight * dpi_scale_);
  }

  const double stroke = stroke_width_ * dpi_scale_;
  const double horizontal_padding = 24.0 * dpi_scale_;
  const double vertical_padding = 8.0 * dpi_scale_;
  const float layout_width = static_cast<float>(
      (std::max)(width - (horizontal_padding + stroke) * 2.0, 120.0));

  float main_height = static_cast<float>(font_size_ * dpi_scale_ * 1.2);
  Microsoft::WRL::ComPtr<IDWriteTextLayout> main_layout;
  if (SUCCEEDED(dwrite_factory_->CreateTextLayout(
          sample.c_str(), static_cast<UINT32>(sample.size()),
          measure_text_format_.Get(), layout_width, 2048.0f, &main_layout)) &&
      main_layout) {
    DWRITE_TEXT_METRICS metrics{};
    if (SUCCEEDED(main_layout->GetMetrics(&metrics))) {
      main_height = (std::max)(
          metrics.height, static_cast<float>(font_size_ * dpi_scale_));
    }
  }

  float translation_height = 0.0f;
  if (!translation_.empty() && translation_text_format_) {
    Microsoft::WRL::ComPtr<IDWriteTextLayout> translation_layout;
    if (SUCCEEDED(dwrite_factory_->CreateTextLayout(
            translation_.c_str(), static_cast<UINT32>(translation_.size()),
            translation_text_format_.Get(), layout_width, 2048.0f,
            &translation_layout)) &&
        translation_layout) {
      DWRITE_TEXT_METRICS metrics{};
      if (SUCCEEDED(translation_layout->GetMetrics(&metrics))) {
        translation_height = metrics.height;
      }
    }
  }

  const double gap = translation_height > 0.0f ? 6.0 * dpi_scale_ : 0.0;
  const double content_height =
      static_cast<double>(main_height) + gap +
      static_cast<double>(translation_height) + vertical_padding * 2.0 +
      stroke * 2.0 + background_padding_ * 2.0 + 4.0 * dpi_scale_;
  const int resolved_height =
      RoundToInt(ClampValue(content_height, kMinOverlayHeight * dpi_scale_,
                            kMaxOverlayHeight * dpi_scale_));
  cached_text_for_measure_ = sample;
  cached_translation_for_measure_ = translation_;
  cached_measure_width_ = width;
  cached_measure_height_ = resolved_height;
  return resolved_height;
}

LRESULT CALLBACK DesktopLyricsOverlay::WndProc(HWND hwnd,
                                               UINT message,
                                               WPARAM wparam,
                                               LPARAM lparam) {
  DesktopLyricsOverlay* self = nullptr;
  if (message == WM_NCCREATE) {
    auto* create_struct = reinterpret_cast<CREATESTRUCTW*>(lparam);
    self = static_cast<DesktopLyricsOverlay*>(create_struct->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<DesktopLyricsOverlay*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self) return DefWindowProcW(hwnd, message, wparam, lparam);
  return self->HandleMessage(hwnd, message, wparam, lparam);
}

LRESULT DesktopLyricsOverlay::HandleMessage(HWND hwnd,
                                            UINT message,
                                            WPARAM wparam,
                                            LPARAM lparam) {
  switch (message) {
    case WM_ERASEBKGND:
      return 1;
    case WM_TIMER:
      if (wparam == kHoverTimerId) {
        UpdateHoverAnimation();
        return 0;
      }
      if (wparam == kScrollTimerId) {
        UpdateScrollAnimation();
        return 0;
      }
      break;
    case WM_NCHITTEST:
      return (click_through_ || current_line_.empty()) ? HTTRANSPARENT
                                                       : HTCLIENT;
    case WM_LBUTTONDBLCLK:
      PositionNearBottomCenter(true);
      return 0;
    case WM_LBUTTONDOWN:
      if (!click_through_) {
        dragging_ = true;
        GetCursorPos(&drag_start_cursor_);
        RECT window_rect{};
        GetWindowRect(hwnd, &window_rect);
        drag_start_window_.x = window_rect.left;
        drag_start_window_.y = window_rect.top;
        SetCapture(hwnd);
      }
      return 0;
    case WM_MOUSEMOVE:
      if (dragging_ && !click_through_ && (wparam & MK_LBUTTON)) {
        POINT cursor{};
        GetCursorPos(&cursor);
        const int delta_x = cursor.x - drag_start_cursor_.x;
        const int delta_y = cursor.y - drag_start_cursor_.y;
        const int left = drag_start_window_.x + delta_x;
        const int top = drag_start_window_.y + delta_y;
        has_custom_position_ = true;
        SetWindowPos(hwnd, HWND_TOPMOST, left, top, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE);
      }
      return 0;
    case WM_LBUTTONUP:
      if (dragging_) {
        dragging_ = false;
        ReleaseCapture();
        UpdateCustomPositionFromWindow();
      }
      return 0;
    case WM_DISPLAYCHANGE:
      UpdateDpiScale();
      ResetTextFormats();
      cached_measure_width_ = 0;
      cached_measure_height_ = 0;
      ApplyGeometry();
      RequestRepaint();
      return 0;
    case WM_DPICHANGED:
      UpdateDpiScale();
      ResetTextFormats();
      cached_measure_width_ = 0;
      cached_measure_height_ = 0;
      ApplyGeometry();
      RequestRepaint();
      return 0;
    case WM_EXITSIZEMOVE:
      // 程序化 SetWindowPos 不会走到这里；只有用户/系统移动窗口时才记录。
      if (!repositioning_ && has_custom_position_) {
        UpdateCustomPositionFromWindow();
      }
      return 0;
    case WM_PAINT: {
      PAINTSTRUCT ps{};
      BeginPaint(hwnd, &ps);
      EndPaint(hwnd, &ps);
      RenderLayeredWindow();
      return 0;
    }
  }
  return DefWindowProcW(hwnd, message, wparam, lparam);
}

void DesktopLyricsOverlay::RequestRepaint() {
  if (!hwnd_ || !IsWindowVisible(hwnd_)) return;
  RenderLayeredWindow();
}

void DesktopLyricsOverlay::StartHoverTracking() {
  if (!hwnd_ || hover_tracking_) return;
  // 点击穿透窗口收不到 WM_MOUSEMOVE，统一用定时器轮询光标位置，
  // 保证锁定/解锁两种状态下悬停表现一致。
  hover_tracking_ =
      SetTimer(hwnd_, kHoverTimerId, kHoverTimerIntervalMs, nullptr) != 0;
}

void DesktopLyricsOverlay::StopHoverTracking() {
  if (!hover_tracking_) return;
  if (hwnd_) KillTimer(hwnd_, kHoverTimerId);
  hover_tracking_ = false;
}

bool DesktopLyricsOverlay::IsCursorOverOverlay() const {
  if (!hwnd_ || current_line_.empty() || !IsWindowVisible(hwnd_)) return false;
  POINT cursor{};
  if (!GetCursorPos(&cursor)) return false;
  RECT rect{};
  if (!GetWindowRect(hwnd_, &rect)) return false;
  return PtInRect(&rect, cursor) != FALSE;
}

void DesktopLyricsOverlay::UpdateHoverAnimation() {
  if (!hwnd_ || !IsWindowVisible(hwnd_)) {
    background_visibility_ = 0.0;
    return;
  }

  const double target = IsCursorOverOverlay() ? 1.0 : 0.0;
  const double previous = background_visibility_;
  if (target > background_visibility_) {
    background_visibility_ = (std::min)(1.0, background_visibility_ + 0.16);
  } else if (target < background_visibility_) {
    background_visibility_ = (std::max)(0.0, background_visibility_ - 0.11);
  }
  if (background_visibility_ != previous) RequestRepaint();
}

void DesktopLyricsOverlay::ResetScroll() {
  scroll_offset_ = 0.0;
  scroll_max_offset_ = 0.0;
  scroll_direction_ = 1.0;
  scroll_overflow_ = false;
  scroll_pause_until_ms_ = 0;
  scroll_last_tick_ms_ = 0;
  UpdateScrollTracking(false);
}

void DesktopLyricsOverlay::UpdateScrollTracking(bool should_scroll) {
  if (should_scroll) {
    if (!scroll_tracking_ && hwnd_) {
      scroll_last_tick_ms_ = GetTickCount64();
      scroll_tracking_ =
          SetTimer(hwnd_, kScrollTimerId, kScrollTimerIntervalMs, nullptr) != 0;
    }
    return;
  }
  if (scroll_tracking_ && hwnd_) {
    KillTimer(hwnd_, kScrollTimerId);
  }
  scroll_tracking_ = false;
}

void DesktopLyricsOverlay::UpdateScrollAnimation() {
  if (!hwnd_ || !IsWindowVisible(hwnd_)) {
    UpdateScrollTracking(false);
    return;
  }
  if (scroll_max_offset_ <= 0.5) {
    UpdateScrollTracking(false);
    return;
  }

  const uint64_t now = GetTickCount64();
  if (scroll_last_tick_ms_ == 0 || now < scroll_last_tick_ms_) {
    scroll_last_tick_ms_ = now;
    return;
  }
  const double elapsed =
      static_cast<double>(now - scroll_last_tick_ms_) / 1000.0;
  scroll_last_tick_ms_ = now;
  if (now < scroll_pause_until_ms_) return;

  const double speed = kScrollSpeedLogical * dpi_scale_;
  double next = scroll_offset_ + scroll_direction_ * speed * elapsed;
  if (next >= scroll_max_offset_) {
    next = scroll_max_offset_;
    scroll_direction_ = -1.0;
    scroll_pause_until_ms_ = now + kScrollEndPauseMs;
  } else if (next <= 0.0) {
    next = 0.0;
    scroll_direction_ = 1.0;
    scroll_pause_until_ms_ = now + kScrollEndPauseMs;
  }
  if (next == scroll_offset_) return;
  scroll_offset_ = next;
  RequestRepaint();
}

void DesktopLyricsOverlay::ApplyWindowStyles() {
  if (!hwnd_) return;
  LONG_PTR style = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
  // 空歌词时窗口仍在（常驻），但必须整块穿透，否则会挡住桌面点击。
  if (click_through_ || current_line_.empty()) {
    style |= WS_EX_TRANSPARENT;
  } else {
    style &= ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT);
  }
  SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, style);
}

}  // namespace desktop_lyrics
