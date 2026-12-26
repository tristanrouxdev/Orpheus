#include "CoverColor.h"

#include <QFileInfo>
#include <QtGlobal>

QColor extractCoverAccentColor(const QImage &img, const QColor &fallback)
{
    if (img.isNull() || img.width() <= 0 || img.height() <= 0)
        return fallback;

    const QImage scaled = img.scaled(16, 16, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                              .convertToFormat(QImage::Format_RGB32);

    double wSum = 0.0, rSum = 0.0, gSum = 0.0, bSum = 0.0;
    double allR = 0.0, allG = 0.0, allB = 0.0;
    int allCount = 0;

    for (int y = 0; y < scaled.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(scaled.constScanLine(y));
        for (int x = 0; x < scaled.width(); ++x) {
            const QColor px(line[x]);
            const double r = px.redF();
            const double g = px.greenF();
            const double b = px.blueF();
            allR += r;
            allG += g;
            allB += b;
            ++allCount;

            const double lum = px.lightnessF();
            const double sat = px.saturationF();
            // Favorise les pixels colorés et ignore les blancs/noirs extrêmes.
            if (lum > 0.10 && lum < 0.90 && sat > 0.12) {
                const double w = sat * (1.0 - qAbs(lum - 0.5) * 1.4);
                wSum += w;
                rSum += r * w;
                gSum += g * w;
                bSum += b * w;
            }
        }
    }

    QColor avg;
    if (wSum > 0.001) {
        avg = QColor::fromRgbF(rSum / wSum, gSum / wSum, bSum / wSum);
    } else if (allCount > 0) {
        avg = QColor::fromRgbF(allR / allCount, allG / allCount, allB / allCount);
    } else {
        return fallback;
    }

    QColor hsl = avg.toHsl();
    float h = hsl.hslHueF();
    float s = hsl.hslSaturationF();
    float l = hsl.lightnessF();

    if (h < 0.0f)
        h = 0.58f;  // gris neutre tirant légèrement sur l'ardoise
    if (s <= 0.08f)
        s = 0.06f;
    else
        s = qBound(0.25f, s, 0.55f);
    l = qBound(0.19f, l, 0.28f);

    return QColor::fromHslF(h, s, l).toRgb();
}

QColor extractCoverAccentColorFromFile(const QString &filePath, const QColor &fallback)
{
    if (filePath.isEmpty() || !QFileInfo::exists(filePath))
        return fallback;
    QImage img;
    if (!img.load(filePath))
        return fallback;
    return extractCoverAccentColor(img, fallback);
}
