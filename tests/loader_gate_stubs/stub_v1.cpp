#include <windows.h>

// Phase 4 loader-gate stub: exports the versioned V1 entry and returns 42.
extern "C" __declspec(dllexport) int VolitionClientRunV1(int argc, char** argv)
{
	(void)argc;
	(void)argv;
	return 42;
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved)
{
	(void)hInst;
	(void)reason;
	(void)reserved;
	return TRUE;
}
