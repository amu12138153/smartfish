#include "fishdetector.h"

#include <onnxruntime_c_api.h>

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QPainter>
#include <QPen>
#include <QtConcurrent>

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <utility>
#include <vector>

namespace
{
constexpr int INPUT_SIZE = 640;
constexpr int DETECTION_COUNT = 300;
constexpr float CONFIDENCE_THRESHOLD = 0.52f;
constexpr int HYPOXIA_LIMIT = 5;
constexpr int MAX_FRAME_AGE_MS = 1000;
constexpr int MAX_WATER_AGE_MS = 5000;

// RGB 双线性缩放到 640x640，直接写入 NCHW，不补黑边。
void preprocessImage(const QImage &image, std::vector<float> &tensor)
{
    const QImage rgb = image.convertToFormat(QImage::Format_RGB888);
    if (rgb.isNull())
        throw std::runtime_error("Invalid RGB image");

    const int width = rgb.width();
    const int height = rgb.height();
    const int plane = INPUT_SIZE * INPUT_SIZE;

    for (int y = 0; y < INPUT_SIZE; ++y)
    {
        const float sy = qBound(0.0f, (y + 0.5f) * height / INPUT_SIZE - 0.5f,
                                float(height - 1));
        const int y0 = int(sy);
        const int y1 = qMin(y0 + 1, height - 1);
        const float dy = sy - y0;
        const uchar *row0 = rgb.constScanLine(y0);
        const uchar *row1 = rgb.constScanLine(y1);

        for (int x = 0; x < INPUT_SIZE; ++x)
        {
            const float sx = qBound(0.0f, (x + 0.5f) * width / INPUT_SIZE - 0.5f,
                                    float(width - 1));
            const int x0 = int(sx);
            const int x1 = qMin(x0 + 1, width - 1);
            const float dx = sx - x0;
            const int index = y * INPUT_SIZE + x;

            for (int c = 0; c < 3; ++c)
            {
                const float top = row0[3 * x0 + c] * (1.0f - dx)
                                + row0[3 * x1 + c] * dx;
                const float bottom = row1[3 * x0 + c] * (1.0f - dx)
                                   + row1[3 * x1 + c] * dx;
                const float value = top * (1.0f - dy) + bottom * dy;
                tensor[c * plane + index] = qRound(value) / 255.0f;
            }
        }
    }
}

bool isFresh(const QDateTime &received, const QDateTime &now)
{
    if (!received.isValid())
        return false;

    const qint64 age = received.msecsTo(now);
    return age >= 0 && age <= MAX_WATER_AGE_MS;
}
} // namespace

// 仅后台任务使用推理引擎。张量引用下方缓冲区，加载后不再调整其容量。
struct FishDetector::Engine
{
    const OrtApi *api = nullptr;
    OrtEnv *env = nullptr;
    OrtSessionOptions *options = nullptr;
    OrtSession *session = nullptr;
    OrtMemoryInfo *memoryInfo = nullptr;
    OrtValue *tensors[6] = {};

    std::vector<float> pixels;
    int64_t imageSize[2] = {};
    float water[3] = {};

    int64_t labels[DETECTION_COUNT] = {};
    float boxes[DETECTION_COUNT][4] = {};
    float scores[DETECTION_COUNT] = {};

    Engine() : pixels(3 * INPUT_SIZE * INPUT_SIZE) {}
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    ~Engine()
    {
        if (!api)
            return;

        for (OrtValue *tensor : tensors)
        {
            if (tensor)
                api->ReleaseValue(tensor);
        }

        if (session)
            api->ReleaseSession(session);
        if (memoryInfo)
            api->ReleaseMemoryInfo(memoryInfo);
        if (options)
            api->ReleaseSessionOptions(options);
        if (env)
            api->ReleaseEnv(env);
    }

    void check(OrtStatus *status) const
    {
        if (!status)
            return;

        std::runtime_error error(api->GetErrorMessage(status));
        api->ReleaseStatus(status);
        throw error;
    }

    void createTensor(int index, void *data, size_t bytes,
                      std::initializer_list<int64_t> shape,
                      ONNXTensorElementDataType type)
    {
        check(api->CreateTensorWithDataAsOrtValue(
            memoryInfo, data, bytes, shape.begin(), shape.size(),
            type, &tensors[index]
        ));
    }

