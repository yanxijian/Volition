#ifndef __VOLITION_CLIENT_WORKSPACE_CONTENT_VIEW_H__
#define __VOLITION_CLIENT_WORKSPACE_CONTENT_VIEW_H__

#include "content_view.hpp"
#include "document_stack.hpp"
#include "workspace_window.hpp"

#include <functional>
#include <memory>

namespace qfluentribbon
{
	class ThemeBridge;
}

namespace qtheme
{
	class Engine;
}

namespace volition
{
	/// Shared ContentView adapter around WorkspaceWindow.
	class WorkspaceContentView : public mps::client::ContentView
	{
	public:
		WorkspaceContentView(qint64 tabId, const QString& title, qtheme::Engine* engine, qfluentribbon::ThemeBridge* bridge,
							 DocumentStack::DocumentFactory documentFactory);
		~WorkspaceContentView() override;

		[[nodiscard]] QWidget* widget() override;
		[[nodiscard]] qint64 tabId() const override;
		void realizeChrome() override;
		void syncAfterEmbed() override;
		void activate() override;
		void applyTheme(mps::theme::Scheme scheme) override;
		/// Phase 1b: Host QueryCloseSubWindow gate. Forwards to the single
		/// decision point WorkspaceWindow::queryCloseDocument() (prompting and
		/// saving happen inside the product; MPS never interprets why).
		[[nodiscard]] mps::client::CloseDecision queryClose() override;
		/// Tri-state open for the Invoke handler (Phase A). Failed writes a stable
		/// error prefix; Pending defers completion via the pending-open callback.
		OpenResult openDocumentWithResult(const QString& path, QString* error = nullptr);
		/// Set by the Invoke handler before a Pending open. Called with (ok, error)
		/// on loadFinished, or (false, "closed: tab closed") if the view is destroyed
		/// while still Pending. Cleared for synchronous Loaded / Failed.
		void setPendingOpenCallback(std::function<void(bool, const QString&)> callback);
		void showFindBar();
		/// Open-path handler for the Host-driven Open action. Forwards to the
		/// window; see WorkspaceWindow::setOpenPathHandler for the contract.
		void setOpenPathHandler(std::function<bool(const QString&)> handler);

	protected:
		qtheme::Engine* m_engine = nullptr;
		qfluentribbon::ThemeBridge* m_bridge = nullptr;
		std::unique_ptr<WorkspaceWindow> m_window;
		std::function<void(bool, const QString&)> m_pendingOpenCallback;
		bool m_openPending = false;
	};
} // namespace volition

#endif // __VOLITION_CLIENT_WORKSPACE_CONTENT_VIEW_H__
