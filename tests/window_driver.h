#pragma once

#include <QPoint>
#include <QSize>
#include <QStringList>

#include <functional>
#include <optional>

class QAction;
class Canvas;
class QDir;
class QMenu;
class Window;

namespace Driver {
inline const QSize imageSize{240, 120};

void saveKey(Canvas *canvas);
bool fixture(const QString &directory, const QList<int> &images);
enum class CancelAt { None, Input, Output, Setup };
enum class LegacySource { Unspecified, Original, Different };
bool openTask(Window &window, bool batch, const QString &source, const QString &output, const QString &format,
              const QString &labels = {}, CancelAt cancel = CancelAt::None, bool validate = false,
              LegacySource legacy = LegacySource::Unspecified, std::optional<bool> contours = {});
QPoint screenPoint(const Canvas &canvas, const QPointF &point);
QAction *action(QMenu *menu, const QString &name);
QMenu *boxMenu(Window &window, Canvas &canvas, const QPoint &point);
bool pickClass(Window &window, const QStringList &classes, const QString &label, const std::function<void()> &activate);
QByteArray read(const QString &path);
QByteArray records(const QDir &dir, const QString &format, const QString &name);
}
