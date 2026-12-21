// test_icon_font.cpp -- (14 Dec, Prishe build plan 4.18) the icon font as xiimgui_add_icon_font merges it, built with
// ImGui alone on Linux (the same ImFontConfig: merged into the default font, U+E000..U+F8FF, icons as wide as high):
// every icon xiimgui_icons.h names has its own glyph in the atlas, and ASCII still comes from the default font.
//   g++ -std=c++17 -I sdk/imgui sdk/test/test_icon_font.cpp sdk/imgui/imgui*.cpp -o t && ./t sdk/xiimgui/fonts/fa-solid-900.ttf
#include <cstdio>
#include <string>
#include "imgui.h"
#include "imgui_internal.h"
#include "../xiimgui/xiimgui_icons.h"
static int fails;
static void check(bool ok, const std::string &w) { printf("%s: %s\n", ok ? "ok" : "FAIL", w.c_str()); if (!ok) fails++; }
static unsigned cp(const char *s) { unsigned c = 0; ImTextCharFromUtf8(&c, s, nullptr); return c; }
int main(int argc, char **argv) {
  ImGui::CreateContext(); ImGuiIO &io = ImGui::GetIO();
  io.Fonts->AddFontDefault();
  static const ImWchar ranges[] = { 0xE000, 0xF8FF, 0 };
  ImFontConfig c; c.MergeMode = true; c.PixelSnapH = true; c.GlyphMinAdvanceX = 13.0f;
  check(argc > 1 && io.Fonts->AddFontFromFileTTF(argv[1], 13.0f, &c, ranges) != nullptr, "the font file read");
  unsigned char *px; int w, h; io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
  check(w > 0 && h > 0, "the atlas built (" + std::to_string(w) + "x" + std::to_string(h) + ")");
  ImFont *f = io.Fonts->Fonts[0];
  const char *icons[] = { XI_ICON_GEAR, XI_ICON_FOLDER, XI_ICON_CAMERA, XI_ICON_CHECK, XI_ICON_XMARK, XI_ICON_TRIANGLE_EXCLAMATION,
                          XI_ICON_CIRCLE_INFO, XI_ICON_TRASH, XI_ICON_FLOPPY_DISK, XI_ICON_EYE, XI_ICON_PALETTE, XI_ICON_WAND_MAGIC_SPARKLES,
                          XI_ICON_SUN, XI_ICON_MOON, XI_ICON_CLOUD, XI_ICON_CIRCLE_PLUS };
  int own = 0; for (const char *s : icons) { const ImFontGlyph *g = f->FindGlyphNoFallback((ImWchar)cp(s)); own += g && g->Visible && g->AdvanceX >= 13.0f; }
  check(own == (int)(sizeof icons / sizeof *icons), "each named icon has a drawn glyph at least 13 wide (" + std::to_string(own) + ")");
  const ImFontGlyph *a = f->FindGlyphNoFallback('A');
  check(a && a->AdvanceX > 0 && a->AdvanceX < 13.0f, "'A' still the default font's (narrower than an icon)");
  check(!f->FindGlyphNoFallback(0x4E00), "nothing outside the range taken from it");
  ImGui::DestroyContext();
  printf(fails ? "%d FAILED\n" : "ALL OK\n", fails);
  return fails ? 1 : 0;
}
