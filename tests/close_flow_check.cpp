// Phase 1b manual-acceptance harness: the four close-flow scenarios from the
// execution plan, driven through the REAL product stack (ClientApp +
// WorkspaceContentView + WorkspaceWindow + DocumentStack + TextDocumentView
// and the REAL modal QMessageBox), with the user's answer simulated by
// clicking the actual dialog buttons. Not a golden-image or mock test: if the
// prompt path regresses, this harness goes red.
//
// Scenarios (execution plan, Phase 1b completion criteria):
//   1. Modified document + close -> prompt; Cancel -> tab kept, edits kept.
//   2. Discard -> tab closes, file untouched.
//   3. Save -> tab closes, content persisted (re-open shows it).
//   4a. Unnamed document + Save -> failure box, Deny, tab kept.
//   4b. Read-only target + Save -> failure box, Deny, tab kept.
//   5. Reentry probe: a second QueryClose while the prompt is up must not
//      stack a second dialog.
//
// The Host side is a loopback QLocalServer + EnvelopeChannel; the tab "stays"
// is asserted as accept=false plus no SubWindowRemoved, the tab "closes" as
// accept=true plus SubWindowRemoved + view destruction.
#include "client_app.hpp"
#include "envelope_builder.hpp"
#include "envelope_channel.hpp"
#include "mps_util.hpp"
#include "qfluentribbon/theme_bridge.hpp"
#include "qtheme/api.hpp"
#include "qtheme/engine.hpp"
#include "text_document_view.hpp"
#include "workspace_content_view.hpp"

#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMessageBox>
#include <QPointer>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QVector>

#include <functional>
#include <memory>

namespace
{
	bool waitUntil(const std::function<bool()>& predicate, int timeoutMs = 5000)
	{
		QElapsedTimer timer;
		timer.start();
		while (!predicate())
		{
			if (timer.elapsed() > timeoutMs)
			{
				return false;
			}
			QEventLoop loop;
			QTimer::singleShot(10, &loop, &QEventLoop::quit);
			loop.exec();
		}
		return true;
	}

	QString writeFile(const QTemporaryDir& dir, const QString& name, const QByteArray& bytes)
	{
		const QString path = dir.filePath(name);
		QFile f(path);
		f.open(QIODevice::WriteOnly);
		f.write(bytes);
		f.close();
		return path;
	}

	QString readFileText(const QString& path)
	{
		QFile f(path);
		f.open(QIODevice::ReadOnly | QIODevice::Text);
		return QString::fromUtf8(f.readAll());
	}

	/// Clicks the real QMessageBox buttons according to a scripted queue,
	/// optionally holding each dialog open for clickDelayMs first (so a
	/// reentrant envelope has a window to arrive mid-dialog). Any dialog that
	/// appears without a queued step is recorded as unexpected and rejected
	/// (that is the reentry probe's signal).
	class ModalDriver final : public QObject
	{
	public:
		explicit ModalDriver(QObject* parent)
			: QObject(parent)
		{
			m_timer.setInterval(10);
			connect(&m_timer, &QTimer::timeout, this, &ModalDriver::poll);
		}

		void arm(const QVector<QMessageBox::StandardButton>& roles, int clickDelayMs = 0)
		{
			m_steps = roles;
			m_clickDelayMs = clickDelayMs;
			m_seen = 0;
			m_unexpected = 0;
			m_maxSimultaneous = 0;
			m_timer.start();
		}

		void stop()
		{
			m_timer.stop();
		}

		[[nodiscard]] int seen() const
		{
			return m_seen;
		}

		[[nodiscard]] int unexpected() const
		{
			return m_unexpected;
		}

		/// Highest number of message boxes alive at the same time. The close
		/// flow must never stack prompts.
		[[nodiscard]] int maxSimultaneous() const
		{
			return m_maxSimultaneous;
		}

	private:
		void poll()
		{
			int liveDialogs = 0;
			for (QWidget* w : QApplication::topLevelWidgets())
			{
				if (qobject_cast<QMessageBox*>(w))
				{
					++liveDialogs;
				}
			}
			m_maxSimultaneous = qMax(m_maxSimultaneous, liveDialogs);
			QMessageBox* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
			if (!box || m_handled.contains(box))
			{
				return;
			}
			m_handled.append(box);
			if (!m_steps.isEmpty())
			{
				++m_seen;
				const QMessageBox::StandardButton role = m_steps.takeFirst();
				if (m_clickDelayMs > 0)
				{
					QPointer<QMessageBox> guard(box);
					QTimer::singleShot(m_clickDelayMs, this,
									   [guard, role]()
									   {
										   if (!guard)
										   {
											   return;
										   }
										   QAbstractButton* button = guard->button(role);
										   if (button)
										   {
											   button->click();
										   }
										   else
										   {
											   guard->accept();
										   }
									   });
				}
				else if (QAbstractButton* button = box->button(role))
				{
					button->click();
				}
				else
				{
					box->accept();
				}
			}
			else
			{
				++m_unexpected;
				box->reject();
			}
		}

