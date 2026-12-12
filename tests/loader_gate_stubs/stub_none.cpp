#include <windows.h>

// Phase 4 loader-gate stub: NO Volition entry points at all.
BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved)
{
	(void)hInst;
	(void)reason;
	(void)reserved;
	return TRUE;
}
