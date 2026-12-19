#pragma once

#include <QFutureWatcher>
#include <QtConcurrentRun>

#include <atomic>
#include <memory>
#include <type_traits>
#include <utility>

// One replaceable job. Only the worker sees the cancellation flag; all state
// transitions and publication of results run on the owner's thread.
class BackgroundJob : public QObject {
public:
    ~BackgroundJob() override { cancel(); }

    bool active() const { return bool(stop_); }
    void cancel()
    {
        if (stop_)
            stop_->store(true);
        stop_.reset();
    }

    template<class Work, class Done>
    void start(Work work, Done done)
    {
        cancel();
        using Result = std::invoke_result_t<Work, const std::atomic_bool &>;
        auto *watcher = new QFutureWatcher<Result>(this);
        stop_ = std::make_shared<std::atomic_bool>(false);
        connect(watcher, &QFutureWatcher<Result>::finished, this,
                [this, watcher, stop = stop_, done = std::move(done)]() mutable {
            watcher->deleteLater();
            if (stop != stop_)
                return;
            stop_.reset();
            done(watcher->result());
        });
        watcher->setFuture(QtConcurrent::run([stop = stop_, work = std::move(work)]() mutable {
            return work(*stop);
        }));
    }

private:
    std::shared_ptr<std::atomic_bool> stop_;
};