		QTimer m_timer;
		QVector<QMessageBox::StandardButton> m_steps;
		int m_clickDelayMs = 0;
		QVector<QPointer<QMessageBox>> m_handled;
		int m_seen = 0;
		int m_unexpected = 0;
		int m_maxSimultaneous = 0;
	};

	struct RxEnvelope
	{
		bool hasQueryCloseResult = false;
		bool accept = false;
		bool hasSubWindowRemoved = false;
	};

	class Sink final : public QObject
	{
	public:
		explicit Sink(mps::ipc::EnvelopeChannel* channel)
		{
			channel->setHandler(
				[this](mps::ipc::EnvelopePtr env)
				{
					RxEnvelope rx;
					rx.hasQueryCloseResult = env->has_query_close_sub_window_result();
					if (rx.hasQueryCloseResult)
					{
						rx.accept = env->query_close_sub_window_result().accept();
					}
					rx.hasSubWindowRemoved = env->has_sub_window_removed();
					m_received << rx;
				});
		}

		[[nodiscard]] int closeResults(bool accept) const
		{
			int n = 0;
			for (const RxEnvelope& rx : m_received)
			{
				if (rx.hasQueryCloseResult && rx.accept == accept)
				{
					++n;
				}
			}
			return n;
		}

		[[nodiscard]] bool subWindowRemoved() const
		{
			for (const RxEnvelope& rx : m_received)
			{
				if (rx.hasSubWindowRemoved)
				{
					return true;
				}
			}
			return false;
		}

	private:
		QVector<RxEnvelope> m_received;
	};

	mps::ipc::EnvelopePtr makeCreateSubWindow(qint64 tabId, const QString& title)
	{
		auto env =
			mps::ipc::makeEnvelope(1, mps::ipc::newCorrelationId(), shell::ipc::v1::DIR_REQ, QDateTime::currentMSecsSinceEpoch(), 0, tabId);
		env->mutable_create_sub_window()->set_title(title.toStdString());
		return env;
	}

	mps::ipc::EnvelopePtr makeQueryClose(qint64 tabId)
	{
		auto env =
			mps::ipc::makeEnvelope(1, mps::ipc::newCorrelationId(), shell::ipc::v1::DIR_REQ, QDateTime::currentMSecsSinceEpoch(), 0, tabId);
		env->mutable_query_close_sub_window();
		return env;
	}

	/// One full loopback client with the real Volition workspace stack.
	struct Harness
	{
		QString endpoint;
		QLocalServer server;
		QLocalSocket* peer = nullptr;
		std::unique_ptr<mps::ipc::EnvelopeChannel> hostChannel;
		std::unique_ptr<Sink> sink;
		std::unique_ptr<qtheme::Engine> engine;
		std::unique_ptr<qfluentribbon::ThemeBridge> bridge;
		std::unique_ptr<mps::client::ClientApp> client;
		volition::WorkspaceContentView* view = nullptr;

		explicit Harness(const std::function<volition::DocumentView*(QWidget*)>& documentFactory)
		{
			endpoint = QStringLiteral("mps-flow-%1").arg(QString::fromStdString(mps::ipc::newCorrelationId()));
			QLocalServer::removeServer(endpoint);
			QVERIFY2(server.listen(endpoint), qPrintable(server.errorString()));

			engine = std::make_unique<qtheme::Engine>();
			engine->apply(qApp);
			qtheme::api::bind(engine.get());
			bridge = std::make_unique<qfluentribbon::ThemeBridge>();

			auto factory = [this, documentFactory](qint64 tabId, const QString& title)
			{
				auto v = std::make_unique<volition::WorkspaceContentView>(tabId, title, engine.get(), bridge.get(), documentFactory);
				view = v.get();
				return v;
			};
			client = std::make_unique<mps::client::ClientApp>(endpoint, QStringLiteral("token"), std::move(factory));
			client->connectToHost();

			QVERIFY2(server.waitForNewConnection(2000), "client never connected");
			peer = server.nextPendingConnection();
			QVERIFY(peer != nullptr);
			hostChannel = std::make_unique<mps::ipc::EnvelopeChannel>(peer, nullptr);
			sink = std::make_unique<Sink>(hostChannel.get());
		}

