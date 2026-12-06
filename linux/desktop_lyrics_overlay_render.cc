#include "desktop_lyrics_overlay.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include <pango/pangocairo.h>

namespace desktop_lyrics {

namespace {

constexpr guint kHoverTimerIntervalMs = 33;
constexpr double kTextHorizontalPadding = 24.0;
constexpr double kTextVerticalPadding = 8.0;
constexpr double kTranslationGap = 6.0;
constexpr double kShadowOffset = 2.5;
constexpr double kPi = 3.14159265358979323846;
// 新歌词先在行首停留一段时间，方便看清开头再开始滚动。
constexpr gint64 kScrollStartPauseUs = 1000 * 1000;

double Clamp(double value, double min, double max) {
  return std::max(min, std::min(max, value));
}

PangoLayout* CreateLayout(cairo_t* cr,
                          const std::string& text,
                          const std::string& font_family,
                          double font_size,
                          int font_weight) {
  if (cr == nullptr) return nullptr;
  PangoLayout* layout = pango_cairo_create_layout(cr);
  if (layout == nullptr) return nullptr;
  pango_layout_set_text(layout, text.c_str(), -1);
  pango_layout_set_single_paragraph_mode(layout, TRUE);
  // 自然宽度：超出窗口的部分由绘制阶段滚动/裁切，不交给 Pango 省略。
  pango_layout_set_width(layout, -1);

  PangoFontDescription* desc = pango_font_description_new();
  pango_font_description_set_family(desc, font_family.c_str());
  pango_font_description_set_size(
      desc, static_cast<int>(std::round(font_size * PANGO_SCALE)));
  pango_font_description_set_weight(desc,
                                    static_cast<PangoWeight>(font_weight));
  pango_layout_set_font_description(layout, desc);
  pango_font_description_free(desc);
  return layout;
}

uint32_t DimmedArgb(uint32_t argb, uint32_t minimum_alpha) {
  const uint32_t alpha = (argb >> 24) & 0xFFU;
  const uint32_t softened = std::max(alpha / 2, minimum_alpha);
  return (argb & 0x00FFFFFFU) | (softened << 24);
}

}  // namespace

gboolean DesktopLyricsOverlay::Draw(cairo_t* cr) {
  if (cr == nullptr || !enabled_) return FALSE;

  GtkAllocation allocation{};
  gtk_widget_get_allocation(drawing_area_, &allocation);
  double width = static_cast<double>(allocation.width);
  double height = static_cast<double>(allocation.height);
  if (width < overlay_width_ * 0.6 || height < overlay_height_ * 0.6) {
    // Some Wayland compositors can transiently report a very small allocation
    // for undecorated windows; keep sizing sticky to config.
    if (!resizing_) {
      resizing_ = true;
      UpdateWindowSize();
      if (window_ != nullptr) {
        gtk_window_resize(GTK_WINDOW(window_), overlay_width_, overlay_height_);
      }
      if (drawing_area_ != nullptr) {
        gtk_widget_queue_draw(drawing_area_);
      }
      resizing_ = false;
    }
    return FALSE;
  }
  if (width <= 0 || height <= 0) return FALSE;

  cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
  cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.0);
  cairo_paint(cr);
  cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

  const double pad = background_padding_;
  Rgba background_color = ColorFromArgb(background_argb_);
  background_color.a *= opacity_ * background_visibility_;
  if (background_color.a > 0.001) {
    cairo_set_source_rgba(cr, background_color.r, background_color.g,
                          background_color.b, background_color.a);
    DrawRoundedRect(cr, pad, pad, width - pad * 2.0, height - pad * 2.0,
                    background_radius_);
    cairo_fill(cr);
  }

  if (current_line_.empty()) return FALSE;

