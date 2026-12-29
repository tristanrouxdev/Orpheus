#pragma once

#include <QPair>
#include <QString>
#include <QStringList>

namespace AudioPresets {

// Normalise l'identifiant d'un préréglage d'égaliseur ("flat" si inconnu).
QString normalizeEqPreset(const QString &preset);

// Liste ordonnée des préréglages {id, libellé français}.
QList<QPair<QString, QString>> eqPresets();

// Construit la chaîne de filtres FFmpeg/libavfilter pour libmpv (`af`).
// Chaîne vide si aucun traitement n'est actif.
QString buildMpvFilterChain(const QString &eqPreset, bool normalize);

}  // namespace AudioPresets