    void load(const QString &modelPath)
    {
        api = OrtGetApiBase()->GetApi(ORT_API_VERSION);
        if (!api)
            throw std::runtime_error("ONNX Runtime API version mismatch");

        check(api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "FishMonitor", &env));
        check(api->CreateSessionOptions(&options));
        check(api->SetIntraOpNumThreads(options, 2));
        check(api->SetSessionGraphOptimizationLevel(options, ORT_ENABLE_ALL));

        const QByteArray path = QFile::encodeName(modelPath);
        check(api->CreateSession(env, path.constData(), options, &session));
        check(api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault,
                                       &memoryInfo));

        const auto fp32 = ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT;
        const auto i64 = ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64;
        createTensor(0, pixels.data(), pixels.size() * sizeof(float),
                     {1, 3, INPUT_SIZE, INPUT_SIZE}, fp32);
        createTensor(1, imageSize, sizeof(imageSize), {1, 2}, i64);
        createTensor(2, water, sizeof(water), {1, 3}, fp32);
        createTensor(3, labels, sizeof(labels), {1, DETECTION_COUNT}, i64);
        createTensor(4, boxes, sizeof(boxes), {1, DETECTION_COUNT, 4}, fp32);
        createTensor(5, scores, sizeof(scores), {1, DETECTION_COUNT}, fp32);

        qInfo() << "模型加载成功" << modelPath;
    }

    void run(const QImage &image, const WaterData &data)
    {
        preprocessImage(image, pixels);
        imageSize[0] = image.width();
        imageSize[1] = image.height();

        // 水质归一化已在模型内部完成，传入原始物理量。
        water[0] = data.doData.temperatureC;
        water[1] = data.doData.oxygenMgL;
        water[2] = data.phData.ph;

        const char *inputNames[] = {"images", "orig_target_sizes", "water"};
        const char *outputNames[] = {"labels", "boxes", "scores"};
        const OrtValue *inputs[] = {tensors[0], tensors[1], tensors[2]};

        check(api->Run(session, nullptr, inputNames, inputs, 3,
                       outputNames, 3, tensors + 3));
    }

    void annotate(Result &result) const
    {
        QPainter painter(&result.image);
        if (!painter.isActive())
            throw std::runtime_error("Painter initialization failed");

        painter.setRenderHint(QPainter::Antialiasing);
        painter.setFont(QFont("DejaVu Sans", 10, QFont::Bold));
        const float maxX = float(result.image.width() - 1);
        const float maxY = float(result.image.height() - 1);

        // 模型已完成 Top-K，框坐标是原图像素 xyxy。
        for (int i = 0; i < DETECTION_COUNT; ++i)
        {
            const float score = scores[i];
            const int64_t label = labels[i];
            if (!std::isfinite(score) || score < 0.0f || score > 1.0f ||
                (label != 0 && label != 1))
                throw std::runtime_error("Invalid detection output");

            if (score < CONFIDENCE_THRESHOLD)
                continue;

            const float *box = boxes[i];
            for (int j = 0; j < 4; ++j)
            {
                if (!std::isfinite(box[j]))
                    throw std::runtime_error("Invalid bounding box");
            }

            const float x1 = qBound(0.0f, box[0], maxX);
            const float y1 = qBound(0.0f, box[1], maxY);
            const float x2 = qBound(0.0f, box[2], maxX);
            const float y2 = qBound(0.0f, box[3], maxY);
            if (x2 <= x1 || y2 <= y1)
                continue;

            const bool hypoxia = label == 1;
            if (hypoxia)
                ++result.hypoxiaCount;
            else
                ++result.normalCount;

            const QColor color = hypoxia ? QColor(255, 60, 60) : QColor(0, 255, 100);
            painter.setPen(QPen(color, 2));
            painter.drawRect(QRectF(x1, y1, x2 - x1, y2 - y1));

            const QString text = QString("%1 %2%")
                .arg(hypoxia ? "Hypoxia" : "Normal")
                .arg(score * 100, 0, 'f', 0);
            painter.drawText(QPointF(x1, qMax(15.0f, y1 - 5.0f)), text);
        }
    }
};

FishDetector::FishDetector(QObject *parent) : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcher<Result>::finished,
            this, &FishDetector::onFinished);
}

FishDetector::~FishDetector()
{
    disconnect(&m_watcher, nullptr, this, nullptr);
    if (m_busy)
        m_watcher.waitForFinished();
}

void FishDetector::updateFrame(const QImage &image)
{
    if (image.isNull())
        return;

    m_cameraFailed = false;
    m_latestFrame = image;
    m_frameTime = QDateTime::currentDateTime();
    m_frameAge.start();
}

