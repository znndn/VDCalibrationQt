#include "core/RecordingQueue.h"
namespace vd {
RecordingQueue::RecordingQueue(QString path, const Session& metadata) {
    writer = std::thread([this, path, meta = metadata] {
        try {
            Recorder rec(path, meta);
            std::unique_lock guard(lock);
            open = true;
            changed.notify_one();
            for (;;) {
                changed.wait(guard, [this] { return closing || !queue.empty(); });
                if (queue.empty())
                    break;
                auto b = std::move(queue.front());
                queue.pop_front();
                guard.unlock();
                rec.append(b);
                guard.lock();
            }
            guard.unlock();
            rec.finish(footer);
        } catch (...) {
            std::lock_guard guard(lock);
            error = std::current_exception();
            changed.notify_one();
        }
    });
    std::unique_lock guard(lock);
    changed.wait(guard, [this] { return open || bool(error); });
    if (error) {
        guard.unlock();
        writer.join();
        std::rethrow_exception(error);
    }
}
void RecordingQueue::append(const Batch& batch) {
    std::lock_guard guard(lock);
    if (error)
        std::rethrow_exception(error);
    require(!closing, "记录已经关闭");
    require(queue.size() < 2048, "磁盘积压达到 2048 批，已停止采集。请检查磁盘速度及可用空间");
    queue.push_back(batch);
    highWater = std::max(highWater, int(queue.size()));
    changed.notify_one();
}
void RecordingQueue::finish(const QJsonObject& stats) {
    {
        std::lock_guard guard(lock);
        require(!closing, "已经停止写入");
        footer = stats;
        closing = true;
    }
    changed.notify_one();
    writer.join();
    if (error)
        std::rethrow_exception(error);
}
RecordingQueue::~RecordingQueue() {
    if (writer.joinable()) {
        try {
            finish({{"incomplete", true}});
        } catch (...) {
        }
    }
}
} // namespace vd
