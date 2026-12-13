// Phase A: tri-state open semantics, title publication timing, and the stable
// error prefixes (not-found: / io: / closed:). No QProcess and no Host involved.
#include "document_stack.hpp"
#include "qfluentribbon/theme_bridge.hpp"
#include "qtheme/api.hpp"
#include "qtheme/engine.hpp"
#include "text_document_view.hpp"
#include "workspace_content_view.hpp"

#include <QApplication>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace
{
	/// DocumentView stub with a controllable open outcome (no real file IO).
	class StubView : public volition::DocumentView
	{
	public:
		explicit StubView(QWidget* parent = nullptr)
			: volition::DocumentView(parent)
		{
		}
		volition::OpenResult next = volition::OpenResult::Loaded;
		QString nextError;
		QString lastOpenedPath;
		volition::OpenResult openPath(const QString& path, QString* error) override
		{
			lastOpenedPath = path;
			if (next == volition::OpenResult::Loaded)
			{
				setFilePath(path);
			}
			if (error)
			{
				*error = nextError;
			}
			return next;
		}
	};

	QString makeFile(const QTemporaryDir& dir, const QString& name, qint64 bytes)
	{
		const QString path = dir.filePath(name);
		QFile f(path);
		if (f.open(QIODevice::WriteOnly))
		{
			if (bytes > 0)
			{
				f.write(QByteArray(static_cast<int>(qMin(bytes, qint64(1 << 20))), 'x'));
			}
			f.close();
		}
		return path;
	}
} // namespace

class DocumentOpenResultTest : public QObject
{
	Q_OBJECT

private slots:
	// Failed: error prefix propagated, filename never published on the tab.
	void failedOpenDoesNotPublishTitle()
	{
		volition::DocumentStack stack;
		StubView* stub = nullptr;
		stack.setDocumentFactory(
			[&stub](QWidget* parent)
			{
				stub = new StubView(parent);
				return stub;
			});
		stack.addNewDocument(); // neutral Document1
		stub->next = volition::OpenResult::Failed;
		stub->nextError = QStringLiteral("io: boom");

		QSignalSpy titleSpy(&stack, &volition::DocumentStack::currentDocumentTitleChanged);
		QString error;
		const auto r = stack.openDocument(QStringLiteral("C:/x/secret.txt"), &error);
		QCOMPARE(r, volition::OpenResult::Failed);
		QCOMPARE(error, QStringLiteral("io: boom"));
		QCOMPARE(titleSpy.count(), 0);
		QCOMPARE(stack.tabText(0), QStringLiteral("Document1"));
	}

	// Loaded: filename published immediately.
	void loadedOpenPublishesTitle()
	{
		volition::DocumentStack stack;
		StubView* stub = nullptr;
		stack.setDocumentFactory(
			[&stub](QWidget* parent)
			{
				stub = new StubView(parent);
				return stub;
			});
		stack.addNewDocument();
		stub->next = volition::OpenResult::Loaded;

		QSignalSpy titleSpy(&stack, &volition::DocumentStack::currentDocumentTitleChanged);
		const auto r = stack.openDocument(QStringLiteral("C:/x/notes.txt"));
		QCOMPARE(r, volition::OpenResult::Loaded);
		QCOMPARE(titleSpy.count(), 1);
		QCOMPARE(stack.tabText(0), QStringLiteral("notes.txt"));
	}

	// Pending: no filename until loadFinished(true); documentLoadFinished mirrors it.
	void pendingOpenPublishesTitleOnlyOnSuccess()
	{
		volition::DocumentStack stack;
		StubView* stub = nullptr;
		stack.setDocumentFactory(
			[&stub](QWidget* parent)
			{
				stub = new StubView(parent);
				return stub;
			});
		stack.addNewDocument();
		stub->next = volition::OpenResult::Pending;

		QSignalSpy titleSpy(&stack, &volition::DocumentStack::currentDocumentTitleChanged);
		QSignalSpy loadSpy(&stack, &volition::DocumentStack::documentLoadFinished);
		const auto r = stack.openDocument(QStringLiteral("C:/x/big.txt"));
		QCOMPARE(r, volition::OpenResult::Pending);
		QCOMPARE(titleSpy.count(), 0);
		QCOMPARE(stack.tabText(0), QStringLiteral("Document1"));

		emit stub->loadFinished(true, QString());
		QCOMPARE(loadSpy.count(), 1);
		QCOMPARE(loadSpy.at(0).at(0).toBool(), true);
		QCOMPARE(stack.tabText(0), QStringLiteral("big.txt"));
		QCOMPARE(titleSpy.count(), 1);
	}

