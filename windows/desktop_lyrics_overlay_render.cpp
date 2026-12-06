#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "desktop_lyrics_overlay.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace desktop_lyrics {
namespace {

template <typename T>
T ClampValue(T value, T min, T max) {
  return (std::max)(min, (std::min)(value, max));
}

// 新歌词先在行首停留一段时间，方便看清开头再开始滚动。
constexpr uint64_t kScrollStartPauseMs = 1000;

struct ScopedFlag {
  explicit ScopedFlag(bool& target) : target_(target) { target_ = true; }
  ~ScopedFlag() { target_ = false; }
  bool& target_;
};

float XAt(IDWriteTextLayout* layout, UINT32 position, float fallback) {
  if (!layout) return fallback;
  FLOAT x = 0.0f;
  FLOAT y = 0.0f;
  DWRITE_HIT_TEST_METRICS metrics{};
  if (FAILED(layout->HitTestTextPosition(position, FALSE, &x, &y, &metrics))) {
    return fallback;
  }
  return x;
}

Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> MakeSolidBrush(
    ID2D1RenderTarget* target,
    uint32_t argb) {
  Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
  if (target) {
    const D2D1_COLOR_F color = D2D1::ColorF(
        static_cast<float>((argb >> 16) & 0xFF) / 255.0f,
        static_cast<float>((argb >> 8) & 0xFF) / 255.0f,
        static_cast<float>(argb & 0xFF) / 255.0f,
        static_cast<float>((argb >> 24) & 0xFF) / 255.0f);
    target->CreateSolidColorBrush(color, &brush);
  }
  return brush;
}

Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> MakeGradientBrush(
    ID2D1RenderTarget* target,
    const D2D1_RECT_F& rect,
    uint32_t start_argb,
    uint32_t end_argb,
    double angle_degrees) {
  Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
  if (!target) return brush;

  const D2D1_GRADIENT_STOP stops[2] = {
      {0.0f, D2D1::ColorF(
                 static_cast<float>((start_argb >> 16) & 0xFF) / 255.0f,
                 static_cast<float>((start_argb >> 8) & 0xFF) / 255.0f,
                 static_cast<float>(start_argb & 0xFF) / 255.0f,
                 static_cast<float>((start_argb >> 24) & 0xFF) / 255.0f)},
      {1.0f, D2D1::ColorF(
                 static_cast<float>((end_argb >> 16) & 0xFF) / 255.0f,
                 static_cast<float>((end_argb >> 8) & 0xFF) / 255.0f,
                 static_cast<float>(end_argb & 0xFF) / 255.0f,
                 static_cast<float>((end_argb >> 24) & 0xFF) / 255.0f)},
  };
  Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
  if (FAILED(target->CreateGradientStopCollection(
          stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &collection))) {
    return brush;
  }

  const float angle = static_cast<float>(angle_degrees * 3.141592653589793 /
                                         180.0);
  const float center_x = (rect.left + rect.right) * 0.5f;
  const float center_y = (rect.top + rect.bottom) * 0.5f;
  const float half_extent =
      (std::max)(rect.right - rect.left, rect.bottom - rect.top) * 0.5f;
  const float dx = std::cos(angle) * half_extent;
  const float dy = std::sin(angle) * half_extent;
  target->CreateLinearGradientBrush(
      D2D1::LinearGradientBrushProperties(
          D2D1::Point2F(center_x - dx, center_y - dy),
          D2D1::Point2F(center_x + dx, center_y + dy)),
      collection.Get(), &brush);
  return brush;
}

}  // namespace

