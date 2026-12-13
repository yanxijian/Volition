#ifndef __VOLITION_HOST_DOCUMENT_OPEN_SERVICE_H__
#define __VOLITION_HOST_DOCUMENT_OPEN_SERVICE_H__

#include "shell_app.hpp"
#include "shell_window.hpp"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVector>

namespace volition::host
{
	class LibraryStore;

	/// Routes Open path → clientKind → new Host Tab (or activate if path already open).
	class DocumentOpenService final : public QObject
	{
		Q_OBJECT
		// Unit test verifies the in-flight index lifecycle without launching a
		// Client process (no MPS public seam creates a tab without QProcess).
		friend class PendingOpenIndexTest;

	public:
		explicit DocumentOpenService(mps::host::ShellApp* app, LibraryStore* library = nullptr, QObject* parent = nullptr);

		void setLibraryStore(LibraryStore* library)
		{
			m_library = library;
		}

		void openPath(mps::host::ShellWindow* shell, const QString& path);
		void openWithDialog(mps::host::ShellWindow* shell);

	private:
		struct Pending
		{
			QString appName;
			QString path;
			QPointer<mps::host::ShellWindow> shell;
		};

		void flushPendingForApp(const QString& appName, qint64 tabId);
		void sendOpen(qint64 tabId, const QString& path);
		void onClientLaunchFailed(const QString& appName, const QString& reason);
		[[nodiscard]] qint64 findOpenTabForPath(const QString& absolutePath) const;
		void rememberOpen(qint64 tabId, const QString& absolutePath);
		void forgetTab(qint64 tabId);

		mps::host::ShellApp* m_app = nullptr;
		LibraryStore* m_library = nullptr;
		QVector<Pending> m_pending;
		QHash<QString, qint64> m_pathToTab;
		QHash<qint64, QString> m_tabToPath;
		/// In-flight opens: path → tab whose load Invoke is still pending. Written
		/// when flushPendingForApp binds a tab; moved to m_pathToTab on ack success;
		/// removed on failure / timeout / clientLaunchFailed. A second open of the
		/// same path during the load window activates this tab instead of relaunching.
		QHash<QString, qint64> m_pendingPathToTab;
	};

	/// Client → Host "volition.request_open" gate: validates method/path and
	/// forwards an absolute path to openPath. Returns true (invoke_result ok) for
	/// a valid absolute path; false + *error (RpcError) for an empty or relative
	/// path; false with empty *error (ERROR_UNIMPLEMENTED) for other methods.
	/// Testable without a live DocumentOpenService for the invalid cases.
	[[nodiscard]] bool handleClientOpenRequest(DocumentOpenService* openService, mps::host::ShellWindow* shell, const QString& method,
											   const QByteArray& params, QString* error);
} // namespace volition::host

#endif // __VOLITION_HOST_DOCUMENT_OPEN_SERVICE_H__