		/// Create the tab and return its real TextDocumentView (null on any
		/// setup failure; callers assert).
		[[nodiscard]] volition::TextDocumentView* makeTextTab(qint64 tabId)
		{
			MPS_IGNORE_RESULT(hostChannel->send(makeCreateSubWindow(tabId, QStringLiteral("Tab %1").arg(tabId))));
			if (!waitUntil(
					[this]
					{
						return view != nullptr;
					}))
			{
				return nullptr;
			}
			view->realizeChrome();
			volition::WorkspaceWindow* win = dynamic_cast<volition::WorkspaceWindow*>(view->widget());
			if (!win || !win->documentStack())
			{
				return nullptr;
			}
			return dynamic_cast<volition::TextDocumentView*>(win->documentStack()->currentWidget());
		}

		void queryClose(qint64 tabId)
		{
			MPS_IGNORE_RESULT(hostChannel->send(makeQueryClose(tabId)));
		}
	};
} // namespace

class CloseFlowCheckTest : public QObject
{
	Q_OBJECT

private slots:
	void cancelKeepsTabAndEdits();
	void discardClosesTabWithoutWriting();
	void saveClosesTabAndPersists();
	void unnamedSaveFailsAndKeepsTab();
	void readOnlySaveFailsAndKeepsTab();
	void reentryProbeSingleDialog();

private:
	ModalDriver m_driver{this};
};

void CloseFlowCheckTest::cancelKeepsTabAndEdits()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString path = writeFile(dir, QStringLiteral("flow.txt"), QByteArrayLiteral("base"));
	Harness h(
		[](QWidget* parent)
		{
			return new volition::TextDocumentView(parent);
		});
	auto* doc = h.makeTextTab(9);
	QCOMPARE(doc->openPath(path), volition::OpenResult::Loaded);
	doc->editor()->appendPlainText(QStringLiteral(" more"));
	QVERIFY(doc->isModified());

	m_driver.arm({QMessageBox::Cancel});
	h.queryClose(9);
	QVERIFY2(waitUntil(
				 [&]
				 {
					 return h.sink->closeResults(false) == 1;
				 }),
			 "no Deny response");
	m_driver.stop();

	// Tab kept: no removal, view alive, edits intact.
	QVERIFY(!h.sink->subWindowRemoved());
	QVERIFY(h.view != nullptr);
	QCOMPARE(doc->editor()->toPlainText(), QStringLiteral("base\n more"));
	QVERIFY(doc->isModified());
	QCOMPARE(readFileText(path), QStringLiteral("base"));
	QCOMPARE(m_driver.seen(), 1);
	QCOMPARE(m_driver.unexpected(), 0);
}

void CloseFlowCheckTest::discardClosesTabWithoutWriting()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString path = writeFile(dir, QStringLiteral("flow.txt"), QByteArrayLiteral("base"));
	Harness h(
		[](QWidget* parent)
		{
			return new volition::TextDocumentView(parent);
		});
	auto* doc = h.makeTextTab(9);
	QCOMPARE(doc->openPath(path), volition::OpenResult::Loaded);
	doc->editor()->appendPlainText(QStringLiteral(" more"));
	QVERIFY(doc->isModified());

	m_driver.arm({QMessageBox::Discard});
	h.queryClose(9);
	QVERIFY2(waitUntil(
				 [&]
				 {
					 return h.sink->closeResults(true) == 1;
				 }),
			 "no Allow response");
	QVERIFY2(waitUntil(
				 [&]
				 {
					 return h.sink->subWindowRemoved();
				 }),
			 "tab never closed");
	m_driver.stop();

	// Closed without writing: file untouched.
	QCOMPARE(readFileText(path), QStringLiteral("base"));
	QCOMPARE(m_driver.seen(), 1);
	QCOMPARE(m_driver.unexpected(), 0);
}

void CloseFlowCheckTest::saveClosesTabAndPersists()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString path = writeFile(dir, QStringLiteral("flow.txt"), QByteArrayLiteral("base"));
	Harness h(
		[](QWidget* parent)
		{
			return new volition::TextDocumentView(parent);
		});
	auto* doc = h.makeTextTab(9);
	QCOMPARE(doc->openPath(path), volition::OpenResult::Loaded);
	doc->editor()->appendPlainText(QStringLiteral(" more"));
	QVERIFY(doc->isModified());

	m_driver.arm({QMessageBox::Save});
	h.queryClose(9);
	QVERIFY2(waitUntil(
				 [&]
				 {
					 return h.sink->closeResults(true) == 1;
				 }),
			 "no Allow response");
	QVERIFY2(waitUntil(
				 [&]
				 {
					 return h.sink->subWindowRemoved();
				 }),
			 "tab never closed");
	m_driver.stop();

	// Persisted: a fresh view on the same path reads back the saved content.
	QCOMPARE(readFileText(path), QStringLiteral("base\n more"));
	volition::TextDocumentView reopened;
	QString error;
	QCOMPARE(reopened.openPath(path, &error), volition::OpenResult::Loaded);
	QCOMPARE(reopened.editor()->toPlainText(), QStringLiteral("base\n more"));
	QVERIFY(!reopened.isModified());
	QCOMPARE(m_driver.seen(), 1);
	QCOMPARE(m_driver.unexpected(), 0);
}

