#pragma once

#include "annotation.h"

#include <QImage>
#include <QVector>

class Crops {
public:
    Crops(const QImage &image, const QVector<Annotation> &boxes, int start);
    const QImage &image() const { return sheet_; }
    int next() const { return next_; }
    bool has(int index) const { return indices_.contains(index); }

private:
    int next_;
    QVector<int> indices_;
    QImage sheet_;
};
