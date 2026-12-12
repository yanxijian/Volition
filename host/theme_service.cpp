#include "theme_service.hpp"

#include "app_settings.hpp"
#include "qtheme/api.hpp"

#include <QApplication>

namespace volition::host
{
	namespace
	{
		constexpr auto kSchemeKey = "appearance/colorScheme";
	} // namespace

	ThemeService::ThemeService(QObject* parent)
		: QObject(parent)
	{
	}

	void ThemeService::start(QApplication* app)
	{
		if (!app || m_engine)
		{
			return;
		}
		m_engine = std::make_unique<qtheme::Engine>();
		m_engine->apply(app);
		qtheme::api::bind(m_engine.get());
		qtheme::Engine::setDefault(m_engine.get());
		applyScheme(loadPersistedOrDefault());
		// In System mode the OS high-contrast toggle only swaps currentPack() and
		// emits packChanged (colorScheme() stays System). Listen to both signals and
		// broadcast the resolved value; never re-apply or persist it on the Host.
		connect(m_engine.get(), &qtheme::Engine::packChanged, this,
				[this](const QString&, const QString&)
				{
					broadcastResolved();
				});
		connect(m_engine.get(), &qtheme::Engine::colorSchemeChanged, this,
				[this]()
				{
					broadcastResolved();
				});
	}

	void ThemeService::setResolvedBroadcaster(std::function<void(mps::theme::Scheme)> broadcaster)
	{
		m_broadcaster = std::move(broadcaster);
		// Entering with a persisted "system" must push the resolved value once even
		// if the pack did not just change.
		broadcastResolved();
	}

	bool ThemeService::followSystem() const
	{
		return m_engine && m_engine->colorScheme() == qtheme::ColorScheme::System;
	}

	void ThemeService::enableFollowSystem()
	{
		if (!m_engine)
		{
			return;
		}
		persist(mps::theme::Scheme::System);
		// Phase 2a: setColorScheme returns Error — surface, never swallow.
		const qtheme::Error err = m_engine->setColorScheme(qtheme::ColorScheme::System, /*force=*/true);
		if (err != qtheme::Error::None)
		{
			qWarning("ThemeService: System switch failed with error %d", static_cast<int>(err));
		}
		broadcastResolved();
	}

	void ThemeService::broadcastResolved()
	{
		if (!m_broadcaster || !m_engine || m_engine->colorScheme() != qtheme::ColorScheme::System)
		{
			return;
		}
		// Resolve from currentPack(), not the enum (which stays System). Unknown pack
		// ids are neither broadcast nor downgraded to Light.
		const QString pack = m_engine->currentPack();
		mps::theme::Scheme resolved;
		if (pack == QLatin1String(qtheme::kPackFluentHc))
		{
			resolved = mps::theme::Scheme::HighContrast;
		}
		else if (pack == QLatin1String(qtheme::kPackFluentDark))
		{
			resolved = mps::theme::Scheme::Dark;
		}
		else if (pack == QLatin1String(qtheme::kPackFluentLight))
		{
			resolved = mps::theme::Scheme::Light;
		}
		else
		{
			return;
		}
		m_broadcaster(resolved);
	}

	mps::theme::Scheme ThemeService::scheme() const
	{
		return m_engine ? toThemeScheme(m_engine->colorScheme()) : mps::theme::Scheme::Light;
	}

	void ThemeService::applyScheme(mps::theme::Scheme scheme)
	{
		if (!m_engine)
		{
			return;
		}
		// Phase 2a: setColorScheme returns Error — surface, never swallow.
		const qtheme::Error err = m_engine->setColorScheme(toColorScheme(scheme), /*force=*/true);
		if (err != qtheme::Error::None)
		{
			qWarning("ThemeService: scheme switch failed with error %d", static_cast<int>(err));
		}
	}

	mps::theme::Scheme ThemeService::loadPersistedOrDefault() const
	{
		QSettings settings = makeAppSettings();
		const QByteArray raw = settings.value(QString::fromUtf8(kSchemeKey), QStringLiteral("light")).toString().toUtf8();
		mps::theme::Scheme wire = mps::theme::Scheme::Light;
		if (!mps::theme::fromParams(raw, &wire))
		{
			wire = mps::theme::Scheme::Light;
		}
		return wire;
	}

	void ThemeService::persist(mps::theme::Scheme scheme) const
	{
		QSettings settings = makeAppSettings();
		settings.setValue(QString::fromUtf8(kSchemeKey), QString::fromUtf8(mps::theme::toParams(scheme)));
	}
} // namespace volition::host