	void pendingOpenFailureKeepsTitle()
	{
		volition::DocumentStack stack;
		StubView* stub = nullptr;
		stack.setDocumentFactory(
			[&stub](QWidget* parent)
			{
				stub = new StubView(parent);
				return stub;
			});
		stack.addNewDocument();
		stub->next = volition::OpenResult::Pending;

		QSignalSpy titleSpy(&stack, &volition::DocumentStack::currentDocumentTitleChanged);
		QSignalSpy loadSpy(&stack, &volition::DocumentStack::documentLoadFinished);
		QCOMPARE(stack.openDocument(QStringLiteral("C:/x/big.txt")), volition::OpenResult::Pending);
		emit stub->loadFinished(false, QStringLiteral("io: denied"));
		QCOMPARE(loadSpy.count(), 1);
		QCOMPARE(loadSpy.at(0).at(0).toBool(), false);
		QCOMPARE(loadSpy.at(0).at(1).toString(), QStringLiteral("io: denied"));
		QCOMPARE(titleSpy.count(), 0);
		QCOMPARE(stack.tabText(0), QStringLiteral("Document1"));
	}

	// Real TextDocumentView prefixes: not-found for missing, io for a read failure,
	// Loaded for a small success, Pending for a >= threshold file.
	void textViewPrefixesAndTriState()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		volition::TextDocumentView view;

		QString error;
		QCOMPARE(view.openPath(dir.filePath(QStringLiteral("missing.txt")), &error), volition::OpenResult::Failed);
		QVERIFY(error.startsWith(QStringLiteral("not-found:")));

		const QString small = makeFile(dir, QStringLiteral("small.txt"), 16);
		QCOMPARE(view.openPath(small, &error), volition::OpenResult::Loaded);

		// A directory exists but is not a readable file -> io: read failure.
		QCOMPARE(view.openPath(dir.path(), &error), volition::OpenResult::Failed);
		QVERIFY(error.startsWith(QStringLiteral("io:")));

