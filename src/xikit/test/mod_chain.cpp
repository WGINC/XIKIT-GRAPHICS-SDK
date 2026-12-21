// mod_chain.cpp -- the second mod of test_xikit.py's "chain" run (host.c): it hooks CXiSkeletonActor::GetColor, which
// mod_test.dll hooks too, adding 100 to what its previous returns. With API 5 the kit chains it in front of
// mod_test.dll's hook: its previous runs mod_test.dll's hook, which runs the game's code.
#include "xikit_sdk.hpp"
#include "xikit_ui.hpp"
XIKIT_MOD_GLOBALS
XIKIT_MOD_INFO("mod_chain", "1", 5, "the chain test's second mod")

static xikit::fn<decltype(&CXiSkeletonActor::GetColor)> prev_GetColor;
static unsigned int __thiscall my_GetColor(CXiSkeletonActor *self) { return prev_GetColor(self) + 100; }
extern "C" {
__declspec(dllexport) volatile long chain_result = -99, chain_api;
__declspec(dllexport) void *chain_prev;
// (19 Dec, API 8) keys through the SDK (xiui::take_keys, which goes to the kit after keys_init), and a wrap of the
// device of the mod's own, as a mod from an SDK before API 8 does it (the kit must not wrap over it)
__declspec(dllexport) int chain_take_key(int dik) {
  uint8_t m[256]; memset(m, 0, sizeof m); if (dik >= 0 && dik < 256) m[dik] = 1;
  return xiui::take_keys(dik >= 0 ? m : nullptr) ? 1 : 0;
}
__declspec(dllexport) int chain_keys_by_kit(void) { return xiui::keys_by_kit() ? 1 : 0; }
__declspec(dllexport) int chain_self_wrap(int dik) {
  uint8_t m[256]; memset(m, 0, sizeof m); if (dik >= 0 && dik < 256) m[dik] = 1;
  return xiui::keys_detail::wrap_self(m) ? 1 : 0;
}
__declspec(dllexport) void chain_self_unwrap(void) {
  using namespace xiui::keys_detail;
  uint8_t *st = *xikit::game<uint8_t *>(0x10455C20u); void **dev = st ? *reinterpret_cast<void ***>(st + 0x88) : nullptr;
  if (dev && table() && *reinterpret_cast<void ***>(dev) == table()) *reinterpret_cast<void ***>(dev) = game_table();
  table() = nullptr; memset(mask(), 0, 256);
}
__declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  chain_api = (long)host->version;
  xiui::keys_init(host);
  chain_result = XI_HOOK(host, CXiSkeletonActor::GetColor, my_GetColor, prev_GetColor);
  chain_prev = (void *)prev_GetColor;
  return 0;
}
}
