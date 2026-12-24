// Prints a snapshot of this computer, to compare it with other tools:
//   build/bin/sampledump [seconds] [details]

#include "appcatalog.h"
#include "detailsmodel.h"
#include "packages.h"
#include "performance.h"
#include "processmodel.h"
#include "sampler.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QTextStream>

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    const int rounds = argc > 1 ? atoi(argv[1]) : 2;
    SystemCatalog catalog;
    ProcessModel model(&catalog);
    Packages packages;
    DetailsModel details(&catalog, &packages);
    const bool onlyDetails = argc > 2;
    Performance performance;
    Sampler sampler;
    int seen = 0;
    QObject::connect(&sampler, &Sampler::sampled, &app, [&](const SnapshotPtr &snapshot) {
        QElapsedTimer clock;
        clock.start();
        model.setSnapshot(snapshot);
        details.setSnapshot(snapshot);
        performance.setSnapshot(snapshot);
        QTextStream out(stdout);
        if (++seen < rounds) {
            return;
        }
        for (int i = 0; onlyDetails && i < details.rowCount(); ++i) {
            QStringList cells;
            for (int column = DetailsModel::Name; column <= DetailsModel::Description; ++column) {
                cells << details.index(i).data(int(DetailsModel::ColumnRole) + column).toString();
            }
            out << cells.join(u'\t') << '\n';
        }
        if (onlyDetails) {
            out.flush();
            app.quit();
            return;
        }
        for (int i = 0; i < model.rowCount(); ++i) {
            const QModelIndex index = model.index(i);
            const auto text = [&](int role) {
                return index.data(role).toString();
            };
            out << (index.data(ProcessModel::KindRole).toInt() == ProcessModel::SectionRow ? "== " : "   ") << text(ProcessModel::NameRole) << " ("
                << text(ProcessModel::CountRole) << ") | " << text(ProcessModel::CpuRole) << " | " << text(ProcessModel::MemoryRole) << " | "
                << text(ProcessModel::DiskRole) << " | " << text(ProcessModel::NetworkRole) << " | " << text(ProcessModel::GpuRole) << ' '
                << text(ProcessModel::GpuEngineRole) << ' ' << text(ProcessModel::GpuMemoryRole) << " | " << text(ProcessModel::IconRole) << '\n';
        }
        for (const Resource *resource : performance.resources()) {
            out << "\n#### " << resource->summary.join(QStringLiteral(" / ")) << '\n' << resource->toText();
        }
        out << "\nmodel: " << clock.nsecsElapsed() / 1000 << " us\n";
        out.flush();
        app.quit();
    });
    sampler.start();
    return app.exec();
}
