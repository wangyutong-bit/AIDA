#pragma once

#include "background_job.h"
#include "review_task.h"
#include "vision.h"

class Inference : public QObject {
    Q_OBJECT

public:
    enum class Action { Categories, TargetBoxes, AutomaticBoxes };
    struct Request {
        Action action = Action::AutomaticBoxes;
        QString instruction;
        QString category;
    };

    Inference(ReviewTask &task, VisionClient &client);
    ~Inference() override;
    Action action() const { return request_.action; }
    bool preparingContours() const { return contours_.active() && task_.processingCurrent(); }
    bool segmenting() const { return selected_.active(); }

    void run(const QImage &image, Request request);
    void retry(const QImage &image);
    void queue(const QImage &image);
    void manual();
    void cancelDetection();
    void cancel();
    void generateContour(const QImage &image, int index);
    bool invalidateContour(int index = -1);

signals:
    void activityChanged();
    void finished(bool current);
    void contourFinished(const QString &message);

private:
    void prepareContours(const QVector<Annotation> &boxes);
    void complete(const QVector<Annotation> &boxes, const QString &warning = {});
    void fail(const Notice &error, const QString &details);

    ReviewTask &task_;
    VisionClient &client_;
    Request request_;
    BackgroundJob prepare_;
    BackgroundJob contours_;
    BackgroundJob selected_;
    QImage original_;
    QVector<Annotation> pending_;
    int instance_ = -1;
};
