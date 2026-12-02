#include "mixvera/ui/media/ndi_runtime.hpp"

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <QObject>
#include <QProcessEnvironment>
#include <QStandardPaths>

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace mixvera::ui {

namespace {

// Minimal ABI declarations for the stable NDI receive/find C API. Keeping them
// here avoids shipping the NDI SDK while still using the runtime installed on
// the machine (the runtime itself is never bundled with Mixvera).
struct NdiSource {
    const char* p_ndi_name = nullptr;
    const char* p_url_address = nullptr;
};

struct NdiFindCreate {
    bool show_local_sources = true;
    const char* p_groups = nullptr;
    const char* p_extra_ips = nullptr;
};

struct NdiRecvCreateV3 {
    NdiSource source_to_connect_to;
    int color_format = 0; // NDIlib_recv_color_format_BGRX_BGRA
    int bandwidth = 100; // NDIlib_recv_bandwidth_highest
    bool allow_video_fields = false;
    const char* p_ndi_recv_name = nullptr;
};

struct NdiVideoFrameV2 {
    int xres = 0;
    int yres = 0;
    int fourcc = 0;
    int frame_rate_n = 0;
    int frame_rate_d = 0;
    float picture_aspect_ratio = 0.0F;
    int frame_format_type = 0;
    std::int64_t timecode = 0;
    unsigned char* data = nullptr;
    int line_stride_in_bytes = 0;
    const char* metadata = nullptr;
    std::int64_t timestamp = 0;
};

constexpr int kFrameTypeNone = 0;
constexpr int kFrameTypeVideo = 1;
constexpr int kFrameTypeError = 4;
constexpr int kFourCcUyvy = 0x59565955; // 'UYVY'
constexpr int kFourCcBgra = 0x41524742; // 'BGRA'
constexpr int kFourCcBgrx = 0x58524742; // 'BGRX'

struct NdiApi {
    QLibrary library;
    bool attempted = false;
    bool loaded = false;
    bool initialized = false;
    QString path;

    bool (*initialize)() = nullptr;
    void (*destroy)() = nullptr;
    void* (*findCreate)(const NdiFindCreate*) = nullptr;
    void (*findDestroy)(void*) = nullptr;
    const NdiSource* (*findSources)(void*, unsigned int*) = nullptr;
    bool (*findWait)(void*, unsigned int) = nullptr;
    void* (*recvCreate)(const NdiRecvCreateV3*) = nullptr;
    void (*recvDestroy)(void*) = nullptr;
    int (*recvCapture)(void*, NdiVideoFrameV2*, void*, void*, unsigned int) = nullptr;
    void (*recvFreeVideo)(void*, const NdiVideoFrameV2*) = nullptr;
};

NdiApi& api()
{
    static NdiApi instance;
    return instance;
}

QStringList runtimeCandidates()
{
    QStringList candidates;
    const QString explicitPath = qEnvironmentVariable("MIXVERA_NDI_RUNTIME");
    if (!explicitPath.isEmpty()) {
        candidates.append(explicitPath);
    }
    const QString runtimeDir = qEnvironmentVariable("NDI_RUNTIME_DIR");
    if (!runtimeDir.isEmpty()) {
        candidates.append(QDir(runtimeDir).filePath("Processing.NDI.Lib.x64.dll"));
        candidates.append(QDir(runtimeDir).filePath("Processing.NDI.Lib.dll"));
    }

    const QStringList roots = {
        QStringLiteral("C:/Program Files/NDI"),
        QStringLiteral("C:/Program Files (x86)/NDI"),
    };
    const QStringList versions = {"NDI 6 Runtime/v6", "NDI 5 Runtime/v5",
        "NDI 4 Runtime/v4"};
    for (const QString& root : roots) {
        for (const QString& version : versions) {
            candidates.append(QDir(root).filePath(version + "/Processing.NDI.Lib.x64.dll"));
            candidates.append(QDir(root).filePath(version + "/Processing.NDI.Lib.dll"));
        }
    }
    return candidates;
}

bool loadApi()
{
    NdiApi& ndi = api();
    if (ndi.attempted) {
        return ndi.loaded;
    }
    ndi.attempted = true;

    for (const QString& candidate : runtimeCandidates()) {
        if (candidate.isEmpty() || !QFileInfo::exists(candidate)) {
            continue;
        }
        QLibrary library(candidate);
        if (!library.load()) {
            continue;
        }
        const auto resolve = [&library](const char* name) {
            return library.resolve(name);
        };
        ndi.initialize = reinterpret_cast<bool (*)()>(resolve("NDIlib_initialize"));
        ndi.destroy = reinterpret_cast<void (*)()>(resolve("NDIlib_destroy"));
        ndi.findCreate = reinterpret_cast<void* (*)(const NdiFindCreate*)>(
            resolve("NDIlib_find_create_v2"));
        ndi.findDestroy = reinterpret_cast<void (*)(void*)>(resolve("NDIlib_find_destroy"));
        ndi.findSources = reinterpret_cast<const NdiSource* (*)(void*, unsigned int*)>(
            resolve("NDIlib_find_get_current_sources"));
        ndi.findWait = reinterpret_cast<bool (*)(void*, unsigned int)>(
            resolve("NDIlib_find_wait_for_sources"));
        ndi.recvCreate = reinterpret_cast<void* (*)(const NdiRecvCreateV3*)>(
            resolve("NDIlib_recv_create_v3"));
        ndi.recvDestroy = reinterpret_cast<void (*)(void*)>(resolve("NDIlib_recv_destroy"));
        ndi.recvCapture = reinterpret_cast<int (*)(void*, NdiVideoFrameV2*, void*, void*,
            unsigned int)>(resolve("NDIlib_recv_capture_v3"));
        ndi.recvFreeVideo = reinterpret_cast<void (*)(void*, const NdiVideoFrameV2*)>(
            resolve("NDIlib_recv_free_video_v2"));

        if (ndi.initialize && ndi.destroy && ndi.findCreate && ndi.findDestroy
            && ndi.findSources && ndi.findWait && ndi.recvCreate && ndi.recvDestroy
            && ndi.recvCapture && ndi.recvFreeVideo) {
            library.setLoadHints(QLibrary::ResolveAllSymbolsHint);
            ndi.library.setFileName(candidate);
            ndi.library.setLoadHints(QLibrary::ResolveAllSymbolsHint);
            // Keep the loaded module alive for the process lifetime. QLibrary
            // is unloaded by its destructor, so re-load it into the long lived
            // member and let the temporary handle go out of scope.
            ndi.library.load();
            ndi.path = candidate;
            ndi.loaded = true;
            return true;
        }
        library.unload();
    }
    return false;
}

bool ensureInitialized()
{
    NdiApi& ndi = api();
    if (!loadApi()) {
        return false;
    }
    if (!ndi.initialized) {
        ndi.initialized = ndi.initialize();
    }
    return ndi.initialized;
}

} // namespace

bool ndiRuntimeAvailable(QString* runtimePath)
{
    const bool available = loadApi();
    if (runtimePath) {
        *runtimePath = api().path;
    }
    return available;
}

QStringList ndiSourceNames(unsigned timeoutMs, QString* error)
{
    if (!ensureInitialized()) {
        if (error) {
            *error = QStringLiteral("NDI runtime not found");
        }
        return {};
    }
    NdiApi& ndi = api();
    NdiFindCreate create;
    create.show_local_sources = true;
    void* finder = ndi.findCreate(&create);
    if (!finder) {
        if (error) {
            *error = QStringLiteral("NDI discovery could not start");
        }
        return {};
    }
    ndi.findWait(finder, timeoutMs);
    unsigned int count = 0;
    const NdiSource* sources = ndi.findSources(finder, &count);
    QStringList names;
    for (unsigned int index = 0; sources && index < count; ++index) {
        const char* name = sources[index].p_ndi_name;
        if (name && *name) {
            names.append(QString::fromUtf8(name));
        }
    }
    ndi.findDestroy(finder);
    return names;
}

struct NdiReceiver::Private {
    QByteArray sourceName;
    QByteArray sourceUrl;
    QByteArray localName;
};

NdiReceiver::NdiReceiver()
    : d_(std::make_unique<Private>())
{
}

NdiReceiver::~NdiReceiver()
{
    close();
}

bool NdiReceiver::open(const QString& sourceName, QString* error, const QString& localName)
{
    close();
    if (!ensureInitialized()) {
        error_ = QStringLiteral("NDI runtime not found");
        if (error) {
            *error = error_;
        }
        return false;
    }

    QString selectedName = sourceName.trimmed();
    QString selectedUrl;
    if (selectedName.isEmpty()) {
        const QStringList available = ndiSourceNames(800);
        if (available.isEmpty()) {
            error_ = QStringLiteral("No NDI sources found");
            if (error) {
                *error = error_;
            }
            return false;
        }
        selectedName = available.first();
    }

    // Resolve the source URL when the user typed a friendly name. NDI accepts
    // a name plus a null URL, but caching the URL makes reconnecting faster.
    NdiApi& ndi = api();
    NdiFindCreate findCreate;
    findCreate.show_local_sources = true;
    if (void* finder = ndi.findCreate(&findCreate)) {
        ndi.findWait(finder, 500);
        unsigned int count = 0;
        const NdiSource* sources = ndi.findSources(finder, &count);
        for (unsigned int index = 0; sources && index < count; ++index) {
            const QString name = sources[index].p_ndi_name
                ? QString::fromUtf8(sources[index].p_ndi_name)
                : QString();
            if (name == selectedName
                || name.contains(selectedName, Qt::CaseInsensitive)) {
                selectedName = name;
                selectedUrl = sources[index].p_url_address
                    ? QString::fromUtf8(sources[index].p_url_address)
                    : QString();
                break;
            }
        }
        ndi.findDestroy(finder);
    }

    d_->sourceName = selectedName.toUtf8();
    d_->sourceUrl = selectedUrl.toUtf8();
    d_->localName = localName.isEmpty() ? QByteArray("Mixvera") : localName.toUtf8();

    NdiRecvCreateV3 create;
    create.source_to_connect_to.p_ndi_name = d_->sourceName.constData();
    create.source_to_connect_to.p_url_address = d_->sourceUrl.isEmpty()
        ? nullptr
        : d_->sourceUrl.constData();
    create.color_format = 0; // BGRX_BGRA
    create.bandwidth = 100; // highest
    create.allow_video_fields = false;
    create.p_ndi_recv_name = d_->localName.constData();

    receiver_ = ndi.recvCreate(&create);
    if (!receiver_) {
        error_ = QObject::tr("Could not connect to NDI source %1").arg(selectedName);
        if (error) {
            *error = error_;
        }
        return false;
    }
    sourceName_ = selectedName;
    latest_ = QImage();
    error_.clear();
    return true;
}

void NdiReceiver::close()
{
    if (receiver_ && api().recvDestroy) {
        api().recvDestroy(receiver_);
    }
    receiver_ = nullptr;
    latest_ = QImage();
}

QImage NdiReceiver::frame()
{
    if (!receiver_) {
        return latest_;
    }
    NdiVideoFrameV2 video;
    const int type = api().recvCapture(receiver_, &video, nullptr, nullptr, 0);
    if (type == kFrameTypeVideo) {
        QImage image;
        if (video.data && video.xres > 0 && video.yres > 0) {
            if (video.fourcc == kFourCcBgra || video.fourcc == kFourCcBgrx) {
                const QImage::Format format = video.fourcc == kFourCcBgra
                    ? QImage::Format_ARGB32
                    : QImage::Format_RGB32;
                image = QImage(video.data, video.xres, video.yres,
                    video.line_stride_in_bytes, format)
                            .copy();
            } else if (video.fourcc == kFourCcUyvy) {
                // BGRX_BGRA normally prevents UYVY, but some very old senders
                // force it. Decode UYVY into BGRA rather than showing black.
                image = QImage(video.xres, video.yres, QImage::Format_RGB32);
                const auto* src = video.data;
                for (int y = 0; y < video.yres; ++y) {
                    auto* dst = reinterpret_cast<QRgb*>(image.scanLine(y));
                    const unsigned char* row = src + y * video.line_stride_in_bytes;
                    for (int x = 0; x < video.xres; x += 2) {
                        const int u = row[0] - 128;
                        const int y0 = row[1];
                        const int v = row[2] - 128;
                        const int y1 = row[3];
                        const auto rgb = [](int yy, int uu, int vv) {
                            const int c = std::max(0, yy - 16);
                            const int d = uu;
                            const int e = vv;
                            const int r = (298 * c + 409 * e + 128) >> 8;
                            const int g = (298 * c - 100 * d - 208 * e + 128) >> 8;
                            const int b = (298 * c + 516 * d + 128) >> 8;
                            return qRgb(std::clamp(r, 0, 255), std::clamp(g, 0, 255),
                                std::clamp(b, 0, 255));
                        };
                        dst[x] = rgb(y0, u, v);
                        if (x + 1 < video.xres) {
                            dst[x + 1] = rgb(y1, u, v);
                        }
                        row += 4;
                    }
                }
            } else {
                error_ = QObject::tr("Unsupported NDI pixel format");
            }
        }
        if (!image.isNull()) {
            latest_ = image;
            error_.clear();
        }
        api().recvFreeVideo(receiver_, &video);
    } else if (type == kFrameTypeError) {
        error_ = QObject::tr("NDI source disconnected");
    }
    return latest_;
}

QString NdiReceiver::detail() const
{
    if (!error_.isEmpty()) {
        return error_;
    }
    if (!receiver_) {
        return QStringLiteral("NDI");
    }
    if (latest_.isNull()) {
        return QObject::tr("NDI: %1 · waiting for video").arg(sourceName_);
    }
    return QObject::tr("NDI: %1 · %2x%3")
        .arg(sourceName_)
        .arg(latest_.width())
        .arg(latest_.height());
}

} // namespace mixvera::ui
