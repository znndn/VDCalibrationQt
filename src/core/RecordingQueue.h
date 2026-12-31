#pragma once
#include "core/Session.h"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace vd {
// 单生产者为串口线程。打开、新建、落盘与关闭 QFile 都在同一后台线程。
class RecordingQueue final {
  public:
    RecordingQueue(QString path, const Session& metadata);
    ~RecordingQueue();
    void append(const Batch& batch);
    void finish(const QJsonObject& stats);
    int peak() const { return highWater; }

  private:
    std::mutex lock;
    std::condition_variable changed;
    std::deque<Batch> queue;
    std::exception_ptr error;
    QJsonObject footer;
    bool open = false, closing = false;
    int highWater = 0;
    std::thread writer;
};
} // namespace vd
