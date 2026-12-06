#include "desktop_lyrics_overlay.h"

#include <algorithm>
#include <cmath>

#include <pango/pangocairo.h>

namespace desktop_lyrics {

namespace {

constexpr guint kScrollTimerIntervalMs = 16;
constexpr double kScrollSpeed = 110.0;
constexpr gint64 kScrollEndPauseUs = 800 * 1000;

double Clamp(double value, double min, double max) {
  return std::max(min, std::min(max, value));
}

int RoundToInt(double value) {
  return static_cast<int>(std::lround(value));
}

}  // namespace

DesktopLyricsOverlay::DesktopLyricsOverlay() = default;

DesktopLyricsOverlay::~DesktopLyricsOverlay() { Dispose(); }

bool DesktopLyricsOverlay::Create() {
  if (window_ != nullptr) return true;

  if (auto_overlay_height_) {
    overlay_height_ = ComputeAutoOverlayHeight();
  }

  window_ = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  if (window_ == nullptr) return false;
  drawing_area_ = gtk_drawing_area_new();
  if (drawing_area_ == nullptr) {
    gtk_widget_destroy(window_);
    window_ = nullptr;
    return false;
  }

  gtk_widget_set_app_paintable(window_, TRUE);
  gtk_widget_set_app_paintable(drawing_area_, TRUE);
  gtk_window_set_decorated(GTK_WINDOW(window_), FALSE);
  gtk_window_set_skip_taskbar_hint(GTK_WINDOW(window_), TRUE);
  gtk_window_set_skip_pager_hint(GTK_WINDOW(window_), TRUE);
  gtk_window_set_type_hint(GTK_WINDOW(window_), GDK_WINDOW_TYPE_HINT_UTILITY);
  gtk_window_set_keep_above(GTK_WINDOW(window_), TRUE);
  gtk_window_set_accept_focus(GTK_WINDOW(window_), FALSE);
  gtk_window_set_resizable(GTK_WINDOW(window_), FALSE);
  gtk_window_set_default_size(GTK_WINDOW(window_), overlay_width_, overlay_height_);
  gtk_window_resize(GTK_WINDOW(window_), overlay_width_, overlay_height_);
  gtk_widget_set_size_request(drawing_area_, overlay_width_, overlay_height_);

  GdkScreen* screen = gtk_widget_get_screen(window_);
  if (screen != nullptr) {
    GdkVisual* visual = gdk_screen_get_rgba_visual(screen);
    if (visual != nullptr) {
      gtk_widget_set_visual(window_, visual);
    }
  }

  gtk_container_add(GTK_CONTAINER(window_), drawing_area_);
  gtk_widget_add_events(window_, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
                                     GDK_POINTER_MOTION_MASK);
  gtk_widget_add_events(drawing_area_, GDK_BUTTON_PRESS_MASK |
                                          GDK_BUTTON_RELEASE_MASK |
                                          GDK_POINTER_MOTION_MASK);

  g_signal_connect(window_, "button-press-event",
                   G_CALLBACK(DesktopLyricsOverlay::OnButtonPress), this);
  g_signal_connect(window_, "button-release-event",
                   G_CALLBACK(DesktopLyricsOverlay::OnButtonRelease), this);
  g_signal_connect(window_, "motion-notify-event",
                   G_CALLBACK(DesktopLyricsOverlay::OnMotion), this);
  g_signal_connect(drawing_area_, "button-press-event",
                   G_CALLBACK(DesktopLyricsOverlay::OnButtonPress), this);
  g_signal_connect(drawing_area_, "button-release-event",
                   G_CALLBACK(DesktopLyricsOverlay::OnButtonRelease), this);
  g_signal_connect(drawing_area_, "motion-notify-event",
                   G_CALLBACK(DesktopLyricsOverlay::OnMotion), this);
  g_signal_connect(drawing_area_, "draw", G_CALLBACK(DesktopLyricsOverlay::OnDraw),
                   this);
  g_signal_connect(window_, "delete-event", G_CALLBACK(+[](GtkWidget*,
                                                           GdkEvent*,
                                                           gpointer) -> gboolean {
                     return TRUE;
                   }),
                   nullptr);

  gtk_widget_show_all(window_);
  gtk_widget_hide(window_);
  applied_width_ = overlay_width_;
  applied_height_ = overlay_height_;
  ApplyWindowBehavior();
  ApplyGeometry();
  return true;
}

void DesktopLyricsOverlay::Show() {
  if (!enabled_ || current_line_.empty()) return;
  if (!Create()) return;
  UpdateWindowSize();
  gtk_widget_show(window_);
  ApplyGeometry();
  if (pending_show_idle_source_id_ != 0) {
    g_source_remove(pending_show_idle_source_id_);
    pending_show_idle_source_id_ = 0;
  }
  pending_show_idle_source_id_ = g_idle_add_full(
      G_PRIORITY_DEFAULT_IDLE,
      +[](gpointer user_data) -> gboolean {
        auto* self = static_cast<DesktopLyricsOverlay*>(user_data);
        if (self == nullptr) return G_SOURCE_REMOVE;
        self->pending_show_idle_source_id_ = 0;
        if (self->window_ == nullptr || self->current_line_.empty()) {
          return G_SOURCE_REMOVE;
        }
        self->UpdateWindowSize();
        self->ApplyGeometry();
        return G_SOURCE_REMOVE;
      },
      this, nullptr);
  GdkWindow* gdk_window = gtk_widget_get_window(window_);
  if (gdk_window != nullptr) gdk_window_raise(gdk_window);
  ApplyWindowBehavior();
  StartHoverTracking();
  RequestRepaint();
}

void DesktopLyricsOverlay::Hide() {
  dragging_ = false;
  StopHoverTracking();
  UpdateScrollTracking(false);
  background_visibility_ = 0.0;
  if (window_ != nullptr) gtk_widget_hide(window_);
}

void DesktopLyricsOverlay::Dispose() {
  StopHoverTracking();
  UpdateScrollTracking(false);
  ResetScroll();
  enabled_ = false;
  dragging_ = false;
  has_frame_ = false;
  background_visibility_ = 0.0;
  current_line_.clear();
  translation_.clear();
  tokens_.clear();
  cached_measure_line_.clear();
  cached_measure_translation_.clear();
  cached_measure_width_ = 0;
  cached_measure_height_ = 0;
  if (pending_show_idle_source_id_ != 0) {
    g_source_remove(pending_show_idle_source_id_);
    pending_show_idle_source_id_ = 0;
  }
  if (window_ != nullptr) {
    gtk_widget_destroy(window_);
    window_ = nullptr;
    drawing_area_ = nullptr;
    applied_width_ = 0;
    applied_height_ = 0;
  }
}

void DesktopLyricsOverlay::UpdateLyricFrame(
    const std::string& current_line,
    double line_progress,
    const std::vector<TokenSpan>& tokens,
    const std::string& translation) {
  const bool had_content = !current_line_.empty();
  const bool text_changed =
      current_line_ != current_line || translation_ != translation;
  has_frame_ = true;
  current_line_ = current_line;
  translation_ = translation;
  tokens_ = tokens;
  frame_line_progress_ = Clamp(line_progress, 0.0, 1.0);
  cached_measure_line_.clear();
  cached_measure_translation_.clear();
  cached_measure_width_ = 0;
  cached_measure_height_ = 0;
  // 换句后从行首开始滚动，避免新歌词沿用上一句的偏移。
  if (text_changed) ResetScroll();

  if (!enabled_) {
    if (window_ != nullptr) Hide();
    return;
  }

  const bool has_content = !current_line_.empty();
  if (had_content != has_content) {
    ApplyWindowBehavior();
  }

  if (!has_content) {
    // 不再因为空行隐藏窗口：窗口常驻，背景由悬停动画淡出。
    if (window_ != nullptr && gtk_widget_get_visible(window_)) {
      RequestRepaint();
    }
    return;
  }

  if (window_ == nullptr || !gtk_widget_get_visible(window_)) {
    Show();
    return;
  }
  const int previous_width = applied_width_;
  const int previous_height = applied_height_;
  UpdateWindowSize();
  if (applied_width_ != previous_width || applied_height_ != previous_height) {
    ApplyGeometry();
  }
  RequestRepaint();
}

void DesktopLyricsOverlay::UpdateConfig(const OverlayConfig& config) {
  enabled_ = config.enabled;
  click_through_ = config.click_through;
  font_size_ = Clamp(config.font_size, 12.0, 96.0);
  translation_font_size_ = config.translation_font_size;
  opacity_ = Clamp(config.opacity, 0.0, 1.0);
  text_argb_ = config.text_argb;
  shadow_argb_ = config.shadow_argb;
  stroke_argb_ = config.stroke_argb;
  stroke_width_ = Clamp(config.stroke_width, 0.0, 8.0);
  background_argb_ = config.background_argb;
  background_radius_ = Clamp(config.background_radius, 0.0, 48.0);
  background_padding_ = Clamp(config.background_padding, 0.0, 36.0);
  text_gradient_enabled_ = config.text_gradient_enabled;
  text_gradient_start_argb_ = config.text_gradient_start_argb;
  text_gradient_end_argb_ = config.text_gradient_end_argb;
  text_gradient_angle_ = config.text_gradient_angle;
  overlay_width_ = RoundToInt(Clamp(static_cast<double>(config.overlay_width),
                                    static_cast<double>(kMinOverlayWidth),
                                    static_cast<double>(kMaxOverlayWidth)));
  auto_overlay_height_ = config.overlay_height <= 0.0;
  overlay_height_ = auto_overlay_height_
                        ? ComputeAutoOverlayHeight()
                        : RoundToInt(Clamp(config.overlay_height,
                                           static_cast<double>(kMinOverlayHeight),
                                           static_cast<double>(kMaxOverlayHeight)));
  has_custom_position_ = config.has_position;
  position_is_window_driven_ = false;
  custom_x_ = config.overlay_x;
  custom_y_ = config.overlay_y;
  monitor_name_ = config.monitor_name;
  font_family_ = config.font_family.empty() ? "Sans" : config.font_family;
  text_align_ = std::max(0, std::min(2, config.text_align));
  font_weight_value_ = std::max(100, std::min(900, config.font_weight_value));

  cached_measure_line_.clear();
  cached_measure_translation_.clear();
  cached_measure_width_ = 0;
  cached_measure_height_ = 0;
  ResetScroll();

  if (!enabled_) {
    if (window_ != nullptr) Hide();
    return;
  }
  if (current_line_.empty()) {
    // 窗口保持常驻；空歌词时只把点击穿透打开，背景动画会自动淡出。
    if (window_ != nullptr) {
      ApplyWindowBehavior();
      if (gtk_widget_get_visible(window_)) RequestRepaint();
    }
    return;
  }
  if (!Create()) return;

  UpdateWindowSize();
  ApplyWindowBehavior();
  ApplyGeometry();
  Show();
}

OverlayPosition DesktopLyricsOverlay::GetPosition() const {
  OverlayPosition result;
  if (window_ == nullptr) return result;

  GdkDisplay* display = gtk_widget_get_display(window_);
  if (display == nullptr) return result;
  GdkWindow* gdk_window = gtk_widget_get_window(window_);
  GdkMonitor* monitor = nullptr;
  if (gdk_window != nullptr) {
    monitor = gdk_display_get_monitor_at_window(display, gdk_window);
  }
  if (monitor == nullptr) monitor = gdk_display_get_primary_monitor(display);
  if (monitor == nullptr && gdk_display_get_n_monitors(display) > 0) {
    monitor = gdk_display_get_monitor(display, 0);
  }
  if (monitor == nullptr) return result;

  GdkRectangle workarea{};
  gdk_monitor_get_workarea(monitor, &workarea);
  gint window_x = 0;
  gint window_y = 0;
  gtk_window_get_position(GTK_WINDOW(window_), &window_x, &window_y);

  result.x = static_cast<double>(window_x - workarea.x);
  result.y = static_cast<double>(window_y - workarea.y);
  result.monitor_name = MonitorNameFor(monitor);
  result.has_custom_position = has_custom_position_;
  return result;
}

void DesktopLyricsOverlay::UpdateWindowSize() {
  if (window_ == nullptr) return;
  const int width = overlay_width_;
  const int height =
      auto_overlay_height_ ? ComputeAutoOverlayHeight() : overlay_height_;
  overlay_height_ = height;
  if (width == applied_width_ && height == applied_height_) return;
  applied_width_ = width;
  applied_height_ = height;
  if (drawing_area_ != nullptr) {
    gtk_widget_set_size_request(drawing_area_, width, height);
  }
  gtk_window_set_default_size(GTK_WINDOW(window_), width, height);
  gtk_window_resize(GTK_WINDOW(window_), width, height);
}

void DesktopLyricsOverlay::ApplyGeometry() {
  if (window_ == nullptr) return;
  if (position_is_window_driven_) return;

  GdkMonitor* monitor = FindTargetMonitor();
  if (monitor == nullptr) return;

  GdkRectangle workarea{};
  gdk_monitor_get_workarea(monitor, &workarea);

  const int width = overlay_width_;
  const int height = overlay_height_;
  int left = 0;
  int top = 0;
  if (has_custom_position_) {
    left = workarea.x + RoundToInt(custom_x_);
    top = workarea.y + RoundToInt(custom_y_);
    // 恢复位置时显示器可能已经拔掉 / 分辨率变了，至少保证窗口有一部分可见。
    constexpr int kMinVisible = 80;
    left = std::max(workarea.x - width + kMinVisible,
                    std::min(left, workarea.x + workarea.width - kMinVisible));
    top = std::max(workarea.y,
                   std::min(top, workarea.y + workarea.height - 48));
  } else {
    left = workarea.x + (workarea.width - width) / 2;
    top = workarea.y + workarea.height - height - kBottomMargin;
  }
  gtk_window_move(GTK_WINDOW(window_), left, top);
}

void DesktopLyricsOverlay::PositionNearBottomCenter(bool force) {
  if (force) {
    has_custom_position_ = false;
    position_is_window_driven_ = false;
    custom_x_ = 0.0;
    custom_y_ = 0.0;
    monitor_name_.clear();
  }
  ApplyGeometry();
}

void DesktopLyricsOverlay::UpdateCustomPositionFromWindow() {
  if (window_ == nullptr) return;
  GdkDisplay* display = gtk_widget_get_display(window_);
  if (display == nullptr) return;
  GdkWindow* gdk_window = gtk_widget_get_window(window_);
  GdkMonitor* monitor = nullptr;
  if (gdk_window != nullptr) {
    monitor = gdk_display_get_monitor_at_window(display, gdk_window);
  }
  if (monitor == nullptr) monitor = gdk_display_get_primary_monitor(display);
  if (monitor == nullptr && gdk_display_get_n_monitors(display) > 0) {
    monitor = gdk_display_get_monitor(display, 0);
  }
  if (monitor == nullptr) return;

  GdkRectangle workarea{};
  gdk_monitor_get_workarea(monitor, &workarea);
  gint window_x = 0;
  gint window_y = 0;
  gtk_window_get_position(GTK_WINDOW(window_), &window_x, &window_y);
  custom_x_ = static_cast<double>(window_x - workarea.x);
  custom_y_ = static_cast<double>(window_y - workarea.y);
  monitor_name_ = MonitorNameFor(monitor);
  has_custom_position_ = true;
  position_is_window_driven_ = true;
}

GdkMonitor* DesktopLyricsOverlay::FindTargetMonitor() const {
  GdkDisplay* display = window_ != nullptr
                            ? gtk_widget_get_display(window_)
                            : gdk_display_get_default();
  if (display == nullptr) return nullptr;

  if (!monitor_name_.empty()) {
    const int count = gdk_display_get_n_monitors(display);
    for (int index = 0; index < count; ++index) {
      GdkMonitor* candidate = gdk_display_get_monitor(display, index);
      if (candidate != nullptr && MonitorNameFor(candidate) == monitor_name_) {
        return candidate;
      }
    }
  }
  if (window_ != nullptr) {
    GdkWindow* gdk_window = gtk_widget_get_window(window_);
    if (gdk_window != nullptr) {
      GdkMonitor* monitor =
          gdk_display_get_monitor_at_window(display, gdk_window);
      if (monitor != nullptr) return monitor;
    }
  }
  GdkMonitor* primary = gdk_display_get_primary_monitor(display);
  if (primary != nullptr) return primary;
  if (gdk_display_get_n_monitors(display) > 0) {
    return gdk_display_get_monitor(display, 0);
  }
  return nullptr;
}

std::string DesktopLyricsOverlay::MonitorNameFor(GdkMonitor* monitor) const {
  if (monitor == nullptr) return std::string();

  // GDK3 没有 connector 概念（gdk_monitor_get_connector 是 GDK4 API），
  // 只能用厂商 + 型号 + 序号拼一个跨进程稳定的标识；同名显示器靠序号区分。
  std::string name;
  const char* manufacturer = gdk_monitor_get_manufacturer(monitor);
  if (manufacturer != nullptr && manufacturer[0] != '\0') {
    name.append(manufacturer);
  }
  const char* model = gdk_monitor_get_model(monitor);
  if (model != nullptr && model[0] != '\0') {
    if (!name.empty()) name.push_back(' ');
    name.append(model);
  }

  GdkDisplay* display = gdk_monitor_get_display(monitor);
  if (display != nullptr) {
    const int count = gdk_display_get_n_monitors(display);
    for (int index = 0; index < count; ++index) {
      if (gdk_display_get_monitor(display, index) == monitor) {
        if (!name.empty()) name.push_back('#');
        name.append(std::to_string(index));
        break;
      }
    }
  }

  if (name.empty()) {
    GdkRectangle geometry{};
    gdk_monitor_get_geometry(monitor, &geometry);
    name = std::to_string(geometry.width) + "x" +
           std::to_string(geometry.height) + "+" + std::to_string(geometry.x) +
           "+" + std::to_string(geometry.y);
  }
  return name;
}

gboolean DesktopLyricsOverlay::OnDraw(GtkWidget*,
                                      cairo_t* cr,
                                      gpointer user_data) {
  return static_cast<DesktopLyricsOverlay*>(user_data)->Draw(cr);
}

gboolean DesktopLyricsOverlay::OnScrollTick(gpointer user_data) {
  auto* self = static_cast<DesktopLyricsOverlay*>(user_data);
  if (self == nullptr) return G_SOURCE_REMOVE;
  if (self->window_ == nullptr) {
    self->scroll_timer_source_id_ = 0;
    return G_SOURCE_REMOVE;
  }
  self->UpdateScrollAnimation();
  return G_SOURCE_CONTINUE;
}

void DesktopLyricsOverlay::ResetScroll() {
  scroll_offset_ = 0.0;
  scroll_max_offset_ = 0.0;
  scroll_direction_ = 1.0;
  scroll_overflow_ = false;
  scroll_pause_until_us_ = 0;
  scroll_last_tick_us_ = 0;
  UpdateScrollTracking(false);
}

void DesktopLyricsOverlay::UpdateScrollTracking(bool should_scroll) {
  if (should_scroll) {
    if (scroll_timer_source_id_ == 0) {
      scroll_last_tick_us_ = g_get_monotonic_time();
      scroll_timer_source_id_ =
          g_timeout_add(kScrollTimerIntervalMs, OnScrollTick, this);
    }
    return;
  }
  if (scroll_timer_source_id_ != 0) {
    g_source_remove(scroll_timer_source_id_);
    scroll_timer_source_id_ = 0;
  }
}

void DesktopLyricsOverlay::UpdateScrollAnimation() {
  if (window_ == nullptr || !gtk_widget_get_visible(window_)) {
    UpdateScrollTracking(false);
    return;
  }
  if (scroll_max_offset_ <= 0.5) {
    UpdateScrollTracking(false);
    return;
  }

  const gint64 now = g_get_monotonic_time();
  if (scroll_last_tick_us_ == 0 || now < scroll_last_tick_us_) {
    scroll_last_tick_us_ = now;
    return;
  }
  const double elapsed =
      static_cast<double>(now - scroll_last_tick_us_) / 1000000.0;
  scroll_last_tick_us_ = now;
  if (now < scroll_pause_until_us_) return;

  double next = scroll_offset_ + scroll_direction_ * kScrollSpeed * elapsed;
  if (next >= scroll_max_offset_) {
    next = scroll_max_offset_;
    scroll_direction_ = -1.0;
    scroll_pause_until_us_ = now + kScrollEndPauseUs;
  } else if (next <= 0.0) {
    next = 0.0;
    scroll_direction_ = 1.0;
    scroll_pause_until_us_ = now + kScrollEndPauseUs;
  }
  if (next == scroll_offset_) return;
  scroll_offset_ = next;
  RequestRepaint();
}

gboolean DesktopLyricsOverlay::OnHoverTick(gpointer user_data) {
  auto* self = static_cast<DesktopLyricsOverlay*>(user_data);
  if (self == nullptr) return G_SOURCE_REMOVE;
  if (self->window_ == nullptr) {
    self->hover_timer_source_id_ = 0;
    return G_SOURCE_REMOVE;
  }
  self->UpdateHoverAnimation();
  return G_SOURCE_CONTINUE;
}

gboolean DesktopLyricsOverlay::OnButtonPress(GtkWidget*,
                                             GdkEventButton* event,
                                             gpointer user_data) {
  auto* self = static_cast<DesktopLyricsOverlay*>(user_data);
  if (self == nullptr || event == nullptr) return FALSE;
  if (self->click_through_ || self->current_line_.empty()) return FALSE;
  if (event->button != 1) return FALSE;

  if (event->type == GDK_2BUTTON_PRESS) {
    self->has_custom_position_ = false;
    self->position_is_window_driven_ = false;
    self->PositionNearBottomCenter(true);
    return TRUE;
  }

  self->dragging_ = true;
  self->has_custom_position_ = true;
  self->position_is_window_driven_ = true;
  gtk_window_begin_move_drag(GTK_WINDOW(self->window_), static_cast<int>(event->button),
                             static_cast<int>(std::round(event->x_root)),
                             static_cast<int>(std::round(event->y_root)),
                             event->time);
  return TRUE;
}

gboolean DesktopLyricsOverlay::OnButtonRelease(GtkWidget*,
                                               GdkEventButton* event,
                                               gpointer user_data) {
  auto* self = static_cast<DesktopLyricsOverlay*>(user_data);
  if (self == nullptr || event == nullptr) return FALSE;
  if (event->button == 1) {
    if (self->dragging_) {
      self->UpdateCustomPositionFromWindow();
    }
    self->dragging_ = false;
  }
  return FALSE;
}

gboolean DesktopLyricsOverlay::OnMotion(GtkWidget*,
                                        GdkEventMotion* event,
                                        gpointer user_data) {
  auto* self = static_cast<DesktopLyricsOverlay*>(user_data);
  if (self == nullptr || event == nullptr) return FALSE;
  if (!self->dragging_ || self->click_through_) return FALSE;
  return TRUE;
}

}  // namespace desktop_lyrics
