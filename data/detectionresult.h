#ifndef DETECTIONRESULT_H
#define DETECTIONRESULT_H

#include <QDateTime>
#include <QImage>
#include <QString>

struct DetectionResult
{
    QImage image;
    QDateTime frameTime;
    int normalCount = 0;
    int hypoxiaCount = 0;
    qint64 elapsedMs = 0;
    QString error;

    int total() const { return normalCount + hypoxiaCount; }
};

#endif
