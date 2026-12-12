#ifndef __VOLITION_CLIENT_EXPORT_H__
#define __VOLITION_CLIENT_EXPORT_H__

// Shared C ABI for thin Client exes loading volition_<kind>.dll.

#if defined(_WIN32)
#if defined(VOLITION_CLIENT_LIB_BUILD)
#define VOLITION_CLIENT_EXPORT __declspec(dllexport)
#else
#define VOLITION_CLIENT_EXPORT __declspec(dllimport)
#endif
#else
#if defined(VOLITION_CLIENT_LIB_BUILD)
#define VOLITION_CLIENT_EXPORT __attribute__((visibility("default")))
#else
#define VOLITION_CLIENT_EXPORT
#endif
#endif

#ifdef __cplusplus
extern "C"
{
#endif

	/// Entry point implemented by each volition_<kind> shared library.
	/// Phase 4: the export is versioned by NAME — the thin exe resolves
	/// GetProcAddress("VolitionClientRunV1"). A version bump ships a new
	/// suffix (V2, ...) and the exe keeps refusing older DLLs with a
	/// dedicated exit code BEFORE entering Qt. Thin exes and client DLLs
	/// must be updated together (same commit).
	VOLITION_CLIENT_EXPORT int VolitionClientRunV1(int argc, char** argv);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // __VOLITION_CLIENT_EXPORT_H__