  // 背景遮罩只在悬停时可见；遮罩淡出后白字在浅色壁纸上会失去对比度。
  // 让黑色描边随遮罩透明度反向淡入：遮罩足够明显时不加描边，遮罩接近
  // 透明时描边完整显示。0.35 是遮罩仍能提供足够底色的阈值。
  const double auto_stroke_strength =
      Clamp((0.35 - background_color.a) / 0.35, 0.0, 1.0);
  const uint32_t auto_stroke_alpha =
      static_cast<uint32_t>(std::lround(216.0 * auto_stroke_strength));
  auto draw_auto_stroke = [&](PangoLayout* text_layout, double x, double y,
                              double radius) {
    if (auto_stroke_alpha == 0 || text_layout == nullptr) return;
    cairo_save(cr);
    cairo_translate(cr, x, y);
    pango_cairo_layout_path(cr, text_layout);
    SetColor(cr, (auto_stroke_alpha << 24) | 0x000000U);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_width(cr, radius * 2.0);
    cairo_stroke(cr);
    cairo_restore(cr);
  };

  const double area_x = kTextHorizontalPadding;
  const double area_y = kTextVerticalPadding;
  const double area_width =
      std::max(8.0, width - kTextHorizontalPadding * 2.0);
  const double area_height =
      std::max(8.0, height - kTextVerticalPadding * 2.0);

  PangoLayout* layout = CreateLayout(cr, current_line_, font_family_, font_size_,
                                     font_weight_value_);
  if (layout == nullptr) return FALSE;

  int main_height = 0;
  pango_layout_get_pixel_size(layout, nullptr, &main_height);
  PangoRectangle main_logical{};
  pango_layout_get_pixel_extents(layout, nullptr, &main_logical);
  const double main_width = static_cast<double>(main_logical.width);

  PangoLayout* translation_layout = nullptr;
  int translation_height = 0;
  double translation_width = 0.0;
  if (!translation_.empty()) {
    const double translation_size =
        translation_font_size_ > 0.0 ? translation_font_size_
                                     : font_size_ * 0.55;
    translation_layout =
        CreateLayout(cr, translation_, font_family_, translation_size, 400);
    if (translation_layout != nullptr) {
      pango_layout_get_pixel_size(translation_layout, nullptr,
                                  &translation_height);
      PangoRectangle translation_logical{};
      pango_layout_get_pixel_extents(translation_layout, nullptr,
                                     &translation_logical);
      translation_width = static_cast<double>(translation_logical.width);
    }
  }

  const double gap = translation_height > 0 ? kTranslationGap : 0.0;
  const double block_height =
      static_cast<double>(main_height) +
      (translation_height > 0
           ? gap + static_cast<double>(translation_height)
           : 0.0);
  const double block_top =
      area_y + std::max(0.0, (area_height - block_height) * 0.5);
  const double main_y = block_top;

  // 任意一行宽于可用区域时横向来回滚动。文字仍按自然宽度排版，只移动
  // 绘制起点；视口裁切负责隐藏超出部分。
  const double required_scroll = std::max(
      main_width > area_width ? main_width - area_width : 0.0,
      translation_width > area_width ? translation_width - area_width : 0.0);
  const bool needs_scroll = required_scroll > 0.5;
  if (needs_scroll) {
    if (!scroll_overflow_) {
      scroll_offset_ = 0.0;
      scroll_direction_ = 1.0;
      scroll_pause_until_us_ = g_get_monotonic_time() + kScrollStartPauseUs;
    }
    scroll_max_offset_ = required_scroll;
    scroll_offset_ = Clamp(scroll_offset_, 0.0, scroll_max_offset_);
  } else {
    scroll_offset_ = 0.0;
    scroll_max_offset_ = 0.0;
    scroll_direction_ = 1.0;
  }
  scroll_overflow_ = needs_scroll;
  UpdateScrollTracking(needs_scroll);

  auto place_text = [&](double text_width, double overflow) {
    if (overflow > 0.5) {
      return area_x - std::min(scroll_offset_, overflow);
    }
    double left = area_x;
    if (text_align_ == 1) {
      left += (area_width - text_width) * 0.5;
    } else if (text_align_ == 2) {
      left = area_x + area_width - text_width;
    }
    return left;
  };

  const double main_overflow =
      main_width > area_width ? main_width - area_width : 0.0;
  const double main_draw_x = place_text(main_width, main_overflow);
  const double text_left =
      main_draw_x + static_cast<double>(main_logical.x);
  const double text_right = text_left + main_width;
  const double translation_overflow =
      translation_width > area_width ? translation_width - area_width : 0.0;
  const double translation_draw_x =
      place_text(translation_width, translation_overflow);
  const double translation_y = main_y + main_height + kTranslationGap;

