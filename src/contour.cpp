#include "contour.h"

#include <QHash>

#include <algorithm>
#include <array>
#include <cmath>

namespace {
double cross(const QPointF &a, const QPointF &b)
{
    return a.x() * b.y() - a.y() * b.x();
}

bool intersects(const QLineF &a, const QLineF &b)
{
    if (qMax(a.x1(), a.x2()) < qMin(b.x1(), b.x2()) || qMax(b.x1(), b.x2()) < qMin(a.x1(), a.x2())
        || qMax(a.y1(), a.y2()) < qMin(b.y1(), b.y2()) || qMax(b.y1(), b.y2()) < qMin(a.y1(), a.y2()))
        return false;
    const auto opposite = [](double x, double y) {
        return (x <= 0 && y >= 0) || (x >= 0 && y <= 0);
    };
    return opposite(cross(a.p2() - a.p1(), b.p1() - a.p1()), cross(a.p2() - a.p1(), b.p2() - a.p1()))
        && opposite(cross(b.p2() - b.p1(), a.p1() - b.p1()), cross(b.p2() - b.p1(), a.p2() - b.p1()));
}
}

double polygonArea(const QPolygonF &ring)
{
    double twice = 0;
    for (qsizetype i = 0; i < ring.size(); ++i)
        twice += cross(ring[i], ring[(i + 1) % ring.size()]);
    return std::abs(twice) / 2;
}

bool validContour(const QList<QPolygonF> &rings, const QSize &size, QList<QLineF> *conflicts)
{
    struct Edge {
        QLineF line;
        qsizetype ring;
        qsizetype vertex;
        double left;
        double right;
    };
    if (conflicts)
        conflicts->clear();
    QList<Edge> edges;
    const QRectF image(QPointF{}, QSizeF(size));
    for (qsizetype r = 0; r < rings.size(); ++r) {
        const auto &ring = rings[r];
        if (ring.size() < 3)
            return false;
        for (qsizetype i = 0; i < ring.size(); ++i) {
            const auto prev = ring[(i + ring.size() - 1) % ring.size()];
            const auto here = ring[i];
            const auto next = ring[(i + 1) % ring.size()];
            if (!image.contains(here) || here == next)
                return false;
            if (cross(prev - here, next - here) == 0 && QPointF::dotProduct(prev - here, next - here) > 0) {
                if (conflicts)
                    *conflicts = {QLineF(prev, here), QLineF(here, next)};
                return false;
            }
            edges.append({QLineF(here, next), r, i, qMin(here.x(), next.x()), qMax(here.x(), next.x())});
        }
    }
    std::sort(edges.begin(), edges.end(), [](const auto &a, const auto &b) { return a.left < b.left; });
    for (qsizetype i = 0; i < edges.size(); ++i) {
        const auto &a = edges[i];
        for (qsizetype j = i + 1; j < edges.size() && edges[j].left <= a.right; ++j) {
            const auto &b = edges[j];
            if (a.ring == b.ring) {
                const auto distance = qAbs(a.vertex - b.vertex);
                if (distance == 1 || distance == rings[a.ring].size() - 1)
                    continue;
            }
            if (intersects(a.line, b.line)) {
                if (conflicts)
                    *conflicts = {a.line, b.line};
                return false;
            }
        }
    }
    return std::all_of(rings.cbegin(), rings.cend(), [](const auto &ring) { return polygonArea(ring) >= 1e-7; });
}

QPainterPath contourPath(const QList<QPolygonF> &rings)
{
    QPainterPath path;
    for (const auto &ring : rings) {
        path.addPolygon(ring);
        path.closeSubpath();
    }
    return path;
}

QList<QPolygonF> traceMask(const QImage &mask, const QSize &imageSize)
{
    // Marching squares on pixel centers. The padded background closes outlines
    // at the image border. Diagonal foreground samples stay separate.
    struct Neighbors {
        int first = -1;
        int second = -1;
        void add(int index) { (first < 0 ? first : second) = index; }
    };
    const int pitch = 2 * mask.width() + 3;
    QHash<int, Neighbors> graph;
    const auto on = [&mask](int x, int y) {
        return x >= 0 && y >= 0 && x < mask.width() && y < mask.height() && mask.constScanLine(y)[x] != 0;
    };
    for (int y = -1; y < mask.height(); ++y) {
        for (int x = -1; x < mask.width(); ++x) {
            const bool corners[] = {on(x, y), on(x + 1, y), on(x + 1, y + 1), on(x, y + 1)};
            const int start = (2 * y + 2) * pitch + 2 * x + 2;
            const int edge[] = {start + 1, start + pitch + 2, start + 2 * pitch + 1, start + pitch};
            const auto link = [&](int a, int b) {
                graph[edge[a]].add(edge[b]);
                graph[edge[b]].add(edge[a]);
            };
            std::array<int, 4> cuts;
            int count = 0;
            for (int i = 0; i < 4; ++i) {
                if (corners[i] != corners[(i + 1) % 4])
                    cuts[count++] = i;
            }
            if (count == 2) {
                link(cuts[0], cuts[1]);
            } else if (count == 4) {
                for (int i = 0; i < 4; ++i) {
                    if (corners[i])
                        link((i + 3) % 4, i);
                }
            }
        }
    }

    auto starts = graph.keys();
    std::sort(starts.begin(), starts.end());
    QList<QPolygonF> rings;
    for (const int start : starts) {
        if (!graph.contains(start))
            continue;
        QList<QPoint> path;
        int prev = -1;
        int here = start;
        do {
            const auto adjacent = graph.take(here);
            path.append({here % pitch - 1, here / pitch - 1});
            const int next = adjacent.first == prev ? adjacent.second : adjacent.first;
            prev = here;
            here = next;
        } while (here != start);

        QPolygonF ring;
        for (qsizetype i = 0; i < path.size(); ++i) {
            const auto point = path[i];
            const auto a = path[(i + path.size() - 1) % path.size()] - point;
            const auto b = path[(i + 1) % path.size()] - point;
            if (cross(a, b) != 0)
                ring.append({qMin(double(imageSize.width()), point.x() * (0.5 * imageSize.width() / mask.width())),
                             qMin(double(imageSize.height()), point.y() * (0.5 * imageSize.height() / mask.height()))});
        }
        rings.append(std::move(ring));
    }
    return rings;
}
