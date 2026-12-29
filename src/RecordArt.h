#pragma once
#include <QImage>

namespace audio {
// Rendered once by the asynchronous cover provider. The scene graph spins
// only the label, leaving reflections fixed under the virtual light.
QImage vinylFace(int size);
QImage playerArt(const QImage &cover,int size,const QString &style);
}
