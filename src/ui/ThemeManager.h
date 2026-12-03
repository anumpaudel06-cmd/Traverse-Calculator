#ifndef THEME_MANAGER_H
#define THEME_MANAGER_H

#include "../io/JsonStorage.h"
#include <QApplication>

namespace traverse {

class ThemeManager {
public:
    static bool isDarkEffective(ThemeMode mode);
    static void applyTheme(QApplication* app, ThemeMode mode);
};

} // namespace traverse

#endif // THEME_MANAGER_H
