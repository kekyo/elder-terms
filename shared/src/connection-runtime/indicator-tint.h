// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <elder-terms/settings/general-settings.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace elder_terms {

/**
 * Recolors a lamp without changing its alpha channel or padding.
 * @param pixels Writable interleaved RGB or RGBA data, starting at the top row.
 * @param width Number of pixels per row.
 * @param height Number of rows.
 * @param stride Bytes between adjacent row starts.
 * @param channels Bytes per pixel, including optional alpha.
 * @param color Target tint.
 */
inline void tint_indicator(unsigned char *pixels, int width, int height,
                           int stride, int channels, const RgbColor &color) {
  // A small neutral reflection keeps even black lamps distinguishable. Bright
  // highlights remain neutral, while the source brightness retains the relief.
  const std::array<double, 3> tint{
      0.2 + 0.8 * color.red / 255.0,
      0.2 + 0.8 * color.green / 255.0,
      0.2 + 0.8 * color.blue / 255.0};
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      auto *pixel = pixels + static_cast<std::size_t>(y) * stride +
                    static_cast<std::size_t>(x) * channels;
      const double brightness = std::max({pixel[0], pixel[1], pixel[2]});
      const double neutral = std::min({pixel[0], pixel[1], pixel[2]});
      const double reflection = std::clamp((neutral - 160.0) / 95.0, 0.0, 1.0);
      for (std::size_t channel = 0; channel < tint.size(); ++channel) {
        pixel[channel] = static_cast<guint8>(std::lround(
            brightness * (reflection + (1.0 - reflection) * tint[channel])));
      }
    }
  }
}

} // namespace elder_terms
