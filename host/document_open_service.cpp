#include "document_open_service.hpp"

#include "client_kind.hpp"
#include "library_store.hpp"

#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QTimer>

namespace volition::host
{
	DocumentOpenService::DocumentOpenService(mps::host::ShellApp* app, LibraryStore* library, QObject* parent)
		: QObject(parent)
		, m_app(app)
		, m_library(library)
	{
		if (!m_app)
		{
			return;
		}
		connect(m_app, &mps::host::ShellApp::appContentViewReady, this,
				[this](const QString& appName, qint64 tabId)
				{
					flushPendingForApp(appName, tabId);
				});
		connect(m_app, &mps::host::ShellApp::clientLaunchFailed, this,
				[this](const QString& appName, const QString& reason)
				{
					onClientLaunchFailed(appName, reason);
				});
	}

	qint64 DocumentOpenService::findOpenTabForPath(const QString& absolutePath) const
	{
		if (!m_app || absolutePath.isEmpty())
		{
			return 0;
		}
		if (const auto it = m_pathToTab.constFind(absolutePath); it != m_pathToTab.cend())
		{
			if (m_app->shellForTab(it.value()))
			{
				return it.value();
			}
		}
		// In-flight load: activate the pending tab rather than launching a second one.
		if (const auto pit = m_pendingPathToTab.constFind(absolutePath); pit != m_pendingPathToTab.cend())
		{
			if (m_app->shellForTab(pit.value()))
			{
				return pit.value();
			}
		}
		return 0;
	}

	void DocumentOpenService::forgetTab(qint64 tabId)
	{
		const auto it = m_tabToPath.constFind(tabId);
		if (it == m_tabToPath.cend())
		{
			return;
		}
		m_pathToTab.remove(it.value());
		m_tabToPath.erase(it);
	}

	void DocumentOpenService::rememberOpen(qint64 tabId, const QString& absolutePath)
	{
		if (tabId == 0 || absolutePath.isEmpty())
		{
			return;
		}
		forgetTab(tabId);
		if (const qint64 old = m_pathToTab.value(absolutePath, 0); old != 0 && old != tabId)
		{
			m_tabToPath.remove(old);
		}
		m_pathToTab.insert(absolutePath, tabId);
		m_tabToPath.insert(tabId, absolutePath);
	}

	void DocumentOpenService::sendOpen(qint64 tabId, const QString& path)
	{
		if (!m_app || tabId == 0 || path.isEmpty())
		{
			return;
		}
		const QString absolute = QFileInfo(path).absoluteFilePath();
		// Do not publish the title/path mapping until the Client confirms the
		// load. A failed open used to leave a filename tab that could never be
		// retried because the Host index still pointed at it.
		const QPointer<DocumentOpenService> self(this);
		m_app->invokeOnTab(tabId, QStringLiteral("volition.open_document"), absolute.toUtf8(),
						   [self, tabId, absolute](bool ok, const QByteArray&, const QString& error)
						   {
							   if (!self)
							   {
								   return;
							   }
							   if (!ok)
							   {
								   self->forgetTab(tabId);
								   self->m_pendingPathToTab.remove(absolute);
								   if (auto* shell = self->m_app->shellForTab(tabId))
								   {
									   QMessageBox::warning(shell, DocumentOpenService::tr("Volition"),
															DocumentOpenService::tr("Failed to open:\n%1\n\n%2").arg(absolute, error));
								   }
								   return;
							   }
							   self->m_pendingPathToTab.remove(absolute);
							   self->rememberOpen(tabId, absolute);
							   self->m_app->setTabTitle(tabId, QFileInfo(absolute).fileName());
						   });
	}

	void DocumentOpenService::onClientLaunchFailed(const QString& appName, const QString& reason)
	{
		// A launch died before its first ContentView: drop this app's queued opens
		// immediately and warn, rather than waiting for the 30 s backstop timer.
		for (int i = 0; i < m_pending.size();)
		{
			if (m_pending[i].appName != appName)
			{
				++i;
				continue;
			}
			const QString path = m_pending[i].path;
			const QPointer<mps::host::ShellWindow> shell = m_pending[i].shell;
			m_pending.removeAt(i);
			QWidget* parent = shell ? static_cast<QWidget*>(shell.data()) : QApplication::activeWindow();
			QMessageBox::warning(parent, tr("Volition"), tr("Failed to open:\n%1\n\n%2").arg(path, reason));
		}
	}

