// Phase A: in-flight open index lifecycle. No QProcess is started — the launch
// failure path uses an empty Client exe (ShellApp emits clientLaunchFailed without
// creating a process), and the sendOpen failure path uses a tab with no live shell.
#include "document_open_service.hpp"
#include "shell_app.hpp"
#include "shell_window.hpp"

#include <QApplication>
#include <QFile>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

namespace volition::host
{
	class PendingOpenIndexTest : public QObject
	{
		Q_OBJECT

	private slots:
		void init()
		{
			// Auto-dismiss any modal warning so the synchronous open path does not
			// block the test. The timer fires inside QMessageBox's local event loop.
			m_dismiss = new QTimer(this);
			m_dismiss->setInterval(5);
			connect(m_dismiss, &QTimer::timeout, this,
					[]()
					{
						if (QWidget* w = QApplication::activeModalWidget())
						{
							w->close();
						}
					});
			m_dismiss->start();
		}

		void cleanup()
		{
			if (m_dismiss)
			{
				m_dismiss->stop();
				m_dismiss->deleteLater();
				m_dismiss = nullptr;
			}
		}

		// A launch that dies before its first ContentView drops the queued open
		// immediately (no 30 s wait) and a second open re-launches rather than
		// activating a stale in-flight tab.
		void launchFailureClearsPendingQueue()
		{
			QTemporaryDir dir;
			QVERIFY(dir.isValid());
			const QString path = dir.filePath(QStringLiteral("doc.txt"));
			QFile f(path);
			QVERIFY(f.open(QIODevice::WriteOnly));
			f.write("hello");
			f.close();

			mps::host::ShellApp app(QStringLiteral("")); // empty exe: no QProcess on launch
			mps::host::ShellWindow* shell = app.createShell({}, {}, false);
			QVERIFY(shell);
			DocumentOpenService svc(&app, nullptr);

			int failures = 0;
			QObject::connect(&app, &mps::host::ShellApp::clientLaunchFailed, &app,
							 [&failures](const QString&, const QString&)
							 {
								 ++failures;
							 });

			svc.openPath(shell, path);
			QCOMPARE(failures, 1);
			QVERIFY(svc.m_pending.isEmpty());
			QVERIFY(svc.m_pendingPathToTab.isEmpty());

			// Pending queue was cleared, so the same path queues and fails again
			// instead of being treated as already in flight.
			svc.openPath(shell, path);
			QCOMPARE(failures, 2);
			QVERIFY(svc.m_pending.isEmpty());
		}

		// sendOpen on a tab with no live shell fails synchronously and must remove
		// the in-flight index entry (no dialog because the tab has no shell).
		void sendOpenFailureRemovesInFlightIndex()
		{
			mps::host::ShellApp app(QStringLiteral(""));
			mps::host::ShellWindow* shell = app.createShell({}, {}, false);
			QVERIFY(shell);
			DocumentOpenService svc(&app, nullptr);

			const QString path = QStringLiteral("C:/volition-pending-test/absent.txt");
			svc.m_pendingPathToTab.insert(path, 7);
			QCOMPARE(svc.m_pendingPathToTab.value(path), qint64(7));

			svc.sendOpen(7, path); // invokeOnTab: tab 7 has no shell -> synchronous failure
			QVERIFY(svc.m_pendingPathToTab.isEmpty());
			QVERIFY(svc.m_pathToTab.isEmpty());
		}

		// The committed index (ack success) and forgetTab (tab closed) invariants.
		void rememberAndForgetMaintainIndex()
		{
			mps::host::ShellApp app(QStringLiteral(""));
			DocumentOpenService svc(&app, nullptr);
			const QString path = QStringLiteral("C:/volition-pending-test/committed.txt");

			svc.rememberOpen(9, path);
			QCOMPARE(svc.m_pathToTab.value(path), qint64(9));
			QCOMPARE(svc.m_tabToPath.value(qint64(9)), path);

			// forgetTab clears the committed index but leaves the in-flight index
			// alone (the failure callback removes that separately).
			svc.m_pendingPathToTab.insert(path, 9);
			svc.forgetTab(9);
			QVERIFY(svc.m_pathToTab.isEmpty());
			QVERIFY(svc.m_tabToPath.isEmpty());
			QCOMPARE(svc.m_pendingPathToTab.value(path), qint64(9));

			svc.m_pendingPathToTab.remove(path);
			QVERIFY(svc.m_pendingPathToTab.isEmpty());
		}

		// Client → Host "volition.request_open" gate: only that method is
		// recognized; empty and relative paths are rejected before openPath.
		void handleClientOpenRequestIgnoresUnknownMethod()
		{
			QString error;
			QVERIFY(!handleClientOpenRequest(nullptr, nullptr, QStringLiteral("product.other"), {}, &error));
			QVERIFY(error.isEmpty());
		}

		void handleClientOpenRequestRejectsEmptyPath()
		{
			QString error;
			QVERIFY(!handleClientOpenRequest(nullptr, nullptr, QStringLiteral("volition.request_open"), {}, &error));
			QCOMPARE(error, QStringLiteral("empty path"));
		}

		void handleClientOpenRequestRejectsRelativePath()
		{
			QString error;
			QVERIFY(!handleClientOpenRequest(nullptr, nullptr, QStringLiteral("volition.request_open"), QByteArrayLiteral("relative.txt"),
											 &error));
			QCOMPARE(error, QStringLiteral("path must be absolute"));
		}

	private:
		QTimer* m_dismiss = nullptr;
	};
} // namespace volition::host

QTEST_MAIN(volition::host::PendingOpenIndexTest)
#include "pending_open_index_test.moc"