void FishDetector::cameraFailed(const QString &message)
{
    m_cameraFailed = true;
    m_latestFrame = QImage();
    m_frameAge.invalidate();
    qWarning().noquote() << message;
    reportError("摄像头异常，详见终端日志");
}

void FishDetector::reportError(const QString &message)
{
    m_warning = message;
    emit statusChanged(message + (m_hasResult
        ? "，当前状态待确认，保留上次结果"
        : "，等待首次有效推理"));
}

void FishDetector::detect(const WaterData &data)
{
    // Camera::fail 会停止采集，收到新帧前保留摄像头故障提示。
    if (m_cameraFailed)
        return;

    if (!data.doData.oxygenValid() || !data.doData.temperatureValid() ||
        !data.phData.isValid())
    {
        reportError("本轮水质数据无效");
        return;
    }

    const QDateTime now = QDateTime::currentDateTime();
    if (!isFresh(data.doReadAt, now) || !isFresh(data.phReadAt, now))
    {
        reportError("水质数据已过期");
        return;
    }

    if (m_latestFrame.isNull() || !m_frameAge.isValid() ||
        m_frameAge.elapsed() > MAX_FRAME_AGE_MS)
    {
        reportError("等待有效摄像头画面");
        return;
    }

    // 只允许一轮推理使用引擎，慢于采集周期时跳过新任务。
    if (m_busy)
    {
        reportError("上一轮推理尚未完成，本轮跳过");
        return;
    }

    m_busy = true;
    m_warning.clear();

    const QImage frame = m_latestFrame;
    const WaterData water = data;
    const QDateTime time = m_frameTime;

    emit statusChanged("正在进行缺氧行为推理...");
    m_watcher.setFuture(QtConcurrent::run([this, frame, water, time]()
    {
        return runInference(frame, water, time);
    }));
}

FishDetector::Result FishDetector::runInference(
    const QImage &image, const WaterData &data, const QDateTime &frameTime)
{
    Result result;
    result.water = data;
    result.frameTime = frameTime;

    QElapsedTimer timer;
    timer.start();

    try
    {
        if (!m_engine)
        {
            std::unique_ptr<Engine> engine(new Engine);
            engine->load(QDir::homePath() + "/FishMonitor/models/water_v4_do_Q.onnx");
            m_engine = std::move(engine);
        }

        m_engine->run(image, data);
        result.image = image.convertToFormat(QImage::Format_RGB32);
        if (result.image.isNull())
            throw std::runtime_error("Image conversion failed");

        m_engine->annotate(result);
        result.elapsedMs = timer.elapsed();
    }
    catch (const std::exception &e)
    {
        result.error = QString::fromUtf8(e.what());
    }
    catch (...)
    {
        result.error = "未知推理错误";
    }
    return result;
}

void FishDetector::onFinished()
{
    m_busy = false;
    const Result result = m_watcher.result();

    if (!result.error.isEmpty())
    {
        qWarning().noquote() << "推理失败" << result.error;
        if (!m_cameraFailed)
            reportError("推理失败，详见终端日志");
        return;
    }

    // 仅显示判断结果，不发送任何设备控制指令。
    QString pumpText;
    if (result.normalCount + result.hypoxiaCount == 0)
        pumpText = "未检测到鱼，状态待确认";
    else if (result.hypoxiaCount > HYPOXIA_LIMIT)
        pumpText = "需要开启水泵";
    else
        pumpText = "未达到开泵条件";

    const QString report = QString(
        "正常鱼：%1 条\n"
        "缺氧鱼：%2 条\n"
        "本帧判断：%3\n"
        "图像时间：%4\n"
        "推理耗时：%5 ms"
    )
    .arg(result.normalCount)
    .arg(result.hypoxiaCount)
    .arg(pumpText)
    .arg(result.frameTime.toString("HH:mm:ss"))
    .arg(result.elapsedMs);

    qInfo().noquote()
        << "\n========== 推理结果 =========="
        << "\n水温：" << result.water.doData.temperatureC << "℃"
        << "\n溶解氧：" << result.water.doData.oxygenMgL << "mg/L"
        << "\npH：" << result.water.phData.ph
        << "\n" << report
        << "\n==============================";

    m_hasResult = true;
    emit resultReady(result.image, result.water, report);

    if (!m_warning.isEmpty())
        emit statusChanged(m_warning + "，当前显示最近完成的结果，当前状态待确认");
    else
        emit statusChanged("推理完成 " + QDateTime::currentDateTime().toString("HH:mm:ss"));
}
