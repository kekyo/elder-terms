// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../src/terminal-renderer-status.h"
#include <cassert>
#include <cstring>
#include <iostream>

int main() {
  using namespace elder_terms;
  boxrig_gtk_render_state render{};
  assert(format_terminal_renderer_status(render, "X11").text == "Initializing");
  render.active_backend = BOXRIG_GTK_RENDER_BACKEND_OPENGL;
  assert(format_terminal_renderer_status(render, "X11").text == "OpenGL / X11");
  render.is_gles = true;
  assert(format_terminal_renderer_status(render, "Wayland").text == "OpenGL ES / Wayland");
  render.pending = true;
  assert(format_terminal_renderer_status(render, "Wayland").text == "OpenGL ES / Wayland (switching)");
  render.pending = false;
  render.active_backend = BOXRIG_GTK_RENDER_BACKEND_CAIRO;
  render.requested_policy = BOXRIG_GTK_RENDER_OPENGL_PREFERRED;
  std::strcpy(render.message, "GL context unavailable");
  const auto fallback = format_terminal_renderer_status(render, "X11");
  assert(fallback.text == "Cairo / X11");
  assert(fallback.tooltip.find("GL context unavailable") != std::string::npos);
  assert(fallback.tooltip.find("OpenGL") != std::string::npos);
  std::cout << "PASS renderer status and fallback diagnostics\n";
}
