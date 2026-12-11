#include "workspace_content_view.hpp"

#include "qfluentribbon/ribbon_bar.hpp"
#include "qfluentribbon/ribbon_tokens.hpp"
#include "qfluentribbon/theme_bridge.hpp"
#include "qtheme/api.hpp"
#include "qtheme/engine.hpp"
#include "qtheme/store.hpp"
#include "qtheme/types.hpp"

#include <QColor>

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

	void WorkspaceContentView::syncRibbonTokens()
	{
		if (!m_engine || !m_bridge)
		{
			return;
		}
		qfluentribbon::tokens::setDpiScale(qtheme::api::dpiScale());

		auto pick = [this](const QString& role, const QColor& fallback) -> QColor
		{
			if (qtheme::ThemeStore* store = m_engine->store())
			{
				const qtheme::ColorValue cv = store->color(QStringLiteral("palette"), role, fallback);
				return cv.ok ? cv.value : fallback;
			}
			return fallback;
		};

		m_bridge->ensureRibbonTokens(pick(QStringLiteral("window"), QColor(QStringLiteral("#F3F3F3"))),
									 pick(QStringLiteral("surface"), QColor(QStringLiteral("#FFFFFF"))),
									 pick(QStringLiteral("stroke"), QColor(QStringLiteral("#D1D1D1"))),
									 pick(QStringLiteral("text"), QColor(QStringLiteral("#1A1A1A"))),
									 pick(QStringLiteral("accent"), QColor(QStringLiteral("#0078D4"))),
									 pick(QStringLiteral("text.tertiary"), QColor(QStringLiteral("#8D8D8D"))),
									 pick(QStringLiteral("accent.text"), QColor(Qt::white)));
	}

	void WorkspaceContentView::applyTheme(mps::theme::Scheme scheme)
	{
		if (!m_engine)
		{
			return;
		}
		qtheme::ColorScheme cs = qtheme::ColorScheme::Light;
		if (scheme == mps::theme::Scheme::Dark)
		{
			cs = qtheme::ColorScheme::Dark;
		}
		(void)m_engine->setColorScheme(cs, /*force=*/true);
		syncRibbonTokens();
		if (m_window && m_window->ribbonBar())
		{
			m_window->ribbonBar()->polishFromStore();
		}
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
