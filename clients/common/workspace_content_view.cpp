#include "workspace_content_view.hpp"

#include "qfluentribbon/ribbon_bar.hpp"
#include "qfluentribbon/theme_bridge.hpp"
#include "qtheme/engine.hpp"
#include "qtheme/types.hpp"
#include "theme_scheme_map.hpp"

namespace volition
{
	WorkspaceContentView::WorkspaceContentView(qint64 tabId, const QString& title, qtheme::Engine* engine,
											   qfluentribbon::ThemeBridge* bridge, DocumentStack::DocumentFactory documentFactory)
		: m_engine(engine)
		, m_bridge(bridge)
		, m_window(std::make_unique<WorkspaceWindow>(tabId, title, bridge, std::move(documentFactory)))
	{
		QObject::connect(m_window.get(), &WorkspaceWindow::requestNewContentView, m_window.get(),
						 [this]()
						 {
							 if (onRequestNewContentView)
							 {
								 onRequestNewContentView();
							 }
						 });
		QObject::connect(m_window.get(), &WorkspaceWindow::requestThemeScheme, m_window.get(),
						 [this](mps::theme::Scheme scheme)
						 {
							 if (onRequestTheme)
							 {
								 onRequestTheme(scheme);
							 }
						 });
		QObject::connect(m_window.get(), &WorkspaceWindow::documentTitleChanged, m_window.get(),
						 [this](const QString& title)
						 {
							 if (onRequestTabTitle && !title.isEmpty())
							 {
								 onRequestTabTitle(title);
							 }
						 });
	}

	WorkspaceContentView::~WorkspaceContentView()
	{
		// A Pending open whose view is destroyed (tab closed) must fail the deferred
		// Invoke immediately, before the view is gone — not via the 30 s backstop.
		if (m_openPending && m_pendingOpenCallback)
		{
			m_openPending = false;
			auto callback = std::move(m_pendingOpenCallback);
			m_pendingOpenCallback = nullptr;
			callback(false, QStringLiteral("closed: tab closed"));
		}
	}

	QWidget* WorkspaceContentView::widget()
	{
		return m_window.get();
	}

	qint64 WorkspaceContentView::tabId() const
	{
		return m_window ? m_window->tabId() : 0;
	}

	void WorkspaceContentView::realizeChrome()
	{
		if (m_window)
		{
			m_window->realizeChrome();
			if (DocumentStack* stack = m_window->documentStack())
			{
				// Complete the deferred Invoke when a Pending load finishes. The
				// receiver context is m_window so the connection dies with the view.
				QObject::connect(stack, &DocumentStack::documentLoadFinished, m_window.get(),
								 [this](bool ok, const QString& error)
								 {
									 if (!m_openPending)
									 {
										 return;
									 }
									 m_openPending = false;
									 auto callback = std::move(m_pendingOpenCallback);
									 m_pendingOpenCallback = nullptr;
									 if (callback)
									 {
										 callback(ok, error);
									 }
								 });
			}
			if (m_window->ribbonBar())
			{
				m_window->ribbonBar()->polishFromStore();
			}
		}
	}

	void WorkspaceContentView::syncAfterEmbed()
	{
		if (m_window)
		{
			m_window->syncAfterEmbed();
		}
	}

	void WorkspaceContentView::activate()
	{
		if (!m_window)
		{
			return;
		}
		m_window->activateWindow();
		if (DocumentStack* stack = m_window->documentStack())
		{
			stack->activateCurrentDocument();
		}
	}

	void WorkspaceContentView::applyTheme(mps::theme::Scheme scheme)
	{
		if (!m_engine)
		{
			return;
		}
		// Full four-value mapping (identical to the appearance handler). The bound
		// QteRibbonThemeSource refreshes ribbon tokens from the engine's appearance
		// signals; this view no longer hand-picks the 7 palette colors.
		// Phase 2a: setColorScheme returns Error — surface, never swallow.
		const qtheme::Error err = m_engine->setColorScheme(toQthemeColorScheme(scheme), /*force=*/true);
		if (err != qtheme::Error::None)
		{
			qWarning("WorkspaceContentView: scheme switch failed with error %d", static_cast<int>(err));
		}
		if (m_window && m_window->ribbonBar())
		{
			m_window->ribbonBar()->polishFromStore();
		}
	}

	mps::client::CloseDecision WorkspaceContentView::queryClose()
	{
		// A missing window can't have unsaved content: default Allow semantics.
		return m_window ? m_window->queryCloseDocument() : mps::client::CloseDecision::Allow;
	}

	bool WorkspaceContentView::openDocument(const QString& path)
	{
		// Non-Invoke convenience override: started (Loaded/Pending) counts as true.
		// The Invoke handler must use openDocumentWithResult instead.
		return openDocumentWithResult(path) != OpenResult::Failed;
	}

	OpenResult WorkspaceContentView::openDocumentWithResult(const QString& path, QString* error)
	{
		if (!m_window || !m_window->documentStack())
		{
			if (error)
			{
				*error = QStringLiteral("io: no document stack");
			}
			return OpenResult::Failed;
		}
		const OpenResult result = m_window->documentStack()->openDocument(path, error);
		m_openPending = result == OpenResult::Pending;
		if (!m_openPending)
		{
			m_pendingOpenCallback = nullptr;
		}
		return result;
	}

	void WorkspaceContentView::setPendingOpenCallback(std::function<void(bool, const QString&)> callback)
	{
		m_pendingOpenCallback = std::move(callback);
	}

	void WorkspaceContentView::showFindBar()
	{
		if (m_window && m_window->documentStack())
		{
			m_window->documentStack()->showFindBar();
		}
	}
} // namespace volition
