#ifndef __VOLITION_CLIENT_RUN_HELPER_H__
#define __VOLITION_CLIENT_RUN_HELPER_H__

#include "client_app.hpp"
#include "document_stack.hpp"
#include "qfluentribbon/qte_theme_source.hpp"
#include "qfluentribbon/theme_bridge.hpp"
#include "qtheme/api.hpp"
#include "qtheme/engine.hpp"
#include "qtheme/types.hpp"
#include "theme_scheme_map.hpp"
#include "workspace_content_view.hpp"

#include <QApplication>
#include <QColor>
#include <QCommandLineParser>

#include <memory>

namespace volition
{
	/// Shared ClientApp bootstrap for thin-exe-loaded DLLs.
	inline int runClientPlugin(int argc, char** argv, const QString& appName, DocumentStack::DocumentFactory documentFactory,
							   const QString& nameFilters = QString())
	{
		QApplication app(argc, argv);
		QCommandLineParser parser;
		parser.addHelpOption();
		QCommandLineOption fromHost(QStringLiteral("from-host"));
		QCommandLineOption endpoint(QStringLiteral("endpoint"), QString(), QStringLiteral("name"));
		QCommandLineOption token(QStringLiteral("pipe-token"), QString(), QStringLiteral("token"));
		QCommandLineOption protocol(QStringLiteral("protocol"), QString(), QStringLiteral("n"), QStringLiteral("1"));
		QCommandLineOption noHeartbeat(QStringLiteral("no-heartbeat"), QStringLiteral("Disable Client Heartbeat"));
		parser.addOption(fromHost);
		parser.addOption(endpoint);
		parser.addOption(token);
		parser.addOption(protocol);
		parser.addOption(noHeartbeat);
		parser.process(app);

		if (!parser.isSet(fromHost) || !parser.isSet(endpoint))
		{
			qWarning("%s must be started by the Host (--from-host --endpoint=...)", qPrintable(appName));
			return 2;
		}

		qtheme::Engine engine;
		engine.apply(&app);
		qtheme::api::bind(&engine);
		qtheme::Engine::setDefault(&engine);
		// QTE is the single source of truth: the adapter snapshots it into the
		// bridge. No hand-copied palette; the core ribbon library never links QTE.
		qfluentribbon::QteThemeSource themeSource(&engine);
		qfluentribbon::ThemeBridge bridge;
		bridge.bind(&themeSource);

		// The Open-path handler must call ClientApp::requestHost, but the ClientApp
		// is constructed with (and therefore after) the factory. Resolve through a
		// pointer set after construction; the handler only runs once a view is
		// interactive, which is strictly after that assignment.
		mps::client::ClientApp* clientPtr = nullptr;
		mps::client::ContentViewFactory factory =
			[&engine, &bridge, documentFactory, nameFilters, &clientPtr](qint64 tabId, const QString& title)
		{
			auto view = std::make_unique<WorkspaceContentView>(tabId, title, &engine, &bridge, documentFactory);
			if (!nameFilters.isEmpty())
			{
				if (auto* win = dynamic_cast<WorkspaceWindow*>(view->widget()))
				{
					win->setDocumentNameFilters(nameFilters);
				}
			}
			// Host-driven Open: hand the path to the Host; the Host opens it on a
			// new tab (same kind may reuse the session), leaving this document alone.
			view->setOpenPathHandler(
				[clientPtr, tabId](const QString& path) -> bool
				{
					return clientPtr && clientPtr->requestHost(QStringLiteral("volition.request_open"), path.toUtf8(), tabId);
				});
			return view;
		};

		mps::client::ClientApp client(parser.value(endpoint), parser.value(token), std::move(factory), !parser.isSet(noHeartbeat));
		clientPtr = &client;
		client.setAppName(appName);
		client.setRequestNewContentViewMethod(QStringLiteral("volition.request_new_window"));
		client.setAppearanceHandler(
			[&engine](mps::theme::Scheme scheme)
			{
				// Full four-value mapping; the bound adapter refreshes ribbon tokens.
				// Phase 2a: setColorScheme returns Error — surface, never swallow.
				const qtheme::Error err = engine.setColorScheme(toQthemeColorScheme(scheme), /*force=*/true);
				if (err != qtheme::Error::None)
				{
					qWarning("appearance: scheme switch failed with error %d", static_cast<int>(err));
				}
			});
		client.setInvokeHandler(
			[&client](mps::client::ContentView* view, const QString& method, const QByteArray& params, QByteArray* payload,
					  QString* error) -> bool
			{
				if (method == QLatin1String("volition.show_find"))
				{
					if (auto* workspace = dynamic_cast<WorkspaceContentView*>(view))
					{
						workspace->showFindBar();
						return true;
					}
					return false;
				}
				if (method != QLatin1String("volition.open_document"))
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
					return true;
				}
				auto* workspace = dynamic_cast<WorkspaceContentView*>(view);
				if (!workspace)
				{
					if (error)
					{
						*error = QStringLiteral("no content view");
					}
					return true;
				}
				// Wire deferred completion before opening: a Pending load completes the
				// Invoke later; destroying the view while Pending fails it as closed.
				const QString correlationId = client.currentInvokeCorrelationId();
				workspace->setPendingOpenCallback(
					[&client, correlationId](bool ok, const QString& loadError)
					{
						client.completeDeferredInvoke(correlationId, ok, ok ? QByteArrayLiteral("ok") : QByteArray{},
													  ok ? QString() : loadError);
					});
				QString loadError;
				const OpenResult result = workspace->openDocumentWithResult(path, &loadError);
				if (result == OpenResult::Failed)
				{
					if (error)
					{
						*error = loadError;
					}
					return true;
				}
				if (result == OpenResult::Loaded)
				{
					if (payload)
					{
						*payload = QByteArrayLiteral("ok");
					}
					return true;
				}
				// Pending: suppress the immediate InvokeResult; completeDeferredInvoke
				// sends it when the load finishes (or the view is closed).
				client.deferCurrentInvoke();
				return true;
			});
		int connectionExitCode = 0;
		QObject::connect(&client, &mps::client::ClientApp::connectionReady, &app,
						 [&]()
						 {
							 connectionExitCode = 0;
						 });
		QObject::connect(&client, &mps::client::ClientApp::connectionFailed, &app,
						 [&](const QString&)
						 {
							 connectionExitCode = 3;
							 app.quit();
						 });
		client.connectToHost();
		app.exec();
		return connectionExitCode;
	}
} // namespace volition

#endif // __VOLITION_CLIENT_RUN_HELPER_H__