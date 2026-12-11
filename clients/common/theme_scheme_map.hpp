#ifndef __VOLITION_CLIENT_THEME_SCHEME_MAP_H__
#define __VOLITION_CLIENT_THEME_SCHEME_MAP_H__

#include "qtheme/types.hpp"
#include "theme_scheme.hpp"

namespace volition
{
	/// Full four-value mapping shared by the appearance handler and every view's
	/// applyTheme (the two Engine writes must map identically). Never collapses
	/// HighContrast / System into Light.
	[[nodiscard]] inline qtheme::ColorScheme toQthemeColorScheme(mps::theme::Scheme scheme)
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
} // namespace volition

#endif // __VOLITION_CLIENT_THEME_SCHEME_MAP_H__
