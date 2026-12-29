#include "AudioPresets.h"

#include <QList>

namespace AudioPresets {

namespace {

struct BandGain {
    int freqHz;
    double gainDb;
};

QList<BandGain> bandsForPreset(const QString &preset)
{
    if (preset == QLatin1String("bass"))
        return {{60, 5.5}, {150, 4.0}, {400, 0.5}, {1000, -0.5}, {3000, 1.0}, {8000, 1.5}};
    if (preset == QLatin1String("vocal"))
        return {{80, -2.5}, {250, -1.0}, {1000, 3.0}, {3000, 4.0}, {6000, 2.0}, {12000, -1.0}};
    if (preset == QLatin1String("acoustic"))
        return {{80, 2.5}, {250, 1.5}, {1000, 0.5}, {3000, 2.0}, {8000, 2.5}, {14000, 2.0}};
    if (preset == QLatin1String("bright"))
        return {{80, -1.0}, {250, -0.5}, {1000, 0.5}, {4000, 3.5}, {8000, 4.5}, {14000, 4.0}};
    if (preset == QLatin1String("night"))
        return {{60, -3.5}, {180, -1.5}, {1000, 1.5}, {3000, 1.0}, {8000, -2.0}};
    return {};
}

}  // namespace

QString normalizeEqPreset(const QString &preset)
{
    const QString key = preset.trimmed().toLower();
    for (const auto &p : eqPresets())
        if (p.first == key)
            return key;
    return QStringLiteral("flat");
}

QList<QPair<QString, QString>> eqPresets()
{
    return {
        {QStringLiteral("flat"), QStringLiteral("Neutre (désactivé)")},
        {QStringLiteral("bass"), QStringLiteral("Basses profondes")},
        {QStringLiteral("vocal"), QStringLiteral("Voix claires")},
        {QStringLiteral("acoustic"), QStringLiteral("Acoustique")},
        {QStringLiteral("bright"), QStringLiteral("Aigus cristallins")},
        {QStringLiteral("night"), QStringLiteral("Écoute nocturne")},
    };
}

QString buildMpvFilterChain(const QString &eqPreset, bool normalize)
{
    QStringList filters;
    const QString eq = normalizeEqPreset(eqPreset);
    for (const BandGain &b : bandsForPreset(eq)) {
        if (qAbs(b.gainDb) < 0.05)
            continue;
        filters.append(QStringLiteral("lavfi=[equalizer=f=%1:width_type=o:w=1.5:g=%2]")
                           .arg(b.freqHz)
                           .arg(b.gainDb, 0, 'f', 1));
    }
    if (normalize) {
        // Normalisation dynamique douce (compatible musique et écoute nocturne sans écrêter).
        filters.append(QStringLiteral("lavfi=[dynaudnorm=f=150:g=15:p=0.92]"));
    } else if (eq == QLatin1String("night")) {
        filters.append(QStringLiteral("lavfi=[dynaudnorm=f=200:g=11:p=0.88]"));
    }
    return filters.join(',');
}

}  // namespace AudioPresets
