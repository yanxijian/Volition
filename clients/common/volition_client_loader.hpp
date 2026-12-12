#ifndef __VOLITION_CLIENT_LOADER_H__
#define __VOLITION_CLIENT_LOADER_H__

#include <QString>

#ifdef Q_OS_WIN
#include <cstdio>
#include <windows.h>
#endif

namespace volition
{
	/// Load sibling volition_<kind>.dll next to the thin exe and call
	/// VolitionClientRunV1. Exit codes (kept stable; 5 is the Phase 4
	/// plugin-version gate):
	///   2  non-Windows loader (TBD)
	///   3  LoadLibrary failed
	///   4  no recognizable entry point at all
	///   5  versioned entry VolitionClientRunV1 missing but the legacy
	///      unversioned VolitionClientRun present: exe/DLL version mismatch.
	///      The DLL is NOT called: no QApplication and no Qt event loop are
	///      ever created (QtCore itself is already loaded by the thin exe).
	///   >= anything else: the client's own exit code.
	inline int loadAndRunClientLibrary(const QString& libraryBaseName, int argc, char** argv)
	{
#ifdef Q_OS_WIN
		const QString dllName = libraryBaseName + QStringLiteral(".dll");
		const HMODULE mod = LoadLibraryW(reinterpret_cast<LPCWSTR>(dllName.utf16()));
		if (!mod)
		{
			const DWORD err = GetLastError();
			fwprintf(stderr, L"[volition] LoadLibraryW(%s) failed err=%lu\n", reinterpret_cast<LPCWSTR>(dllName.utf16()), err);
			return 3;
		}
		using RunFn = int (*)(int, char**);
		// Phase 4 plugin startup gate: version is carried by the export NAME.
		// A DLL without the V1 entry never runs — no QApplication, no event
		// loop (QtCore is already loaded by the thin exe itself).
		const auto run = reinterpret_cast<RunFn>(GetProcAddress(mod, "VolitionClientRunV1"));
		if (!run)
		{
			if (GetProcAddress(mod, "VolitionClientRun"))
			{
				fwprintf(stderr, L"[volition] %s exports legacy VolitionClientRun (no V1): exe/DLL version mismatch\n",
						 reinterpret_cast<LPCWSTR>(dllName.utf16()));
				FreeLibrary(mod);
				return 5;
			}
			FreeLibrary(mod);
			return 4;
		}
		const int rc = run(argc, argv);
		// Keep module loaded for process lifetime (Qt/MPS objects may outlive return).
		(void)mod;
		return rc;
#else
		(void)libraryBaseName;
		(void)argc;
		(void)argv;
		return 2; // non-Windows loader TBD
#endif
	}
} // namespace volition

#endif // __VOLITION_CLIENT_LOADER_H__
