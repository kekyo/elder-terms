// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "indicator-color.h"
#include "indicator-tint.h"

namespace elder_terms {

GdkPixbuf *create_colored_indicator_pixbuf(const GdkPixbuf *source,
                                          const RgbColor &color) {
  if (source == nullptr) return nullptr;
  auto *result = gdk_pixbuf_copy(source);
  if (result == nullptr) return nullptr;
  const auto width = gdk_pixbuf_get_width(result);
  const auto height = gdk_pixbuf_get_height(result);
  const auto stride = gdk_pixbuf_get_rowstride(result);
  const auto channels = gdk_pixbuf_get_n_channels(result);
  auto *pixels = gdk_pixbuf_get_pixels(result);
  tint_indicator(pixels, width, height, stride, channels, color);
  return result;
}

} // namespace elder_terms
