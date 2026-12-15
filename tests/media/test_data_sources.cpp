#include "mixvera/core/domain_types.hpp"
#include "mixvera/core/event_bus.hpp"
#include "mixvera/services/data_source_service.hpp"
#include "mixvera/ui/media/data_binding.hpp"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <vector>

using mixvera::core::DataSource;
using mixvera::core::DataSourceKind;
using mixvera::services::DataSourceService;
using mixvera::services::expandDataSourceText;

namespace {

QString writeFile(const QTemporaryDir& dir, const QString& name, const QByteArray& body)
{
    const QString path = dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    file.write(body);
    file.close();
    return path;
}

} // namespace

class DataSourceTest : public QObject {
    Q_OBJECT

private slots:
    void placeholdersAreReplaced();
    void unknownPlaceholdersStayVisible();
    void nestedBracesAreNotReexpanded();
    void literalSourceFeedsItsValue();
    void fileSourceTrimsTrailingNewline();
    void missingFileKeepsTheLastValueAndFlagsStale();
    void intervalIsClampedToTheMinimum();
    void bindingTableReachesTheRenderer();
};

void DataSourceTest::placeholdersAreReplaced()
{
    QHash<QString, QString> values;
    values.insert(QStringLiteral("temp"), QStringLiteral("21.5"));
    values.insert(QStringLiteral("score"), QStringLiteral("3 – 1"));
    QCOMPARE(expandDataSourceText(QStringLiteral("{{temp}} °C, {{score}}"), values),
        QStringLiteral("21.5 °C, 3 – 1"));
    // Repeated names all expand.
    QCOMPARE(expandDataSourceText(QStringLiteral("{{temp}}/{{temp}}"), values),
        QStringLiteral("21.5/21.5"));
    // Whitespace inside the braces is ignored.
    QCOMPARE(expandDataSourceText(QStringLiteral("{{ temp }}"), values), QStringLiteral("21.5"));
}

void DataSourceTest::unknownPlaceholdersStayVisible()
{
    QHash<QString, QString> values;
    values.insert(QStringLiteral("temp"), QStringLiteral("21.5"));
    // A typo must be visible on screen, not silently removed.
    QCOMPARE(expandDataSourceText(QStringLiteral("{{templ}}"), values),
        QStringLiteral("{{templ}}"));
    QCOMPARE(expandDataSourceText(QStringLiteral("no braces here"), values),
        QStringLiteral("no braces here"));
    // An unclosed brace is left alone too.
    QCOMPARE(expandDataSourceText(QStringLiteral("{{temp"), values), QStringLiteral("{{temp"));
}

void DataSourceTest::nestedBracesAreNotReexpanded()
{
    QHash<QString, QString> values;
    values.insert(QStringLiteral("a"), QStringLiteral("{{b}}"));
    values.insert(QStringLiteral("b"), QStringLiteral("boom"));
    // One pass only, so a value that looks like a placeholder is literal text.
    QCOMPARE(expandDataSourceText(QStringLiteral("{{a}}"), values), QStringLiteral("{{b}}"));
}

void DataSourceTest::literalSourceFeedsItsValue()
{
    mixvera::core::EventBus bus;
    DataSourceService service(bus);
    DataSource source;
    source.name = "studio";
    source.kind = DataSourceKind::Literal;
    source.source = "Studio A";
    source.intervalMs = 250;
    service.setSources({source});
    service.refreshAll();

    QCOMPARE(service.values().value(QStringLiteral("studio")), QStringLiteral("Studio A"));
    QVERIFY(service.staleNames().isEmpty());
    QVERIFY(service.errorFor(QStringLiteral("studio")).isEmpty());
}

void DataSourceTest::fileSourceTrimsTrailingNewline()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeFile(dir, "temp.txt", "21.5\n");
    QVERIFY(!path.isEmpty());

    mixvera::core::EventBus bus;
    DataSourceService service(bus);
    DataSource source;
    source.name = "temp";
    source.kind = DataSourceKind::File;
    source.source = path.toStdString();
    service.setSources({source});
    service.refreshAll();
    QCOMPARE(service.values().value(QStringLiteral("temp")), QStringLiteral("21.5"));
}

void DataSourceTest::missingFileKeepsTheLastValueAndFlagsStale()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeFile(dir, "score.txt", "3");
    QVERIFY(!path.isEmpty());

    mixvera::core::EventBus bus;
    DataSourceService service(bus);
    DataSource source;
    source.name = "score";
    source.kind = DataSourceKind::File;
    source.source = path.toStdString();
    service.setSources({source});
    service.refreshAll();
    QCOMPARE(service.values().value(QStringLiteral("score")), QStringLiteral("3"));

    // The file disappears: the value stays on screen and is marked stale.
    QVERIFY(QFile::remove(path));
    service.refreshAll();
    QCOMPARE(service.values().value(QStringLiteral("score")), QStringLiteral("3"));
    QVERIFY(service.staleNames().contains(QStringLiteral("score")));
    QVERIFY(!service.errorFor(QStringLiteral("score")).isEmpty());

    // It recovers on its own once the file is back.
    writeFile(dir, "score.txt", "4");
    service.refreshAll();
    QCOMPARE(service.values().value(QStringLiteral("score")), QStringLiteral("4"));
    QVERIFY(service.staleNames().isEmpty());
}

void DataSourceTest::intervalIsClampedToTheMinimum()
{
    mixvera::core::EventBus bus;
    DataSourceService service(bus);
    DataSource source;
    source.name = "fast";
    source.kind = DataSourceKind::Literal;
    source.source = "1";
    // A 10 ms poll of a real endpoint would be a denial of service.
    source.intervalMs = 10;
    service.setSources({source});
    QCOMPARE(service.sources().first().intervalMs, DataSourceService::kMinimumIntervalMs);
}

void DataSourceTest::bindingTableReachesTheRenderer()
{
    mixvera::ui::setBoundValues({{QStringLiteral("temp"), QStringLiteral("21.5")}});
    QCOMPARE(mixvera::ui::expandBound(QStringLiteral("Now {{temp}} °C")),
        QStringLiteral("Now 21.5 °C"));
    QVERIFY(mixvera::ui::boundValues().contains(QStringLiteral("temp")));
    mixvera::ui::setBoundValues({});
    QCOMPARE(mixvera::ui::expandBound(QStringLiteral("Now {{temp}} °C")),
        QStringLiteral("Now {{temp}} °C"));
}

QTEST_GUILESS_MAIN(DataSourceTest)
#include "test_data_sources.moc"