  cairo_save(cr);
  cairo_rectangle(cr, area_x, area_y, area_width, area_height);
  cairo_clip(cr);

  if (((shadow_argb_ >> 24) & 0xFFU) > 0U) {
    cairo_save(cr);
    SetColor(cr, shadow_argb_);
    cairo_translate(cr, main_draw_x + kShadowOffset, main_y + kShadowOffset);
    pango_cairo_show_layout(cr, layout);
    cairo_restore(cr);
  }

  draw_auto_stroke(layout, main_draw_x, main_y,
                   Clamp(font_size_ * 0.05, 1.2, 3.0));

  if (stroke_width_ > 0.01 && ((stroke_argb_ >> 24) & 0xFFU) > 0U) {
    cairo_save(cr);
    cairo_translate(cr, main_draw_x, main_y);
    pango_cairo_layout_path(cr, layout);
    const double visible_width = std::max(stroke_width_, 1.1);
    const uint32_t glow_argb =
        (stroke_argb_ & 0x00FFFFFFU) | (static_cast<uint32_t>(0x66) << 24);
    SetColor(cr, glow_argb);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_width(cr, visible_width + 1.0);
    cairo_stroke_preserve(cr);
    SetColor(cr, stroke_argb_);
    cairo_set_line_width(cr, visible_width);
    cairo_stroke(cr);
    cairo_restore(cr);
  }

  std::string joined_tokens;
  if (!tokens_.empty()) {
    joined_tokens.reserve(current_line_.size());
    for (const auto& token : tokens_) joined_tokens += token.text;
  }
  const bool has_tokens = !tokens_.empty() && joined_tokens == current_line_;

  const bool has_progress = has_frame_ && frame_line_progress_ < 0.999;
  if (has_tokens) {
    const uint32_t base_argb =
        text_gradient_enabled_ ? text_gradient_start_argb_ : text_argb_;
    DrawTextLayer(cr, layout, main_draw_x, main_y, area_width,
                  static_cast<double>(main_height), false,
                  DimmedArgb(base_argb, 0x88));

    auto x_at = [&](int byte_index, double fallback) -> double {
      PangoRectangle position{};
      pango_layout_index_to_pos(layout, byte_index, &position);
      if (position.width == 0 && position.height == 0 && byte_index > 0) {
        return fallback;
      }
      return main_draw_x + static_cast<double>(position.x) / PANGO_SCALE;
    };

    std::vector<double> starts(tokens_.size(), text_left);
    std::vector<double> ends(tokens_.size(), text_left);
    int offset = 0;
    const int text_length = static_cast<int>(current_line_.size());
    for (size_t index = 0; index < tokens_.size(); ++index) {
      const double start = x_at(offset, text_left);
      offset += static_cast<int>(tokens_[index].text.size());
      const double end =
          offset >= text_length ? text_right : x_at(offset, text_right);
      starts[index] = start;
      ends[index] =
          end > start ? end : start + 1.0;
    }

    double sung_right = text_left;
    double partial_left = 0.0;
    double partial_right = 0.0;
    bool has_partial = false;
    for (size_t index = 0; index < tokens_.size(); ++index) {
      const double progress = Clamp(tokens_[index].progress, 0.0, 1.0);
      if (progress >= 0.999) {
        sung_right = ends[index];
        continue;
      }
      if (progress > 0.001) {
        partial_left = starts[index];
        partial_right =
            starts[index] + (ends[index] - starts[index]) * progress;
        has_partial = true;
      }
      // 后续 token 的 progress 只对它们自己有效；不能把前一个 token 的
      // 1.0 继续往后带，否则「第一段唱完、后面还没唱」会显示成整行全亮。
      break;
    }

    if (sung_right > text_left) {
      DrawTextLayerClipped(cr, layout, main_draw_x, main_y, area_width,
                           static_cast<double>(main_height), text_left,
                           sung_right, main_y, static_cast<double>(main_height),
                           text_gradient_enabled_, text_argb_);
    }
    if (has_partial) {
      DrawTextLayerClipped(cr, layout, main_draw_x, main_y, area_width,
                           static_cast<double>(main_height), partial_left,
                           partial_right, main_y,
                           static_cast<double>(main_height),
                           text_gradient_enabled_, text_argb_);
    }
  } else if (has_progress) {
    const uint32_t base_argb =
        text_gradient_enabled_ ? text_gradient_start_argb_ : text_argb_;
    DrawTextLayer(cr, layout, main_draw_x, main_y, area_width,
                  static_cast<double>(main_height), false,
                  DimmedArgb(base_argb, 0x88));

    const double progress_right =
        text_left + (text_right - text_left) * frame_line_progress_;
    DrawTextLayerClipped(cr, layout, main_draw_x, main_y, area_width,
                         static_cast<double>(main_height), text_left,
                         progress_right, main_y,
                         static_cast<double>(main_height),
                         text_gradient_enabled_, text_argb_);
  } else {
    DrawTextLayer(cr, layout, main_draw_x, main_y, area_width,
                  static_cast<double>(main_height), text_gradient_enabled_,
                  text_argb_);
  }