	void DocumentOpenService::flushPendingForApp(const QString& appName, qint64 tabId)
	{
		if (!m_app)
		{
			return;
		}
		// Only deliver to the window that produced this ContentView. Using the
		// oldest request for the app regardless of window put documents into the
		// wrong top-level window when several were being opened at once.
		mps::host::ShellWindow* targetShell = m_app->shellForTab(tabId);
		if (!targetShell)
		{
			return;
		}
		int pick = -1;
		for (int i = 0; i < m_pending.size();)
		{
			if (m_pending[i].appName != appName)
			{
				++i;
				continue;
			}
			if (m_pending[i].shell.isNull())
			{
				m_pending.removeAt(i);
				continue;
			}
			if (m_pending[i].shell.data() == targetShell)
			{
				pick = i;
				break;
			}
			++i;
		}
		if (pick < 0)
		{
			return;
		}
		const QString path = m_pending[pick].path;
		m_pending.removeAt(pick);
		// Bind the in-flight index before sending: a synchronous failure callback
		// (e.g. no live session for the tab) must find and remove it.
		m_pendingPathToTab.insert(path, tabId);
		sendOpen(tabId, path);
	}

	void DocumentOpenService::openPath(mps::host::ShellWindow* shell, const QString& path)
	{
		if (!m_app || !shell || path.isEmpty())
		{
			return;
		}
		const QString kind = clientKindForPath(path);
		if (kind.isEmpty())
		{
			QMessageBox::warning(shell, tr("Volition"), tr("Unsupported file type:\n%1").arg(QFileInfo(path).fileName()));
			return;
		}
		const QString absolute = QFileInfo(path).absoluteFilePath();
		if (!QFileInfo::exists(absolute))
		{
			QMessageBox::warning(shell, tr("Volition"), tr("File not found:\n%1").arg(path));
			return;
		}

		if (m_library)
		{
			m_library->recordOpened(absolute);
		}

		// Drop stale mappings (tab closed) before reuse check.
		if (const auto it = m_pathToTab.constFind(absolute); it != m_pathToTab.cend() && !m_app->shellForTab(it.value()))
		{
			forgetTab(it.value());
		}

		if (const qint64 existing = findOpenTabForPath(absolute); existing != 0)
		{
			if (mps::host::ShellWindow* owner = m_app->shellForTab(existing))
			{
				m_app->activateTab(owner, existing);
			}
			return;
		}

		m_pending.push_back(Pending{kind, absolute, shell});
		// A launch can fail without ever producing appContentViewReady (no exe,
		// handshake timeout, queue dropped). Do not leave the request pending
		// forever with no feedback.
		const QPointer<DocumentOpenService> self(this);
		QTimer::singleShot(30000, this,
						   [self, kind, absolute]()
						   {
							   if (!self)
							   {
								   return;
							   }
							   for (int i = 0; i < self->m_pending.size(); ++i)
							   {
								   if (self->m_pending[i].appName == kind && self->m_pending[i].path == absolute)
								   {
									   self->m_pending.removeAt(i);
									   QMessageBox::warning(QApplication::activeWindow(), DocumentOpenService::tr("Volition"),
															DocumentOpenService::tr("Timed out opening:\n%1").arg(absolute));
									   return;
								   }
							   }
						   });
		m_app->createClientOn(shell, kind);
	}

	void DocumentOpenService::openWithDialog(mps::host::ShellWindow* shell)
	{
		if (!shell)
		{
			return;
		}
		const QString path = QFileDialog::getOpenFileName(shell, tr("Open Document"), QString(), openFileDialogFilter());
		if (!path.isEmpty())
		{
			openPath(shell, path);
		}
	}

	bool handleClientOpenRequest(DocumentOpenService* openService, mps::host::ShellWindow* shell, const QString& method,
								 const QByteArray& params, QString* error)
	{
		if (method != QLatin1String("volition.request_open"))
		{
			return false;
		}
		const QString path = QString::fromUtf8(params);
		if (path.isEmpty())
		{
			if (error)
			{
				*error = QStringLiteral("empty path");
			}
			// false + error answers RpcError (returning true here would answer
			// invoke_result("ok") and drop *error, hiding the invalid request).
			return false;
		}
		if (!QFileInfo(path).isAbsolute())
		{
			// openPath resolves relative paths against the Host CWD; a Client
			// cannot guarantee that, so reject non-absolute paths outright.
			if (error)
			{
				*error = QStringLiteral("path must be absolute");
			}
			return false;
		}
		if (openService)
		{
			openService->openPath(shell, path);
		}
		return true;
	}
} // namespace volition::host
