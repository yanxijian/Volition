#ifndef __VOLITION_HOST_THEME_SERVICE_H__
#define __VOLITION_HOST_THEME_SERVICE_H__

#include "qtheme/engine.hpp"
#include "qtheme/types.hpp"
#include "theme_origin.hpp"
#include "theme_scheme.hpp"

#include <QObject>

#include <functional>
#include <memory>

class QApplication;

namespace volition::host
{
	[[nodiscard]] inline qtheme::ColorScheme toColorScheme(mps::theme::Scheme scheme)
	{
		switch (scheme)
		{
		case mps::theme::Scheme::Dark:
			return qtheme::ColorScheme::Dark;
		case mps::theme::Scheme::HighContrast:
			return qtheme::ColorScheme::HighContrast;
		case mps::theme::Scheme::System:
			return qtheme::ColorScheme::System;
		case mps::theme::Scheme::Light:
		default:
			return qtheme::ColorScheme::Light;
		}
	}

	[[nodiscard]] inline mps::theme::Scheme toThemeScheme(qtheme::ColorScheme scheme)
	{
		switch (scheme)
		{
		case qtheme::ColorScheme::Dark:
			return mps::theme::Scheme::Dark;
		case qtheme::ColorScheme::HighContrast:
			return mps::theme::Scheme::HighContrast;
		case qtheme::ColorScheme::System:
			return mps::theme::Scheme::System;
		case qtheme::ColorScheme::Light:
		default:
			return mps::theme::Scheme::Light;
		}
	}

	class ThemeService final : public QObject
	{
		Q_OBJECT
	public:
		explicit ThemeService(QObject* parent = nullptr);

		void start(QApplication* app);
		[[nodiscard]] qtheme::Engine* engine() const
		{
			return m_engine.get();
		}
		[[nodiscard]] mps::theme::Scheme scheme() const;
		void applyScheme(mps::theme::Scheme scheme);
		[[nodiscard]] mps::theme::Scheme loadPersistedOrDefault() const;
		void persist(mps::theme::Scheme scheme) const;

		/// Follow-system (Phase B3). The Host Engine stays in ColorScheme::System;
		/// the resolved light/dark/hc (from currentPack) is pushed to Clients via the
		/// broadcaster with ThemeOrigin::SystemResolved. Persisted value is "system".
		void setResolvedBroadcaster(std::function<void(mps::theme::Scheme)> broadcaster);
		void enableFollowSystem();
		[[nodiscard]] bool followSystem() const;

	private:
		void broadcastResolved();

		std::unique_ptr<qtheme::Engine> m_engine;
		std::function<void(mps::theme::Scheme)> m_broadcaster;
	};
} // namespace volition::host

#endif // __VOLITION_HOST_THEME_SERVICE_H__