  if (translation_layout != nullptr && translation_height > 0) {
    const double translation_size =
        translation_font_size_ > 0.0 ? translation_font_size_
                                     : font_size_ * 0.55;
    draw_auto_stroke(translation_layout, translation_draw_x, translation_y,
                     Clamp(translation_size * 0.05, 1.0, 2.0));

    const uint32_t alpha = (text_argb_ >> 24) & 0xFFU;
    const uint32_t dim_alpha =
        std::max(static_cast<uint32_t>(alpha * 2 / 3),
                 static_cast<uint32_t>(0x66));
    const uint32_t translation_argb =
        (text_argb_ & 0x00FFFFFFU) | (dim_alpha << 24);
    DrawTextLayer(cr, translation_layout, translation_draw_x, translation_y,
                  area_width, static_cast<double>(translation_height), false,
                  translation_argb);
    g_object_unref(translation_layout);
  }

  cairo_restore(cr);
  g_object_unref(layout);
  return FALSE;
}

int DesktopLyricsOverlay::ComputeAutoOverlayHeight() const {
  const int width = overlay_width_;
  const std::string sample =
      current_line_.empty() ? std::string("Ag") : current_line_;
  if (sample == cached_measure_line_ &&
      translation_ == cached_measure_translation_ &&
      width == cached_measure_width_ && cached_measure_height_ > 0) {
    return cached_measure_height_;
  }

  cairo_surface_t* surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
  if (surface == nullptr) {
    return static_cast<int>(std::round(
        Clamp(static_cast<double>(kMinOverlayHeight), 90.0, 800.0)));
  }
  cairo_t* cr = cairo_create(surface);
  if (cr == nullptr) {
    cairo_surface_destroy(surface);
    return kMinOverlayHeight;
  }

  const double stroke = stroke_width_;

  int main_height = 0;
  PangoLayout* main_layout =
      CreateLayout(cr, sample, font_family_, font_size_, font_weight_value_);
  if (main_layout != nullptr) {
    pango_layout_get_pixel_size(main_layout, nullptr, &main_height);
    g_object_unref(main_layout);
  }

  int translation_height = 0;
  if (!translation_.empty()) {
    const double translation_size =
        translation_font_size_ > 0.0 ? translation_font_size_
                                     : font_size_ * 0.55;
    PangoLayout* translation_layout =
        CreateLayout(cr, translation_, font_family_, translation_size, 400);
    if (translation_layout != nullptr) {
      pango_layout_get_pixel_size(translation_layout, nullptr,
                                  &translation_height);
      g_object_unref(translation_layout);
    }
  }
  cairo_destroy(cr);
  cairo_surface_destroy(surface);

  const double gap = translation_height > 0 ? kTranslationGap : 0.0;
  const double content_height =
      static_cast<double>(main_height) + gap +
      static_cast<double>(translation_height) + kTextVerticalPadding * 2.0 +
      stroke * 2.0 + background_padding_ * 2.0 + 4.0;
  const int resolved_height = static_cast<int>(std::round(
      Clamp(content_height, static_cast<double>(kMinOverlayHeight),
            static_cast<double>(kMaxOverlayHeight))));

  cached_measure_line_ = sample;
  cached_measure_translation_ = translation_;
  cached_measure_width_ = width;
  cached_measure_height_ = resolved_height;
  return resolved_height;
}

