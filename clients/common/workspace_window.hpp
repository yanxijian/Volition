#ifndef __VOLITION_CLIENT_WORKSPACE_WINDOW_H__
#define __VOLITION_CLIENT_WORKSPACE_WINDOW_H__

#include "content_view.hpp"
#include "document_stack.hpp"
#include "qfluentribbon/ribbon_window.hpp"
#include "theme_scheme.hpp"
#include "workspace_layout.hpp"

#include <QString>

#include <functional>

class QCloseEvent;

namespace qfluentribbon
{
	class ThemeBridge;
}

namespace volition
{
	/// Embedded root window: QFR Ribbon + three-pane workspace.
	class WorkspaceWindow final : public qfluentribbon::RibbonWindow
	{
		Q_OBJECT
	public:
		WorkspaceWindow(qint64 tabId, QString title, qfluentribbon::ThemeBridge* bridge, DocumentStack::DocumentFactory documentFactory,
						QWidget* parent = nullptr);

		void setDocumentNameFilters(QString filters);

		/// Handler for the Open action when a Host is driving the Client. Returns
		/// false when the request could not be sent (the caller then surfaces
		/// "Host unavailable"). When unset, Open falls back to a local open with
		/// an unsaved-changes guard.
		using OpenPathHandler = std::function<bool(const QString& path)>;
		void setOpenPathHandler(OpenPathHandler handler)
		{
			m_openPathHandler = std::move(handler);
		}
		/// Route a chosen path: hand it to the Host handler when set, otherwise
		/// open locally (guarding the current document's unsaved changes).
		void requestOpenPath(const QString& path);

		[[nodiscard]] qint64 tabId() const
		{
			return m_tabId;
		}
		[[nodiscard]] WorkspaceLayout* workspaceLayout() const
		{
			return m_layout;
		}
		[[nodiscard]] DocumentStack* documentStack() const
		{
			return m_layout ? m_layout->documentStack() : nullptr;
		}

		void realizeChrome();
		void syncAfterEmbed();

		/// Phase 1b: the one close decision point shared by every close path
		/// (Host QueryCloseSubWindow via WorkspaceContentView::queryClose, and
		/// this window's own closeEvent / future client close button). May
		/// prompt and save: save success + user confirmation -> Allow; user
		/// cancel or save failure (incl. unnamed NoPath) -> Deny.
		[[nodiscard]] mps::client::CloseDecision queryCloseDocument();

	signals:
		void requestNewContentView();
		void requestThemeScheme(mps::theme::Scheme scheme);
		/// Host tab label for the current document (typically the filename).
		void documentTitleChanged(const QString& title);

	protected:
		bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
		void closeEvent(QCloseEvent* event) override;

	private:
		void buildRibbon(qfluentribbon::ThemeBridge* bridge);

		qint64 m_tabId = 0;
		bool m_embedSyncPending = false;
		bool m_embedSynced = false;
		bool m_chromeReady = false;
		qfluentribbon::ThemeBridge* m_pendingBridge = nullptr;
		DocumentStack::DocumentFactory m_documentFactory;
		QString m_nameFilters;
		OpenPathHandler m_openPathHandler;
		WorkspaceLayout* m_layout = nullptr;
	};
} // namespace volition

#endif // __VOLITION_CLIENT_WORKSPACE_WINDOW_H__
