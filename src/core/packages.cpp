#include "packages.h"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

using namespace Qt::StringLiterals;

Packages::Packages(const QString &program, QObject *parent)
    : QObject(parent)
    , m_program(QStandardPaths::findExecutable(program))
{
}

Packages::~Packages()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(1000);
    }
}

Packages::Package Packages::of(const QString &file)
{
    if (file.isEmpty() || m_program.isEmpty()) {
        return {};
    }
    const auto known = m_known.constFind(file);
    if (known != m_known.cend()) {
        return *known;
    }
    m_known.insert(file, {});
    // rpm says something else about those that are not there, such as what a sandbox has inside.
    if (QFileInfo::exists(file)) {
        if (m_wanted.isEmpty() && !m_process) {
            QTimer::singleShot(0, this, qOverload<>(&Packages::ask)); // all that are asked for in a row, at once
        }
        m_wanted << file;
    }
    return {};
}

void Packages::ask()
{
    if (!m_wanted.isEmpty()) {
        m_batches << std::exchange(m_wanted, {});
    }
    if (!m_batches.isEmpty()) {
        ask(m_batches.takeFirst());
    }
}

void Packages::ask(const QStringList &files)
{
    m_process = new QProcess(this);
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"LC_ALL"_s, u"C.UTF-8"_s);
    m_process->setProcessEnvironment(environment);
    m_process->setProgram(m_program);
    m_process->setArguments(QStringList{u"-qf"_s, u"--qf"_s, uR"(%{VENDOR}\t%{SUMMARY}\n)"_s} + files);
    const auto finish = [this, files] {
        const QStringList lines = QString::fromUtf8(m_process->readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts);
        // A line for each file, unless one is in several packages. Then, which is which?
        if (files.size() > 1 && !lines.isEmpty() && lines.size() != files.size()) {
            const qsizetype half = files.size() / 2;
            m_batches = QList<QStringList>{files.first(half), files.sliced(half)} + m_batches;
        } else {
            for (qsizetype i = 0; i < std::min(files.size(), lines.size()); ++i) {
                // "file … is not owned by any package" has no tab.
                const QStringList parts = lines[i].split(u'\t');
                if (parts.size() == 2) {
                    m_known.insert(files[i], {parts[0] == "(none)"_L1 ? QString() : parts[0], parts[1]});
                }
            }
        }
        m_process->deleteLater();
        m_process = nullptr;
        if (m_batches.isEmpty() && m_wanted.isEmpty()) {
            Q_EMIT changed();
        } else {
            ask();
        }
    };
    connect(m_process, &QProcess::finished, this, finish);
    connect(m_process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finish();
        }
    });
    m_process->start(QIODevice::ReadOnly);
}