void DesktopLyricsOverlay::ApplyWindowBehavior() {
  if (window_ == nullptr) return;

  gtk_widget_set_opacity(window_, 1.0);
  gtk_window_set_keep_above(GTK_WINDOW(window_), TRUE);
  gtk_window_set_accept_focus(GTK_WINDOW(window_), FALSE);

  // 空歌词时窗口仍在（常驻），但必须整块穿透，否则会挡住桌面点击。
  const bool pass_through = click_through_ || current_line_.empty();
  GdkWindow* gdk_window = gtk_widget_get_window(window_);
  if (gdk_window != nullptr) {
    gdk_window_set_pass_through(gdk_window, pass_through);
  }
  if (pass_through) {
    cairo_region_t* empty_region = cairo_region_create();
    gtk_widget_input_shape_combine_region(window_, empty_region);
    if (drawing_area_ != nullptr) {
      gtk_widget_input_shape_combine_region(drawing_area_, empty_region);
    }
    cairo_region_destroy(empty_region);
  } else {
    gtk_widget_input_shape_combine_region(window_, nullptr);
    if (drawing_area_ != nullptr) {
      gtk_widget_input_shape_combine_region(drawing_area_, nullptr);
    }
  }
}

void DesktopLyricsOverlay::StartHoverTracking() {
  if (window_ == nullptr || hover_timer_source_id_ != 0) return;
  // 点击穿透窗口收不到 motion 事件，统一用定时器轮询指针位置，
  // 保证锁定/解锁两种状态下悬停表现一致。
  hover_timer_source_id_ =
      g_timeout_add(kHoverTimerIntervalMs, OnHoverTick, this);
}

void DesktopLyricsOverlay::StopHoverTracking() {
  if (hover_timer_source_id_ == 0) return;
  g_source_remove(hover_timer_source_id_);
  hover_timer_source_id_ = 0;
}

bool DesktopLyricsOverlay::IsCursorOverOverlay() const {
  if (window_ == nullptr || current_line_.empty() ||
      !gtk_widget_get_visible(window_)) {
    return false;
  }
  GdkDisplay* display = gtk_widget_get_display(window_);
  if (display == nullptr) return false;
  GdkSeat* seat = gdk_display_get_default_seat(display);
  GdkDevice* pointer = seat != nullptr ? gdk_seat_get_pointer(seat) : nullptr;
  if (pointer == nullptr) return false;

  gint pointer_x = 0;
  gint pointer_y = 0;
  if (!gdk_device_get_position(pointer, nullptr, &pointer_x, &pointer_y)) {
    // Wayland 下客户端通常拿不到全局指针坐标；此时悬停背景不可用，
    // 但窗口本身仍保持常驻和点击穿透。
    return false;
  }

  GdkWindow* gdk_window = gtk_widget_get_window(window_);
  if (gdk_window == nullptr) return false;
  gint origin_x = 0;
  gint origin_y = 0;
  if (!gdk_window_get_origin(gdk_window, &origin_x, &origin_y)) {
    gtk_window_get_position(GTK_WINDOW(window_), &origin_x, &origin_y);
  }
  const int width = gdk_window_get_width(gdk_window);
  const int height = gdk_window_get_height(gdk_window);
  if (width <= 0 || height <= 0) return false;
  return pointer_x >= origin_x && pointer_x < origin_x + width &&
         pointer_y >= origin_y && pointer_y < origin_y + height;
}

void DesktopLyricsOverlay::UpdateHoverAnimation() {
  if (window_ == nullptr || !gtk_widget_get_visible(window_)) {
    background_visibility_ = 0.0;
    return;
  }

  const double target = IsCursorOverOverlay() ? 1.0 : 0.0;
  const double previous = background_visibility_;
  if (target > background_visibility_) {
    background_visibility_ = std::min(1.0, background_visibility_ + 0.16);
  } else if (target < background_visibility_) {
    background_visibility_ = std::max(0.0, background_visibility_ - 0.11);
  }
  if (background_visibility_ != previous) RequestRepaint();
}

