#include "mixvera/ui/media/encoder_probe.hpp"

#include <QStringList>
#include <QtTest>

using namespace mixvera::ui;

namespace {

/// A trimmed copy of what `ffmpeg -hide_banner -encoders` prints.
const char* const kListing = R"(Encoders:
 V..... = Video
 A..... = Audio
 S..... = Subtitle
 .F.... = Frame-level multithreading
 ..S... = Slice-level multithreading
 ...X.. = Codec is experimental
 ....B. = Supports draw_horiz_band
 .....D = Supports direct rendering method 1
 ------
 V....D a64multi             Multicolor charset encoder
 V....D libx264              libx264 H.264 / AVC (codec h264)
 V....D libx264rgb           libx264 H.264 / AVC RGB (codec h264)
 V....D h264_nvenc           NVIDIA NVENC H.264 encoder (codec h264)
 V....D h264_qsv             H.264 (Intel Quick Sync Video) (codec h264)
 V....D h264_amf             AMD AMF H.264 Encoder (codec h264)
 V....D libx265              libx265 H.265 / HEVC (codec hevc)
 V....D hevc_nvenc           NVIDIA NVENC hevc encoder (codec hevc)
 V....D hevc_qsv             HEVC (Intel Quick Sync Video) (codec hevc)
 V....D hevc_amf             AMD AMF HEVC encoder (codec hevc)
 V....D mpeg4                MPEG-4 part 2
 A....D aac                  AAC (Advanced Audio Coding)
)";

} // namespace

class EncoderProbeTest final : public QObject {
    Q_OBJECT

private slots:
    void parsesTheEncoderTable();
    void detectsHardwareEncoders();
    void candidateOrderIsHardwareFirst();
    void probeNarrowsToWhatFfmpegOffers();
    void failedProbeKeepsSoftwareOnly();
    void encoderArgumentsMatchTheEncoderFamily();
    void displayNamesAreReadable();
};

void EncoderProbeTest::parsesTheEncoderTable()
{
    const QStringList names = parseEncoderList(QString::fromUtf8(kListing));
    QVERIFY(names.contains(QStringLiteral("libx264")));
    QVERIFY(names.contains(QStringLiteral("h264_nvenc")));
    QVERIFY(names.contains(QStringLiteral("hevc_amf")));
    QVERIFY(names.contains(QStringLiteral("aac")));
    // Banner lines above the dashed rule are not encoders.
    QVERIFY(!names.contains(QStringLiteral("Encoders:")));
    QVERIFY(!names.contains(QStringLiteral("Video")));
    QVERIFY(!names.contains(QStringLiteral("------")));
    // No duplicates when the same encoder is listed twice.
    QCOMPARE(names.count(QStringLiteral("libx264")), 1);
    QVERIFY(parseEncoderList(QString()).isEmpty());
    QVERIFY(parseEncoderList(QStringLiteral("garbage\nwithout a table")).isEmpty());
}

void EncoderProbeTest::detectsHardwareEncoders()
{
    QVERIFY(isHardwareEncoder(QStringLiteral("h264_nvenc")));
    QVERIFY(isHardwareEncoder(QStringLiteral("hevc_qsv")));
    QVERIFY(isHardwareEncoder(QStringLiteral("h264_amf")));
    QVERIFY(isHardwareEncoder(QStringLiteral("h264_vaapi")));
    QVERIFY(!isHardwareEncoder(QStringLiteral("libx264")));
    QVERIFY(!isHardwareEncoder(QStringLiteral("libx265")));
    QVERIFY(!isHardwareEncoder(QStringLiteral("mpeg4")));
}

void EncoderProbeTest::candidateOrderIsHardwareFirst()
{
    const QStringList h264 = encoderCandidates(QStringLiteral("h264"));
    QVERIFY(h264.size() >= 3);
    QCOMPARE(h264.first(), QStringLiteral("h264_nvenc"));
    QVERIFY(h264.indexOf(QStringLiteral("libx264"))
        < h264.indexOf(QStringLiteral("mpeg4")));
    QVERIFY(h264.contains(QStringLiteral("h264_qsv")));
    QVERIFY(h264.contains(QStringLiteral("h264_amf")));

    const QStringList hevc = encoderCandidates(QStringLiteral("hevc"));
    QCOMPARE(hevc.first(), QStringLiteral("hevc_nvenc"));
    QVERIFY(hevc.contains(QStringLiteral("libx265")));
    // H.265 spelled the other way selects the same list.
    QCOMPARE(encoderCandidates(QStringLiteral("H265")), hevc);
    QVERIFY(!hevc.contains(QStringLiteral("libx264")));
}

