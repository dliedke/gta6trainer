#pragma once

#include <windows.h>

// Runners such as vodka (larp) and VIctory treat any foreground window of
// their own process as the game's: keyboard and mouse keep driving the pad
// emulation and the cursor is clipped to that window. The menu lives in the
// same process, so while it is in front the host's own GetForegroundWindow
// imports are redirected to report no foreground window, the same state the
// host sees after Alt+Tab.
//
// In Tequila's native build tequila_native.dll reads the input, in Darner's
// darner_native.dll, which has the same origin, and in Suspect's, made from
// Darner, suspect_native.dll. They stop reading the controllers too when they
// see no foreground window, and the menu needs those (pad_filter keeps them
// from the game), so there only their GetAsyncKeyState imports are redirected:
// every key and mouse button is up while the menu is in front.
namespace host_input {

// Patches the import slots of the host executable, or of the native build's DLL.
// Returns false when nothing was patched.
bool install(HWND menu_window);

// Restores every patched slot and waits for calls in flight. Returns false
// when a call could still be inside this module.
bool uninstall();

} // namespace host_input
