#include "ThemeManager.h"

#include <QColor>
#include <QPalette>
#include <QStyleFactory>
#include <QStyleHints>

namespace traverse {

bool ThemeManager::isDarkEffective(ThemeMode mode) {
    if (mode == ThemeMode::Dark) return true;
    if (mode == ThemeMode::Light) return false;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (QGuiApplication::styleHints()) {
        auto scheme = QGuiApplication::styleHints()->colorScheme();
        if (scheme == Qt::ColorScheme::Dark) return true;
        if (scheme == Qt::ColorScheme::Light) return false;
    }
#endif
    QPalette pal = QApplication::palette();
    return pal.color(QPalette::Window).lightness() < 128;
}

void ThemeManager::applyTheme(QApplication* app, ThemeMode mode) {
    if (!app) return;
    app->setStyle(QStyleFactory::create("Fusion"));
    const bool dark = isDarkEffective(mode);

    QPalette pal;
    if (dark) {
        pal.setColor(QPalette::Window, QColor(18, 22, 30));
        pal.setColor(QPalette::WindowText, QColor(235, 240, 248));
        pal.setColor(QPalette::Base, QColor(26, 32, 44));
        pal.setColor(QPalette::AlternateBase, QColor(32, 40, 54));
        pal.setColor(QPalette::ToolTipBase, QColor(36, 44, 58));
        pal.setColor(QPalette::ToolTipText, QColor(240, 244, 248));
        pal.setColor(QPalette::Text, QColor(235, 240, 248));
        pal.setColor(QPalette::Button, QColor(38, 46, 62));
        pal.setColor(QPalette::ButtonText, QColor(235, 240, 248));
        pal.setColor(QPalette::BrightText, Qt::red);
        pal.setColor(QPalette::Link, QColor(96, 165, 250));
        pal.setColor(QPalette::Highlight, QColor(37, 99, 235));
        pal.setColor(QPalette::HighlightedText, Qt::white);
        pal.setColor(QPalette::PlaceholderText, QColor(148, 163, 184));
        pal.setColor(QPalette::Disabled, QPalette::Text, QColor(120, 130, 145));
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(120, 130, 145));
    } else {
        pal.setColor(QPalette::Window, QColor(246, 248, 252));
        pal.setColor(QPalette::WindowText, QColor(15, 23, 42));
        pal.setColor(QPalette::Base, Qt::white);
        pal.setColor(QPalette::AlternateBase, QColor(241, 245, 249));
        pal.setColor(QPalette::ToolTipBase, Qt::white);
        pal.setColor(QPalette::ToolTipText, QColor(15, 23, 42));
        pal.setColor(QPalette::Text, QColor(15, 23, 42));
        pal.setColor(QPalette::Button, QColor(238, 242, 248));
        pal.setColor(QPalette::ButtonText, QColor(15, 23, 42));
        pal.setColor(QPalette::BrightText, Qt::red);
        pal.setColor(QPalette::Link, QColor(29, 78, 216));
        pal.setColor(QPalette::Highlight, QColor(29, 78, 216));
        pal.setColor(QPalette::HighlightedText, Qt::white);
        pal.setColor(QPalette::PlaceholderText, QColor(100, 116, 139));
        pal.setColor(QPalette::Disabled, QPalette::Text, QColor(148, 163, 184));
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(148, 163, 184));
    }
    app->setPalette(pal);

    const QString bgCard = dark ? "#1a202c" : "#ffffff";
    const QString borderCol = dark ? "#334155" : "#cbd5e1";
    const QString accent = dark ? "#3b82f6" : "#1d4ed8";
    const QString accentHover = dark ? "#2563eb" : "#1e40af";
    const QString headerBg = dark ? "#1e293b" : "#eff6ff";
    const QString textCol = dark ? "#e2e8f0" : "#0f172a";
    const QString mutedCol = dark ? "#94a3b8" : "#475569";

    QString qss = QString(R"(
        QMainWindow, QDialog { background-color: %1; color: %2; }
        QGroupBox {
            background-color: %3;
            border: 1px solid %4;
            border-radius: 8px;
            margin-top: 12px;
            padding: 12px 10px 10px 10px;
            font-weight: 600;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 12px;
            padding: 0 6px;
            color: %5;
        }
        QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QPlainTextEdit, QTextEdit {
            background-color: %3;
            color: %2;
            border: 1px solid %4;
            border-radius: 5px;
            padding: 4px 8px;
            min-height: 24px;
        }
        QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus {
            border: 1.5px solid %5;
        }
        QPushButton {
            border: 1px solid %4;
            border-radius: 6px;
            padding: 6px 12px;
            font-weight: 500;
            min-height: 24px;
        }
        QPushButton[primary="true"] {
            background-color: %5;
            color: white;
            border-color: %5;
        }
        QPushButton[primary="true"]:hover {
            background-color: %6;
        }
        QTableWidget, QTableView {
            background-color: %3;
            gridline-color: %4;
            border: 1px solid %4;
            border-radius: 6px;
            selection-background-color: %5;
            selection-color: white;
        }
        QHeaderView::section {
            background-color: %7;
            color: %2;
            padding: 5px 6px;
            border: 0px;
            border-right: 1px solid %4;
            border-bottom: 1px solid %4;
            font-weight: 600;
        }
        QTabWidget::pane {
            border: 1px solid %4;
            border-radius: 6px;
            top: -1px;
        }
        QTabBar::tab {
            padding: 8px 14px;
            margin-right: 2px;
            border: 1px solid %4;
            border-bottom: none;
            border-top-left-radius: 6px;
            border-top-right-radius: 6px;
            color: %8;
        }
        QTabBar::tab:selected {
            background-color: %3;
            color: %5;
            font-weight: 700;
        }
    )")
    .arg(dark ? "#12161e" : "#f6f8fc", textCol, bgCard, borderCol, accent, accentHover, headerBg, mutedCol);

    app->setStyleSheet(qss);
}

} // namespace traverse