void EncoderProbeTest::probeNarrowsToWhatFfmpegOffers()
{
    EncoderProbe probe;
    QVERIFY(!probe.finished());
    // Only the software encoders and NVENC were built in this fixture.
    probe.ingest(QStringLiteral(
        "------\n"
        " V....D libx264   H.264 (codec h264)\n"
        " V....D h264_nvenc   NVENC (codec h264)\n"
        " V....D mpeg4   MPEG-4\n"));
    QVERIFY(probe.finished());
    QVERIFY(probe.has(QStringLiteral("libx264")));
    QVERIFY(probe.has(QStringLiteral("h264_nvenc")));
    QVERIFY(!probe.has(QStringLiteral("h264_qsv")));

    const QStringList narrowed = probe.candidates(QStringLiteral("h264"));
    QCOMPARE(narrowed.first(), QStringLiteral("h264_nvenc"));
    QVERIFY(narrowed.contains(QStringLiteral("libx264")));
    QVERIFY(!narrowed.contains(QStringLiteral("h264_qsv")));
    QVERIFY(!narrowed.contains(QStringLiteral("h264_amf")));
    // HEVC was never offered, so the list cannot contain an HEVC encoder.
    for (const QString& name : probe.candidates(QStringLiteral("hevc"))) {
        QVERIFY(!name.startsWith(QStringLiteral("hevc_")));
    }
}

void EncoderProbeTest::failedProbeKeepsSoftwareOnly()
{
    EncoderProbe probe;
    probe.ingest(QString());
    QVERIFY(probe.finished());
    QVERIFY(probe.encoders().isEmpty());

    const QStringList fallback = probe.candidates(QStringLiteral("h264"));
    QVERIFY(!fallback.isEmpty());
    for (const QString& name : fallback) {
        // Without a listing a hardware encoder cannot be trusted to exist.
        QVERIFY(!isHardwareEncoder(name));
    }
    QVERIFY(fallback.contains(QStringLiteral("libx264")));
    QVERIFY(fallback.contains(QStringLiteral("mpeg4")));
}

void EncoderProbeTest::encoderArgumentsMatchTheEncoderFamily()
{
    const QStringList nvenc = videoEncoderArguments(QStringLiteral("h264_nvenc"), 6000, 30);
    QVERIFY(nvenc.contains(QStringLiteral("h264_nvenc")));
    QVERIFY(nvenc.contains(QStringLiteral("-rc")));
    QVERIFY(nvenc.contains(QStringLiteral("6000k")));
    // A 30 fps stream gets a two second keyframe interval.
    QCOMPARE(nvenc.at(nvenc.indexOf(QStringLiteral("-g")) + 1), QStringLiteral("60"));
    QVERIFY(nvenc.contains(QStringLiteral("yuv420p")));

    const QStringList x264 = videoEncoderArguments(QStringLiteral("libx264"), 4500, 25);
    QVERIFY(x264.contains(QStringLiteral("veryfast")));
    QVERIFY(x264.contains(QStringLiteral("zerolatency")));
    QVERIFY(x264.contains(QStringLiteral("4500k")));
    QCOMPARE(x264.at(x264.indexOf(QStringLiteral("-g")) + 1), QStringLiteral("50"));

    // An unknown encoder still yields a usable, vendor-option free command.
    const QStringList plain = videoEncoderArguments(QStringLiteral("mpeg4"), 800, 30);
    QVERIFY(plain.contains(QStringLiteral("mpeg4")));
    QVERIFY(plain.contains(QStringLiteral("800k")));
    QVERIFY(!plain.contains(QStringLiteral("-rc")));

    // Out of range bitrates are clamped, never passed through.
    const QStringList clamped = videoEncoderArguments(QStringLiteral("libx264"), 0, 30);
    QVERIFY(clamped.contains(QStringLiteral("200k")));
}

void EncoderProbeTest::displayNamesAreReadable()
{
    QCOMPARE(encoderDisplayName(QStringLiteral("h264_nvenc")), QStringLiteral("NVENC (H.264)"));
    QCOMPARE(encoderDisplayName(QStringLiteral("hevc_nvenc")), QStringLiteral("NVENC (HEVC)"));
    QCOMPARE(encoderDisplayName(QStringLiteral("h264_qsv")),
        QStringLiteral("Quick Sync (H.264)"));
    QCOMPARE(encoderDisplayName(QStringLiteral("libx264")), QStringLiteral("x264"));
    QCOMPARE(encoderDisplayName(QStringLiteral("libx265")), QStringLiteral("x265"));
    QCOMPARE(encoderDisplayName(QStringLiteral("mpeg4")), QStringLiteral("MPEG-4"));
    QCOMPARE(encoderDisplayName(QStringLiteral("something_new")), QStringLiteral("something_new"));
}

QTEST_MAIN(EncoderProbeTest)
#include "test_encoder_probe.moc"
