#pragma once

#include <QColor>
#include <QImage>
#include <QString>

// Extrait une teinte sombre contrastée depuis une pochette pour les dégradés Spotify mobile.
QColor extractCoverAccentColor(const QImage &img, const QColor &fallback = QColor(QStringLiteral("#28303A")));
QColor extractCoverAccentColorFromFile(const QString &filePath, const QColor &fallback = QColor(QStringLiteral("#28303A")));
void clearCoverColorCache();