		const QString big = makeFile(dir, QStringLiteral("big.txt"), 600 * 1024);
		QSignalSpy loadSpy(&view, &volition::DocumentView::loadFinished);
		QCOMPARE(view.openPath(big, &error), volition::OpenResult::Pending);
		QTRY_VERIFY_WITH_TIMEOUT(loadSpy.count() >= 1, 5000);
		QCOMPARE(loadSpy.at(0).at(0).toBool(), true);
	}

	// Phase 1b: an unnamed document never reports a successful save.
	void unnamedSaveReturnsNoPath()
	{
		volition::TextDocumentView view;
		view.editor()->setPlainText(QStringLiteral("unsaved content"));
		QVERIFY(view.isModified());
		QCOMPARE(view.save(), volition::SaveResult::NoPath);
		// A failed save must not clear the dirty flag.
		QVERIFY(view.isModified());
	}

	// Phase 1b: dirty flag lifecycle — set by an edit, cleared by a successful
	// save (and the bytes actually land in the file).
	void saveClearsModifiedFlagAndWritesBytes()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = makeFile(dir, QStringLiteral("save.txt"), 8);

		volition::TextDocumentView view;
		QString error;
		QCOMPARE(view.openPath(path, &error), volition::OpenResult::Loaded);
		QVERIFY(!view.isModified());

		view.editor()->appendPlainText(QStringLiteral(" edited"));
		QVERIFY(view.isModified());
		QCOMPARE(view.save(), volition::SaveResult::Ok);
		QVERIFY(!view.isModified());

		QFile check(path);
		// QIODevice::Text on read: save() wrote through QIODevice::Text (LF -> CRLF).
		QVERIFY(check.open(QIODevice::ReadOnly | QIODevice::Text));
		QCOMPARE(QString::fromUtf8(check.readAll()), QStringLiteral("xxxxxxxx\n edited"));
	}

	// Phase 1b: a known write failure is IoError (and keeps the dirty flag).
	void saveFailureIsIoErrorAndKeepsDirty()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = makeFile(dir, QStringLiteral("locked.txt"), 8);

		volition::TextDocumentView view;
		QString error;
		QCOMPARE(view.openPath(path, &error), volition::OpenResult::Loaded);
		view.editor()->appendPlainText(QStringLiteral(" more"));
		QVERIFY(view.isModified());

		QVERIFY(QFile::setPermissions(path, QFile::ReadOwner));
		QCOMPARE(view.save(), volition::SaveResult::IoError);
		QVERIFY(view.isModified());
		QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner));
	}

	// Phase 1b: unmodified content closes without prompting — queryClose()
	// (the Host QueryCloseSubWindow gate) answers Allow.
	void queryCloseAllowsUnmodifiedDocument()
	{
		qtheme::Engine engine;
		engine.apply(qApp);
		qtheme::api::bind(&engine);
		qfluentribbon::ThemeBridge bridge;

		auto factory = [](QWidget* parent)
		{
			return new StubView(parent);
		};
		volition::WorkspaceContentView view(1, QStringLiteral("t"), &engine, &bridge, factory);
		view.realizeChrome();
		QCOMPARE(view.queryClose(), mps::client::CloseDecision::Allow);
	}

	// Phase 1c: invalid UTF-8 fails the open (io: prefix) instead of loading a
	// "successful" document with replacement characters. Sub-threshold file:
	// synchronous Failed.
	void invalidUtf8SmallFileFailsSynchronously()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = dir.filePath(QStringLiteral("bad-small.txt"));
		QFile f(path);
		QVERIFY(f.open(QIODevice::WriteOnly));
		// "ok text " + 0xC3 0x28 (invalid 2-byte sequence start) + " tail"
		f.write(QByteArrayLiteral("ok text \xC3\x28 tail"));
		f.close();

		volition::TextDocumentView view;
		QString error;
		QCOMPARE(view.openPath(path, &error), volition::OpenResult::Failed);
		QVERIFY(error.startsWith(QStringLiteral("io:")));
		QVERIFY(error.contains(QStringLiteral("invalid UTF-8"), Qt::CaseInsensitive));
		// The failed open must not keep a path attached (Save would clobber it).
		QVERIFY(view.filePath().isEmpty());
	}

	// Phase 1c: same for a >= threshold file — the async Pending load finishes
	// as a failure with the io: prefix, never as a replaced-character success.
	void invalidUtf8LargeFileFailsPendingLoad()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = dir.filePath(QStringLiteral("bad-big.txt"));
		QFile f(path);
		QVERIFY(f.open(QIODevice::WriteOnly));
		const QByteArray filler(600 * 1024, 'x');
		f.write(filler);
		f.write(QByteArrayLiteral(" \xC3\x28 "));
		f.close();

		volition::TextDocumentView view;
		QSignalSpy loadSpy(&view, &volition::DocumentView::loadFinished);
		QString error;
		QCOMPARE(view.openPath(path, &error), volition::OpenResult::Pending);
		QTRY_VERIFY_WITH_TIMEOUT(loadSpy.count() >= 1, 5000);
		QCOMPARE(loadSpy.at(0).at(0).toBool(), false);
		const QString loadError = loadSpy.at(0).at(1).toString();
		QVERIFY(loadError.startsWith(QStringLiteral("io:")));
		QVERIFY(loadError.contains(QStringLiteral("invalid UTF-8"), Qt::CaseInsensitive));
		QVERIFY(view.filePath().isEmpty());
	}

	// Phase 1c: valid multi-byte UTF-8 still loads fine (the strict decoder
	// must not reject legitimate content).
	void validUtf8MultibyteStillLoads()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = dir.filePath(QStringLiteral("good.txt"));
		QFile f(path);
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write(QByteArrayLiteral("caf\xc3\xa9 \xe4\xb8\xad\xe6\x96\x87 \xf0\x9f\x98\x80"));
		f.close();

		volition::TextDocumentView view;
		QString error;
		QCOMPARE(view.openPath(path, &error), volition::OpenResult::Loaded);
		QCOMPARE(view.editor()->toPlainText(), QStringLiteral("café 中文 😀"));
		QVERIFY(view.filePath() == path);
	}

	// Destroying a WorkspaceContentView while an open is Pending fails the deferred
	// Invoke with the stable "closed: tab closed" message.
	void closingPendingViewFailsWithClosedPrefix()
	{
		qtheme::Engine engine;
		engine.apply(qApp);
		qtheme::api::bind(&engine);
		qfluentribbon::ThemeBridge bridge;

		StubView* stub = nullptr;
		auto factory = [&stub](QWidget* parent)
		{
			stub = new StubView(parent);
			return stub;
		};
		auto* view = new volition::WorkspaceContentView(1, QStringLiteral("t"), &engine, &bridge, factory);
		view->realizeChrome();
		QVERIFY(stub);
		stub->next = volition::OpenResult::Pending;

		QString captured;
		bool called = false;
		view->setPendingOpenCallback(
			[&called, &captured](bool ok, const QString& err)
			{
				called = true;
				captured = err;
			});
		QCOMPARE(view->openDocumentWithResult(QStringLiteral("C:/x/big.txt")), volition::OpenResult::Pending);

		delete view; // tab closed while Pending
		QVERIFY(called);
		QCOMPARE(captured, QStringLiteral("closed: tab closed"));
	}

	// Phase 4: Client Open routes through the Host handler when set, and never
	// touches the local DocumentStack in that case.
	void requestOpenPathCallsHandlerAndSkipsLocalOpen()
	{
		qtheme::Engine engine;
		engine.apply(qApp);
		qtheme::api::bind(&engine);
		qfluentribbon::ThemeBridge bridge;

		StubView* stub = nullptr;
		auto factory = [&stub](QWidget* parent)
		{
			stub = new StubView(parent);
			return stub;
		};
		volition::WorkspaceContentView view(1, QStringLiteral("t"), &engine, &bridge, factory);
		view.realizeChrome();
		QVERIFY(stub);

		auto* win = dynamic_cast<volition::WorkspaceWindow*>(view.widget());
		QVERIFY(win);

		QString handledPath;
		win->setOpenPathHandler(
			[&handledPath](const QString& path) -> bool
			{
				handledPath = path;
				return true;
			});

		win->requestOpenPath(QStringLiteral("C:/x/a.txt"));
		QCOMPARE(handledPath, QStringLiteral("C:/x/a.txt"));
		QVERIFY(stub->lastOpenedPath.isEmpty()); // local open never ran
	}

	// Without a Host handler, Open falls back to the local DocumentStack open.
	void requestOpenPathFallsBackToLocalOpenWhenNoHandler()
	{
		qtheme::Engine engine;
		engine.apply(qApp);
		qtheme::api::bind(&engine);
		qfluentribbon::ThemeBridge bridge;

		StubView* stub = nullptr;
		auto factory = [&stub](QWidget* parent)
		{
			stub = new StubView(parent);
			return stub;
		};
		volition::WorkspaceContentView view(1, QStringLiteral("t"), &engine, &bridge, factory);
		view.realizeChrome();
		QVERIFY(stub);
		stub->next = volition::OpenResult::Loaded;

		auto* win = dynamic_cast<volition::WorkspaceWindow*>(view.widget());
		QVERIFY(win);

		win->requestOpenPath(QStringLiteral("C:/x/b.txt"));
		QCOMPARE(stub->lastOpenedPath, QStringLiteral("C:/x/b.txt"));
	}
};

QTEST_MAIN(DocumentOpenResultTest)
#include "document_open_result_test.moc"