void DesktopLyricsOverlay::RenderLayeredWindow() {
  if (!hwnd_ || !enabled_ || !IsWindowVisible(hwnd_)) return;
  // SetWindowPos / UpdateLayeredWindow 都可能同步触发 WM_PAINT 或 DPI 消息，
  // 渲染阶段再改窗口几何会重入。自动高度统一在 UpdateLyricFrame 里处理。
  if (rendering_) return;
  ScopedFlag guard(rendering_);

  RECT window_rect{};
  if (!GetWindowRect(hwnd_, &window_rect)) return;
  int width = window_rect.right - window_rect.left;
  int height = window_rect.bottom - window_rect.top;
  if (width <= 0 || height <= 0) return;

  // 自动高度在绘制阶段兜底调整。rendering_ 守卫保证 SetWindowPos 再触发
  // WM_PAINT 时不会重入 Direct2D。
  if (auto_overlay_height_) {
    const int desired_height = ComputeAutoOverlayHeight(width);
    if (desired_height != height) {
      ApplyGeometry();
      if (!GetWindowRect(hwnd_, &window_rect)) return;
      width = window_rect.right - window_rect.left;
      height = window_rect.bottom - window_rect.top;
      if (width <= 0 || height <= 0) return;
    }
  }

  HDC screen_dc = GetDC(nullptr);
  if (!screen_dc) return;
  if (!EnsureBackBuffer(screen_dc, width, height) ||
      !EnsureRenderTarget() || !EnsureTextFormats()) {
    ReleaseDC(nullptr, screen_dc);
    return;
  }

  RECT update_rect{0, 0, width, height};
  if (FAILED(render_target_->BindDC(backbuffer_dc_, &update_rect))) {
    ReleaseDC(nullptr, screen_dc);
    return;
  }

  render_target_->BeginDraw();
  render_target_->Clear(D2D1::ColorF(0, 0.0f));

  const float scale = static_cast<float>(dpi_scale_);
  const float stroke = static_cast<float>(stroke_width_) * scale;
  const float pad = static_cast<float>(background_padding_) * scale;
  const float horizontal_padding = 24.0f * scale;
  const float vertical_padding = 8.0f * scale;

  const D2D1_ROUNDED_RECT bg_rect = D2D1::RoundedRect(
      D2D1::RectF(pad, pad, static_cast<float>(width) - pad,
                  static_cast<float>(height) - pad),
      static_cast<float>(background_radius_) * scale,
      static_cast<float>(background_radius_) * scale);

  D2D1_COLOR_F bg_color = ToColorF(background_argb_);
  bg_color.a *= static_cast<float>(opacity_ * background_visibility_);
  if (bg_color.a > 0.001f) {
    const auto background_brush =
        MakeSolidBrush(render_target_.Get(), background_argb_);
    if (background_brush) {
      background_brush->SetColor(bg_color);
      render_target_->FillRoundedRectangle(&bg_rect, background_brush.Get());
    }
  }

  // 背景遮罩只在悬停时可见；遮罩淡出后白字在浅色壁纸上会失去对比度。
  // 让黑色描边随遮罩透明度反向淡入：遮罩足够明显时不加描边，遮罩接近
  // 透明时描边完整显示。0.35 是遮罩仍能提供足够底色的阈值。
  const double auto_stroke_strength =
      ClampValue((0.35 - static_cast<double>(bg_color.a)) / 0.35, 0.0, 1.0);
  const uint32_t auto_stroke_alpha = static_cast<uint32_t>(
      std::lround(216.0 * auto_stroke_strength));
  const auto auto_stroke_brush =
      auto_stroke_alpha > 0
          ? MakeSolidBrush(render_target_.Get(),
                           (auto_stroke_alpha << 24) | 0x000000u)
          : Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>();
  auto draw_auto_stroke = [&](const std::wstring& text,
                              IDWriteTextFormat* format,
                              const D2D1_RECT_F& rect,
                              float radius) {
    if (!auto_stroke_brush || text.empty()) return;
    const float offsets[] = {-radius, 0.0f, radius};
    for (float dx : offsets) {
      for (float dy : offsets) {
        if (std::abs(dx) < 0.01f && std::abs(dy) < 0.01f) continue;
        const D2D1_RECT_F shifted =
            D2D1::RectF(rect.left + dx, rect.top + dy,
                        rect.right + dx, rect.bottom + dy);
        render_target_->DrawTextW(
            text.c_str(), static_cast<UINT32>(text.size()), format, shifted,
            auto_stroke_brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
      }
    }
  };

  const D2D1_RECT_F text_rect = D2D1::RectF(
      horizontal_padding + stroke, vertical_padding + stroke,
      static_cast<float>(width) - horizontal_padding - stroke,
      static_cast<float>(height) - vertical_padding - stroke);
  if (text_rect.right <= text_rect.left || text_rect.bottom <= text_rect.top) {
    const HRESULT end_draw = render_target_->EndDraw();
    if (end_draw == D2DERR_RECREATE_TARGET) ReleaseRenderTarget();
    ReleaseDC(nullptr, screen_dc);
    return;
  }

  const float layout_width =
      (std::max)(text_rect.right - text_rect.left, 1.0f);
  float main_width = 0.0f;
  float main_height = static_cast<float>(font_size_) * scale;
  Microsoft::WRL::ComPtr<IDWriteTextLayout> main_layout;
  if (!current_line_.empty()) {
    if (SUCCEEDED(dwrite_factory_->CreateTextLayout(
            current_line_.c_str(), static_cast<UINT32>(current_line_.size()),
            measure_text_format_.Get(), layout_width, 2048.0f, &main_layout)) &&
        main_layout) {
      DWRITE_TEXT_METRICS metrics{};
      if (SUCCEEDED(main_layout->GetMetrics(&metrics))) {
        main_width = metrics.width;
        main_height = (std::max)(
            metrics.height, static_cast<float>(font_size_) * scale);
      }
    }
  }

  float translation_width = 0.0f;
  float translation_height = 0.0f;
  Microsoft::WRL::ComPtr<IDWriteTextLayout> translation_layout;
  if (!translation_.empty() && translation_text_format_) {
    if (SUCCEEDED(dwrite_factory_->CreateTextLayout(
            translation_.c_str(), static_cast<UINT32>(translation_.size()),
            translation_text_format_.Get(), layout_width, 2048.0f,
            &translation_layout)) &&
        translation_layout) {
      DWRITE_TEXT_METRICS metrics{};
      if (SUCCEEDED(translation_layout->GetMetrics(&metrics))) {
        translation_width = metrics.width;
        translation_height = metrics.height;
      }
    }
  }

  const bool has_translation = translation_height > 0.0f;
  const float translation_gap = has_translation ? 6.0f * scale : 0.0f;
  const float block_height =
      main_height + (has_translation ? translation_gap + translation_height
                                     : 0.0f);
  const float block_top =
      text_rect.top +
      (std::max)(0.0f, (text_rect.bottom - text_rect.top - block_height) * 0.5f);

  const D2D1_RECT_F main_rect =
      D2D1::RectF(text_rect.left, block_top, text_rect.right,
                  block_top + main_height);
  const D2D1_RECT_F translation_rect = D2D1::RectF(
      text_rect.left, main_rect.bottom + translation_gap, text_rect.right,
      main_rect.bottom + translation_gap + translation_height);

  // 任意一行宽于可用区域时横向来回滚动。实际文字仍按自然宽度布局，
  // 只移动绘制起点；窗口/文本区域负责裁掉视口外的部分。
  float required_scroll = 0.0f;
  if (!current_line_.empty()) {
    if (main_width > layout_width) {
      required_scroll = (std::max)(required_scroll, main_width - layout_width);
    }
    if (has_translation && translation_width > layout_width) {
      required_scroll =
          (std::max)(required_scroll, translation_width - layout_width);
    }
  }
  const bool needs_scroll = required_scroll > 0.5f;
  if (needs_scroll) {
    if (!scroll_overflow_) {
      scroll_offset_ = 0.0;
      scroll_direction_ = 1.0;
      scroll_pause_until_ms_ = GetTickCount64() + kScrollStartPauseMs;
    }
    scroll_max_offset_ = required_scroll;
    scroll_offset_ = ClampValue(scroll_offset_, 0.0, scroll_max_offset_);
  } else {
    scroll_offset_ = 0.0;
    scroll_max_offset_ = 0.0;
    scroll_direction_ = 1.0;
  }
  scroll_overflow_ = needs_scroll;
  UpdateScrollTracking(needs_scroll);

  auto place_text = [&](const D2D1_RECT_F& area, float text_width,
                        float overflow) {
    if (overflow > 0.5f) {
      return area.left -
             static_cast<float>((std::min)(scroll_offset_,
                                           static_cast<double>(overflow)));
    }
    float left = area.left;
    if (text_align_ == 1) {
      left += ((area.right - area.left) - text_width) * 0.5f;
    } else if (text_align_ == 2) {
      left = area.right - text_width;
    }
    return ClampValue(left, area.left, area.right);
  };

  const float main_overflow =
      main_width > layout_width ? main_width - layout_width : 0.0f;
  const float text_left = place_text(main_rect, main_width, main_overflow);
  const float text_right = text_left + main_width;
  const float draw_expand = 4.0f * scale + stroke;
  const D2D1_RECT_F main_draw_rect =
      D2D1::RectF(text_left, main_rect.top,
                  text_left + main_width + draw_expand, main_rect.bottom);

  const float translation_overflow =
      translation_width > layout_width ? translation_width - layout_width : 0.0f;
  const float translation_text_left =
      place_text(translation_rect, translation_width, translation_overflow);
  const D2D1_RECT_F translation_draw_rect =
      D2D1::RectF(translation_text_left, translation_rect.top,
                  translation_text_left + translation_width + draw_expand,
                  translation_rect.bottom);

  if (!current_line_.empty()) {
    // 滚动时文字会超出左右内边距，统一裁到歌词可视区域，避免压到窗口边缘。
    render_target_->PushAxisAlignedClip(
        main_rect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    if (((shadow_argb_ >> 24) & 0xFF) > 0) {
      const auto shadow_brush = MakeSolidBrush(render_target_.Get(), shadow_argb_);
      if (shadow_brush) {
        const float offset = 2.5f * scale;
        const D2D1_RECT_F shadow_rect =
            D2D1::RectF(main_draw_rect.left + offset,
                        main_draw_rect.top + offset,
                        main_draw_rect.right + offset,
                        main_draw_rect.bottom + offset);
        render_target_->DrawTextW(
            current_line_.c_str(), static_cast<UINT32>(current_line_.size()),
            text_format_.Get(), shadow_rect, shadow_brush.Get(),
            D2D1_DRAW_TEXT_OPTIONS_CLIP);
      }
    }

    draw_auto_stroke(
        current_line_, text_format_.Get(), main_draw_rect,
        ClampValue(static_cast<float>(font_size_) * scale * 0.05f,
                   1.2f * scale, 3.0f * scale));

    if (stroke_width_ > 0.01 && ((stroke_argb_ >> 24) & 0xFF) > 0) {
      const auto stroke_brush = MakeSolidBrush(render_target_.Get(), stroke_argb_);
      if (stroke_brush) {
        const float offsets[] = {-1.4f * scale, 0.0f, 1.4f * scale};
        for (float dx : offsets) {
          for (float dy : offsets) {
            if (std::abs(dx) < 0.01f && std::abs(dy) < 0.01f) continue;
            const D2D1_RECT_F stroke_rect =
                D2D1::RectF(main_draw_rect.left + dx,
                            main_draw_rect.top + dy,
                            main_draw_rect.right + dx,
                            main_draw_rect.bottom + dy);
            render_target_->DrawTextW(
                current_line_.c_str(), static_cast<UINT32>(current_line_.size()),
                text_format_.Get(), stroke_rect, stroke_brush.Get(),
                D2D1_DRAW_TEXT_OPTIONS_CLIP);
          }
        }
      }
    }

    std::wstring joined_tokens;
    if (!tokens_.empty()) {
      joined_tokens.reserve(current_line_.size());
      for (const auto& token : tokens_) joined_tokens += token.text;
    }
    const bool has_tokens =
        !tokens_.empty() && joined_tokens == current_line_;

    const bool has_progress = has_frame_ && frame_line_progress_ < 0.999;
    const auto fill_brush = text_gradient_enabled_
                                ? MakeGradientBrush(render_target_.Get(),
                                                    main_rect,
                                                    text_gradient_start_argb_,
                                                    text_gradient_end_argb_,
                                                    text_gradient_angle_)
                                : nullptr;
    const auto solid_fill_brush =
        text_gradient_enabled_
            ? Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>()
            : MakeSolidBrush(render_target_.Get(), text_argb_);
    ID2D1Brush* fill = text_gradient_enabled_
                           ? static_cast<ID2D1Brush*>(fill_brush.Get())
                           : static_cast<ID2D1Brush*>(solid_fill_brush.Get());

    if (fill) {
      auto draw_fill = [&](float left, float right) {
        left = (std::max)(left, main_rect.left);
        right = (std::min)(right, main_rect.right);
        if (right <= left + 0.01f) return;
        const D2D1_RECT_F clip = D2D1::RectF(
            left, main_rect.top, right, main_rect.bottom);
        render_target_->PushAxisAlignedClip(
            clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        render_target_->DrawTextW(
            current_line_.c_str(), static_cast<UINT32>(current_line_.size()),
            text_format_.Get(), main_draw_rect, fill,
            D2D1_DRAW_TEXT_OPTIONS_CLIP);
        render_target_->PopAxisAlignedClip();
      };

      if (has_tokens) {
        const uint32_t base_argb =
            text_gradient_enabled_ ? text_gradient_start_argb_ : text_argb_;
        const uint32_t base_alpha = (base_argb >> 24) & 0xFF;
        const uint32_t softened_alpha =
            (std::max)(base_alpha / 2, static_cast<uint32_t>(0x88));
        const uint32_t dim_argb =
            (base_argb & 0x00FFFFFF) | (softened_alpha << 24);
        const auto dim_brush = MakeSolidBrush(render_target_.Get(), dim_argb);
        if (dim_brush) {
          render_target_->DrawTextW(
              current_line_.c_str(), static_cast<UINT32>(current_line_.size()),
              text_format_.Get(), main_draw_rect, dim_brush.Get(),
              D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }

        float token_x = 0.0f;
        float token_width = main_width;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> token_layout;
        if (SUCCEEDED(dwrite_factory_->CreateTextLayout(
                current_line_.c_str(),
                static_cast<UINT32>(current_line_.size()),
                measure_text_format_.Get(),
                (std::max)(layout_width, main_width + draw_expand), 2048.0f,
                &token_layout)) &&
            token_layout) {
          DWRITE_TEXT_METRICS metrics{};
          if (SUCCEEDED(token_layout->GetMetrics(&metrics))) {
            token_width = metrics.width;
          }
        } else {
          token_layout.Reset();
        }

        std::vector<float> starts(tokens_.size(), text_left);
        std::vector<float> ends(tokens_.size(), text_left);
        if (token_layout) {
          UINT32 offset = 0;
          const UINT32 text_length =
              static_cast<UINT32>(current_line_.size());
          for (size_t i = 0; i < tokens_.size(); ++i) {
            const float start = XAt(token_layout.Get(), offset, token_x);
            const UINT32 token_length =
                static_cast<UINT32>(tokens_[i].text.size());
            offset += token_length;
            const float end =
                offset >= text_length
                    ? token_width
                    : XAt(token_layout.Get(), offset, token_width);
            starts[i] = text_left + start;
            ends[i] = text_left + (end > start ? end : start + 1.0f * scale);
          }
        }

        float sung_right = text_left;
        float partial_left = 0.0f;
        float partial_right = 0.0f;
        bool has_partial = false;
        for (size_t i = 0; i < tokens_.size(); ++i) {
          const double progress =
              ClampValue(tokens_[i].progress, 0.0, 1.0);
          if (progress >= 0.999) {
            sung_right = ends[i];
            continue;
          }
          if (progress > 0.001) {
            partial_left = starts[i];
            partial_right =
                starts[i] +
                (ends[i] - starts[i]) * static_cast<float>(progress);
            has_partial = true;
          }
          // 后续 token 的 progress 只对它们自己有效；不能把前一个 token 的
          // 1.0 继续往后带，否则「第一段唱完、后面还没唱」会显示成整行全亮。
          break;
        }

        if (sung_right > text_left) {
          draw_fill(text_left, sung_right);
        }
        if (has_partial) {
          draw_fill(partial_left, partial_right);
        }
      } else if (has_progress) {
        const uint32_t base_argb =
            text_gradient_enabled_ ? text_gradient_start_argb_ : text_argb_;
        const uint32_t base_alpha = (base_argb >> 24) & 0xFF;
        const uint32_t softened_alpha =
            (std::max)(base_alpha / 2, static_cast<uint32_t>(0x88));
        const uint32_t dim_argb =
            (base_argb & 0x00FFFFFF) | (softened_alpha << 24);
        const auto dim_brush = MakeSolidBrush(render_target_.Get(), dim_argb);
        if (dim_brush) {
          render_target_->DrawTextW(
              current_line_.c_str(), static_cast<UINT32>(current_line_.size()),
              text_format_.Get(), main_draw_rect, dim_brush.Get(),
              D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        const float progress_right =
            text_left + (text_right - text_left) *
                            static_cast<float>(frame_line_progress_);
        draw_fill(text_left, progress_right);
      } else {
        draw_fill(text_left, text_right);
      }
    }

    render_target_->PopAxisAlignedClip();
  }

  if (has_translation && !current_line_.empty()) {
    render_target_->PushAxisAlignedClip(
        translation_rect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    const double translation_size = translation_font_size_ > 0.0
                                        ? translation_font_size_
                                        : font_size_ * 0.55;
    draw_auto_stroke(
        translation_, translation_text_format_.Get(), translation_draw_rect,
        ClampValue(static_cast<float>(translation_size) * scale * 0.05f,
                   1.0f * scale, 2.0f * scale));

    uint32_t translation_argb = text_argb_;
    const uint32_t alpha = (translation_argb >> 24) & 0xFF;
    const uint32_t dim_alpha =
        (std::max)(static_cast<uint32_t>(alpha * 2 / 3),
                   static_cast<uint32_t>(0x66));
    translation_argb = (translation_argb & 0x00FFFFFF) | (dim_alpha << 24);
    const auto translation_brush =
        MakeSolidBrush(render_target_.Get(), translation_argb);
    if (translation_brush) {
      render_target_->DrawTextW(
          translation_.c_str(), static_cast<UINT32>(translation_.size()),
          translation_text_format_.Get(), translation_draw_rect,
          translation_brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    render_target_->PopAxisAlignedClip();
  }

  const HRESULT end_draw = render_target_->EndDraw();
  if (end_draw == D2DERR_RECREATE_TARGET) {
    ReleaseRenderTarget();
  }

  POINT src_pt{0, 0};
  SIZE size{width, height};
  POINT dst_pt{window_rect.left, window_rect.top};
  BLENDFUNCTION blend{};
  blend.BlendOp = AC_SRC_OVER;
  blend.SourceConstantAlpha = 255;
  blend.AlphaFormat = AC_SRC_ALPHA;
  UpdateLayeredWindow(hwnd_, screen_dc, &dst_pt, &size, backbuffer_dc_, &src_pt,
                      0, &blend, ULW_ALPHA);
  ReleaseDC(nullptr, screen_dc);
}

}  // namespace desktop_lyrics
