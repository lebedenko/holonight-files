#include "icon_fallbacks.h"

#include <QIcon>

bool IconFallbacks::hasThemeIcon(const QString& name) const { return QIcon::hasThemeIcon(name); }

bool IconFallbacks::isUnresolved(const QString& chain) const { return unresolved_.contains(chain); }

void IconFallbacks::markUnresolved(const QString& chain) { unresolved_.insert(chain); }
