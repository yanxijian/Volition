#include <windows.h>

// Phase 4 loader-gate stub: exports ONLY the legacy unversioned entry.
// Returns 0 on purpose: if the loader ever called it, the test would see 0
// instead of the gate exit code 5.
extern "C" __declspec(dllexport) int VolitionClientRun(int argc, char** argv)
{
	(void)argc;
	(void)argv;
	return 0;
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved)
{
	(void)hInst;
	(void)reason;
	(void)reserved;
	return TRUE;
}