void CloseFlowCheckTest::unnamedSaveFailsAndKeepsTab()
{
	Harness h(
		[](QWidget* parent)
		{
			return new volition::TextDocumentView(parent);
		});
	auto* doc = h.makeTextTab(9);
	doc->editor()->setPlainText(QStringLiteral("unnamed content"));
	QVERIFY(doc->isModified());

	// Question -> Save, then the unnamed-document failure box -> OK.
	m_driver.arm({QMessageBox::Save, QMessageBox::Ok});
	h.queryClose(9);
	QVERIFY2(waitUntil(
				 [&]
				 {
					 return h.sink->closeResults(false) == 1;
				 }),
			 "no Deny response");
	m_driver.stop();

	// Tab kept, edits kept, nothing written anywhere (no path to write).
	QVERIFY(!h.sink->subWindowRemoved());
	QVERIFY(h.view != nullptr);
	QVERIFY(doc->isModified());
	QCOMPARE(m_driver.seen(), 2);
	QCOMPARE(m_driver.unexpected(), 0);
}

void CloseFlowCheckTest::readOnlySaveFailsAndKeepsTab()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString path = writeFile(dir, QStringLiteral("flow-ro.txt"), QByteArrayLiteral("base"));
	Harness h(
		[](QWidget* parent)
		{
			return new volition::TextDocumentView(parent);
		});
	auto* doc = h.makeTextTab(9);
	QCOMPARE(doc->openPath(path), volition::OpenResult::Loaded);
	doc->editor()->appendPlainText(QStringLiteral(" more"));
	QVERIFY(doc->isModified());

	QVERIFY(QFile::setPermissions(path, QFile::ReadOwner));
	// Question -> Save, then the save-failure box -> OK.
	m_driver.arm({QMessageBox::Save, QMessageBox::Ok});
	h.queryClose(9);
	QVERIFY2(waitUntil(
				 [&]
				 {
					 return h.sink->closeResults(false) == 1;
				 }),
			 "no Deny response");
	m_driver.stop();
	QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner));

	QVERIFY(!h.sink->subWindowRemoved());
	QVERIFY(h.view != nullptr);
	QVERIFY(doc->isModified());
	QCOMPARE(readFileText(path), QStringLiteral("base"));
	QCOMPARE(m_driver.seen(), 2);
	QCOMPARE(m_driver.unexpected(), 0);
}

void CloseFlowCheckTest::reentryProbeSingleDialog()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString path = writeFile(dir, QStringLiteral("flow-re.txt"), QByteArrayLiteral("base"));
	Harness h(
		[](QWidget* parent)
		{
			return new volition::TextDocumentView(parent);
		});
	auto* doc = h.makeTextTab(9);
	QVERIFY2(doc != nullptr, "tab setup failed");
	QCOMPARE(doc->openPath(path), volition::OpenResult::Loaded);
	doc->editor()->appendPlainText(QStringLiteral(" more"));
	QVERIFY(doc->isModified());

	// The driver holds each dialog open 400 ms before clicking Cancel, so the
	// second QueryClose (timer, 150 ms) is issued while a prompt may be up.
	// Whichever way the socket delivers it — during the prompt (the ClientApp
	// reentry guard answers Deny without stacking a second dialog) or after it
	// (a legitimate sequential re-ask) — there must never be two dialogs at
	// once, and both queries must end answered (Deny, tab kept).
	m_driver.arm({QMessageBox::Cancel, QMessageBox::Cancel}, 400);
	h.queryClose(9);
	QTimer::singleShot(150,
					   [&h]()
					   {
						   h.queryClose(9);
					   });
	QVERIFY2(waitUntil(
				 [&]
				 {
					 return h.sink->closeResults(false) == 2;
				 }),
			 qPrintable(QStringLiteral("both queries must be answered Deny (got %1 deny, %2 allow, seen %3, unexpected %4)")
							.arg(h.sink->closeResults(false))
							.arg(h.sink->closeResults(true))
							.arg(m_driver.seen())
							.arg(m_driver.unexpected())));
	m_driver.stop();

	QCOMPARE(m_driver.maxSimultaneous(), 1);
	QCOMPARE(m_driver.unexpected(), 0);
	QVERIFY(m_driver.seen() >= 1);
	QVERIFY(m_driver.seen() <= 2);
	QVERIFY(!h.sink->subWindowRemoved());
	QVERIFY(doc->isModified());
}

QTEST_MAIN(CloseFlowCheckTest)
#include "close_flow_check.moc"