void DesktopLyricsOverlay::RequestRepaint() {
  if (drawing_area_ != nullptr && window_ != nullptr &&
      gtk_widget_get_visible(window_)) {
    gtk_widget_queue_draw(drawing_area_);
  }
}

DesktopLyricsOverlay::Rgba DesktopLyricsOverlay::ColorFromArgb(
    uint32_t argb) const {
  Rgba color;
  color.a = static_cast<double>((argb >> 24) & 0xFFU) / 255.0;
  color.r = static_cast<double>((argb >> 16) & 0xFFU) / 255.0;
  color.g = static_cast<double>((argb >> 8) & 0xFFU) / 255.0;
  color.b = static_cast<double>(argb & 0xFFU) / 255.0;
  return color;
}

void DesktopLyricsOverlay::SetColor(cairo_t* cr, uint32_t argb) const {
  const Rgba color = ColorFromArgb(argb);
  cairo_set_source_rgba(cr, color.r, color.g, color.b, color.a);
}

void DesktopLyricsOverlay::DrawRoundedRect(cairo_t* cr,
                                           double x,
                                           double y,
                                           double width,
                                           double height,
                                           double radius) const {
  if (cr == nullptr) return;
  const double safe_radius = Clamp(radius, 0.0, std::min(width, height) * 0.5);
  if (safe_radius <= 0.1) {
    cairo_rectangle(cr, x, y, width, height);
    return;
  }
  const double right = x + width;
  const double bottom = y + height;
  cairo_new_sub_path(cr);
  cairo_arc(cr, right - safe_radius, y + safe_radius, safe_radius, -kPi / 2.0, 0.0);
  cairo_arc(cr, right - safe_radius, bottom - safe_radius, safe_radius, 0.0,
            kPi / 2.0);
  cairo_arc(cr, x + safe_radius, bottom - safe_radius, safe_radius, kPi / 2.0,
            kPi);
  cairo_arc(cr, x + safe_radius, y + safe_radius, safe_radius, kPi,
            3.0 * kPi / 2.0);
  cairo_close_path(cr);
}

void DesktopLyricsOverlay::DrawTextLayer(cairo_t* cr,
                                         PangoLayout* layout,
                                         double x,
                                         double y,
                                         double width,
                                         double height,
                                         bool use_gradient,
                                         uint32_t fallback_argb) const {
  if (cr == nullptr || layout == nullptr) return;

  cairo_save(cr);
  cairo_translate(cr, x, y);
  pango_cairo_layout_path(cr, layout);

  if (use_gradient) {
    const double cx = width * 0.5;
    const double cy = height * 0.5;
    const double radians = text_gradient_angle_ * kPi / 180.0;
    const double half = std::max(width, height) * 0.5;
    const double dx = std::cos(radians) * half;
    const double dy = std::sin(radians) * half;
    cairo_pattern_t* gradient =
        cairo_pattern_create_linear(cx - dx, cy - dy, cx + dx, cy + dy);
    const Rgba start = ColorFromArgb(text_gradient_start_argb_);
    const Rgba end = ColorFromArgb(text_gradient_end_argb_);
    cairo_pattern_add_color_stop_rgba(gradient, 0.0, start.r, start.g, start.b,
                                      start.a);
    cairo_pattern_add_color_stop_rgba(gradient, 1.0, end.r, end.g, end.b, end.a);
    cairo_set_source(cr, gradient);
    cairo_fill(cr);
    cairo_pattern_destroy(gradient);
  } else {
    SetColor(cr, fallback_argb);
    cairo_fill(cr);
  }

  cairo_restore(cr);
}

void DesktopLyricsOverlay::DrawTextLayerClipped(cairo_t* cr,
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
                                                uint32_t fallback_argb) const {
  if (cr == nullptr || layout == nullptr) return;
  if (clip_right <= clip_left + 0.01) return;
  cairo_save(cr);
  cairo_rectangle(cr, clip_left, clip_top, clip_right - clip_left,
                  clip_height);
  cairo_clip(cr);
  DrawTextLayer(cr, layout, x, y, width, height, use_gradient, fallback_argb);
  cairo_restore(cr);
}

}  // namespace desktop_lyrics
