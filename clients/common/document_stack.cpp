#include "document_stack.hpp"

#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace volition
{
	namespace
	{
		DocumentView* makePlaceholderDocument(QWidget* parent)
		{
			auto* view = new DocumentView(parent);
			auto* lay = new QVBoxLayout(view);
			auto* label = new QLabel(QStringLiteral("Document"), view);
			label->setAlignment(Qt::AlignCenter);
			lay->addWidget(label);
			return view;
		}
	} // namespace

	DocumentStack::DocumentStack(QWidget* parent)
		: QTabWidget(parent)
		, m_factory(makePlaceholderDocument)
	{
		setDocumentMode(true);

		if (multiDocumentUiEnabled())
		{
			setTabsClosable(true);
			setMovable(true);

			auto* addBtn = new QToolButton(this);
			addBtn->setText(QStringLiteral("+"));
			addBtn->setAutoRaise(true);
			setCornerWidget(addBtn, Qt::TopRightCorner);
			connect(addBtn, &QToolButton::clicked, this,
					[this]()
					{
						addNewDocument();
					});
			connect(this, &QTabWidget::tabCloseRequested, this,
					[this](int index)
					{
						if (index < 0 || index >= count())
						{
							return;
						}
						QWidget* w = widget(index);
						removeTab(index);
						delete w;
						emit documentCountChanged(count());
					});
		}
		else if (QTabBar* bar = tabBar())
		{
			bar->hide();
			setTabsClosable(false);
			setMovable(false);
		}
	}

	void DocumentStack::setDocumentFactory(DocumentFactory factory)
	{
		if (factory)
		{
			m_factory = std::move(factory);
		}
	}

	void DocumentStack::setNameFilters(QString filters)
	{
		if (!filters.isEmpty())
		{
			m_nameFilters = std::move(filters);
		}
	}

	DocumentView* DocumentStack::addNewDocument(const QString& title)
	{
		if (!m_factory)
		{
			return nullptr;
		}
		if (!multiDocumentUiEnabled() && count() > 0)
		{
			auto* existing = dynamic_cast<DocumentView*>(currentWidget());
			if (existing && !title.isEmpty())
			{
				existing->setDocumentTitle(title);
				const int index = indexOf(existing);
				if (index >= 0)
				{
					setTabText(index, title);
				}
				emit currentDocumentTitleChanged(title);
			}
			return existing;
		}
		DocumentView* view = m_factory(this);
		if (!view)
		{
			return nullptr;
		}
		QString tabTitle = title;
		if (tabTitle.isEmpty())
		{
			tabTitle = QStringLiteral("Document%1").arg(m_nextDocIndex++);
		}
		view->setDocumentTitle(tabTitle);
		const int index = addTab(view, tabTitle);
		setCurrentIndex(index);
		emit documentCountChanged(count());
		return view;
	}

	OpenResult DocumentStack::openDocument(const QString& path, QString* error)
	{
		if (path.isEmpty() || !m_factory)
		{
			if (error)
			{
				*error = QStringLiteral("io: empty path or no document factory");
			}
			return OpenResult::Failed;
		}
		DocumentView* target = dynamic_cast<DocumentView*>(currentWidget());
		if (!target)
		{
			// Neutral placeholder title (Document%1), never the filename: a failed
			// or still-loading open must not publish the filename on the Host tab.
			target = addNewDocument();
		}
		else if (multiDocumentUiEnabled() && !target->isBlank())
		{
			target = addNewDocument();
		}
		if (!target)
		{
			if (error)
			{
				*error = QStringLiteral("io: no document view");
			}
			return OpenResult::Failed;
		}
		QString loadError;
		const OpenResult result = target->openPath(path, &loadError);
		const int index = indexOf(target);
		if (result == OpenResult::Failed)
		{
			// Keep the prior/neutral tab text; do not publish the filename. The
			// Host-bound open surfaces the failure; no Client-side dialog here.
			if (error)
			{
				*error = loadError;
			}
			return OpenResult::Failed;
		}
		if (result == OpenResult::Loaded)
		{
			const QString name = QFileInfo(path).fileName();
			target->setDocumentTitle(name);
			if (index >= 0)
			{
				setTabText(index, name);
				setCurrentIndex(index);
			}
			emit currentDocumentTitleChanged(name);
			return OpenResult::Loaded;
		}
		// Pending: tab keeps its prior text; publish the filename only on success.
		QPointer<DocumentView> guard(target);
		connect(
			target, &DocumentView::loadFinished, this,
			[this, guard, path](bool ok, const QString& err)
			{
				if (guard && ok)
				{
					const QString name = QFileInfo(path).fileName();
					guard->setDocumentTitle(name);
					const int idx = indexOf(guard);
					if (idx >= 0)
					{
						setTabText(idx, name);
						setCurrentIndex(idx);
					}
					emit currentDocumentTitleChanged(name);
				}
				emit documentLoadFinished(ok, err);
			},
			Qt::SingleShotConnection);
		return OpenResult::Pending;
	}

	void DocumentStack::openDocumentWithDialog()
	{
		const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open Document"), QString(), m_nameFilters);
		if (!path.isEmpty())
		{
			// Client-local open: surface a Failed result here exactly once. The
			// Host-driven open path warns from DocumentOpenService instead.
			QString error;
			if (openDocument(path, &error) == OpenResult::Failed)
			{
				QMessageBox::warning(this, QStringLiteral("Volition"), QStringLiteral("Failed to open:\n%1\n\n%2").arg(path, error));
			}
		}
	}

	SaveResult DocumentStack::saveCurrentDocument()
	{
		auto* view = dynamic_cast<DocumentView*>(currentWidget());
		if (!view)
		{
			// No current document: nothing to write, nothing to warn about.
			return SaveResult::NoPath;
		}
		const SaveResult result = view->save();
		switch (result)
		{
		case SaveResult::NoPath:
			QMessageBox::warning(this, QStringLiteral("Volition"), QStringLiteral("Cannot save an unnamed document."));
			break;
		case SaveResult::IoError:
			// Existing save-failure wording (Phase 1b kept it deliberately).
			QMessageBox::warning(this, QStringLiteral("Volition"), QStringLiteral("Failed to save document."));
			break;
		case SaveResult::Ok:
			break;
		}
		return result;
	}

	void DocumentStack::showFindBar()
	{
		if (auto* view = dynamic_cast<DocumentView*>(currentWidget()))
		{
			view->showFindBar();
		}
	}

	void DocumentStack::activateCurrentDocument()
	{
		if (auto* view = dynamic_cast<DocumentView*>(currentWidget()))
		{
			view->activate();
		}
	}
} // namespace volition
