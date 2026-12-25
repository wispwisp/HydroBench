// SPDX-License-Identifier: GPL-3.0-or-later
#include "tools/icofile.h"

#include <QFile>

#include <cstdio>

int main(int argc, char *argv[])
{
    if (argc != 3) {
        std::fprintf(stderr, "usage: makeico <svg> <ico>\n");
        return 1;
    }
    const QList<QImage> images
            = renderSquares(QString::fromLocal8Bit(argv[1]), { 16, 24, 32, 48, 64, 256 });
    if (images.isEmpty()) {
        std::fprintf(stderr, "makeico: cannot render %s\n", argv[1]);
        return 1;
    }
    QFile out(QString::fromLocal8Bit(argv[2]));
    if (!out.open(QIODevice::WriteOnly) || out.write(icoFile(images)) < 0) {
        std::fprintf(stderr, "makeico: cannot write %s\n", argv[2]);
        return 1;
    }
    return 0;
}
