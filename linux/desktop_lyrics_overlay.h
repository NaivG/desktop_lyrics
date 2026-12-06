#ifndef FLUTTER_PLUGIN_DESKTOP_LYRICS_OVERLAY_H_
#define FLUTTER_PLUGIN_DESKTOP_LYRICS_OVERLAY_H_

#include <gtk/gtk.h>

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
  std::string monitor_name;
  std::string font_family = "Sans";
  int text_align = 0;
  int font_weight_value = 400;
};

/// 覆盖层当前位置（逻辑像素，相对显示器工作区左上角）。
struct OverlayPosition {
  double x = 0.0;
  double y = 0.0;
  std::string monitor_name;
  bool has_custom_position = false;
};

/// 一个逐字/逐词片段。progress 是片段内部的局部进度。
struct TokenSpan {
  std::string text;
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

  void UpdateLyricFrame(const std::string& current_line,
                        double line_progress,
                        const std::vector<TokenSpan>& tokens,
                        const std::string& translation);
  void UpdateConfig(const OverlayConfig& config);
  OverlayPosition GetPosition() const;

 private:
  struct Rgba {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    double a = 0.0;
  };

  static constexpr int kBottomMargin = 120;
  static constexpr int kMinOverlayWidth = 480;
  static constexpr int kMaxOverlayWidth = 2600;
  static constexpr int kMinOverlayHeight = 90;
  static constexpr int kMaxOverlayHeight = 800;

  static gboolean OnDraw(GtkWidget* widget, cairo_t* cr, gpointer user_data);
  static gboolean OnHoverTick(gpointer user_data);
  static gboolean OnScrollTick(gpointer user_data);
  static gboolean OnButtonPress(GtkWidget* widget,
                                GdkEventButton* event,
                                gpointer user_data);
  static gboolean OnButtonRelease(GtkWidget* widget,
                                  GdkEventButton* event,
                                  gpointer user_data);
  static gboolean OnMotion(GtkWidget* widget,
                           GdkEventMotion* event,
                           gpointer user_data);

  gboolean Draw(cairo_t* cr);
  void UpdateWindowSize();
  void ApplyGeometry();
  void PositionNearBottomCenter(bool force = false);
  void UpdateCustomPositionFromWindow();
  GdkMonitor* FindTargetMonitor() const;
  std::string MonitorNameFor(GdkMonitor* monitor) const;
  void ApplyWindowBehavior();
  void StartHoverTracking();
  void StopHoverTracking();
  bool IsCursorOverOverlay() const;
  void UpdateHoverAnimation();
  void UpdateScrollAnimation();
  void UpdateScrollTracking(bool should_scroll);
  void ResetScroll();
  void RequestRepaint();
  Rgba ColorFromArgb(uint32_t argb) const;
  void SetColor(cairo_t* cr, uint32_t argb) const;
  void DrawRoundedRect(cairo_t* cr,
                       double x,
                       double y,
                       double width,
                       double height,
                       double radius) const;
  void DrawTextLayer(cairo_t* cr,
                     PangoLayout* layout,
                     double x,
                     double y,
                     double width,
                     double height,
                     bool use_gradient,
                     uint32_t fallback_argb) const;
  void DrawTextLayerClipped(cairo_t* cr,
                            PangoLayout* layout,
                            double x,
                            double y,
                            double width,
                            double height,
                            double clip_left,
                            double clip_right,
                            double clip_top,
                            double clip_height,
                            bool use_gradient,
                            uint32_t fallback_argb) const;
  int ComputeAutoOverlayHeight() const;

  GtkWidget* window_ = nullptr;
  GtkWidget* drawing_area_ = nullptr;

  std::string current_line_;
  std::string translation_;
  std::vector<TokenSpan> tokens_;
  double frame_line_progress_ = 1.0;
  bool has_frame_ = false;

  bool enabled_ = false;
  bool click_through_ = false;

  // 背景遮罩只在鼠标悬停时显示；窗口本身常驻，靠逐帧调整背景 alpha
  // 做淡入淡出，避免每句歌词隐藏/重建窗口造成闪烁。
  double background_visibility_ = 0.0;
  guint hover_timer_source_id_ = 0;

  // 歌词宽于可用区域时横向滚动（GTK 逻辑像素）。offset 在 0..max 之间
  // 来回，两端各停留一段时间方便看全首尾。
  bool scroll_overflow_ = false;
  double scroll_offset_ = 0.0;
  double scroll_max_offset_ = 0.0;
  double scroll_direction_ = 1.0;
  gint64 scroll_pause_until_us_ = 0;
  gint64 scroll_last_tick_us_ = 0;
  guint scroll_timer_source_id_ = 0;

  double font_size_ = 38.0;
  double translation_font_size_ = 0.0;
  double opacity_ = 0.96;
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
  std::string font_family_ = "Sans";
  int text_align_ = 0;
  int font_weight_value_ = 400;

  int overlay_width_ = 980;
  int overlay_height_ = 160;
  bool auto_overlay_height_ = true;
  int applied_width_ = 0;
  int applied_height_ = 0;

  // 用户拖动后的位置，逻辑像素、相对当前显示器工作区。
  double custom_x_ = 0.0;
  double custom_y_ = 0.0;
  bool has_custom_position_ = false;
  // 用户拖动后由窗口管理器维护位置；此时不要用缓存的 custom_x_/custom_y_
  // 再调用 gtk_window_move，否则部分 WM 不会回传按钮释放事件，位置会丢。
  bool position_is_window_driven_ = false;
  std::string monitor_name_;

  bool dragging_ = false;
  bool resizing_ = false;
  guint pending_show_idle_source_id_ = 0;

  mutable std::string cached_measure_line_;
  mutable std::string cached_measure_translation_;
  mutable int cached_measure_width_ = 0;
  mutable int cached_measure_height_ = 0;
};

}  // namespace desktop_lyrics

#endif  // FLUTTER_PLUGIN_DESKTOP_LYRICS_OVERLAY_H_
