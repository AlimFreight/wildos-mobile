// wild-apps: installs, updates, removes and runs Wild OS platform apps
// (docs/platform.md). Everything happens as the person using the phone, in
// their own home, so nothing needs an administrator.
//
//   wild-apps refresh                    fetch and check every repository's index
//   wild-apps available                  apps the repositories offer
//   wild-apps list                       installed apps with their sizes
//   wild-apps install ID | update ID     from the repositories
//   wild-apps install-file FILE.wapp     a signed bundle (FILE.wapp.sig beside it)
//   wild-apps remove ID [--purge]        --purge also deletes the app's data
//   wild-apps rollback ID                back to the version before the last update
//   wild-apps run [--background] ID [--arg A]... [-- COMMAND...]
//                                        start the app (or its receiver) in its sandbox
//   wild-apps launch ID                  the same, in its own app-wild-ID-N.scope
//   wild-apps background [--list | --start-all | ID on | ID off]
//                                        background receivers, for Settings and at login
//   wild-apps share-targets [MIME...]    apps that take shares of these types
//   wild-apps share ID FILE... [--text T]  hand files to an app and open it
//   wild-apps grants ID [--remove PATH]  folders the person gave the app for good
//   wild-apps verify FILE.wapp           check a bundle's signature against the roots
//   wild-apps repo list | inspect URL | add URL | remove NAME
//                                        sources the person adds (docs/custom-repos.md)
//
// --json prints one JSON object per line ({"event": ...}) for the Store.
//
// In safe mode (Restart held in the power menu, for one start) nothing
// from the Store runs: run, launch and the receivers at login refuse.

#include "common.h"
#include "installer.h"
#include "lifecycle.h"
#include "repos.h"
#include "sandbox.h"
#include "sources.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QStandardPaths>

#include <cstdio>

static void printJson(const QJsonValue &v)
{
    const QByteArray out = v.isArray() ? QJsonDocument(v.toArray()).toJson(QJsonDocument::Indented)
                                       : QJsonDocument(v.toObject()).toJson(QJsonDocument::Indented);
    std::fwrite(out.constData(), 1, size_t(out.size()), stdout);
}

// The shell turns the token from the power menu into the runtime file as
// it starts; either one means this start is in safe mode.
static bool safeMode()
{
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    return QFile::exists(runtime + "/wildos/safe-mode") || QFile::exists(config + "/wildos/safe-mode-next");
}

static void usage()
{
    std::fputs("usage: wild-apps [--json] refresh|available|list|install|install-file|update|remove|rollback|run|verify|repo ...\n",
               stderr);
    std::exit(2);
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName("wild-apps");
    app.setOrganizationName("wildos");

    QStringList args = app.arguments().mid(1);
    if (args.removeAll("--json") > 0) {
        setJsonOutput(true);
    }
    if (args.isEmpty()) {
        usage();
    }
    const QString cmd = args.takeFirst();
    const QString target = args.value(0);

    if (cmd == u"refresh") {
        QStringList errors;
        const bool ok = Repos::refresh(&errors);
        for (const QString &e : errors) {
            if (jsonOutput()) {
                emitEvent("warning", {{"message", e}});
            } else {
                std::fprintf(stderr, "wild-apps: %s\n", qPrintable(e));
            }
        }
        emitEvent(ok ? "done" : "error", {{"message", errors.join("; ")}});
        return ok ? 0 : 1;
    }
    if (cmd == u"repo") {
        return Sources::run(args);
    }
    if (cmd == u"available") {
        printJson(Repos::available());
        return 0;
    }
    if (cmd == u"list") {
        printJson(Installer::installed());
        return 0;
    }
    if ((cmd == u"install" || cmd == u"update") && validAppId(target)) {
        Installer::install(target);
        return 0;
    }
    if (cmd == u"install-file" && !target.isEmpty()) {
        Installer::installFile(target);
        return 0;
    }
    if (cmd == u"remove" && validAppId(target)) {
        Installer::remove(target, args.contains("--purge"));
        return 0;
    }
    if (cmd == u"rollback" && validAppId(target)) {
        Installer::rollback(target);
        return 0;
    }
    if ((cmd == u"run" || cmd == u"launch" || (cmd == u"background" && target == u"--start-all")) && safeMode()) {
        std::fputs("wild-apps: safe mode, apps from the Store stay off until the next restart\n", stderr);
        return 1;
    }
    if (cmd == u"run") {
        // run [--background] ID [--arg A]... [-- COMMAND...]
        const int dash = args.indexOf("--");
        QStringList opts = dash >= 0 ? args.mid(0, dash) : args;
        const bool background = opts.removeAll("--background") > 0;
        const QString id = opts.value(0);
        if (!validAppId(id)) {
            usage();
        }
        QStringList extra;
        for (int i = 1; i + 1 < opts.size(); i += 2) {
            if (opts.at(i) == u"--arg") {
                extra << opts.at(i + 1);
            }
        }
        return Sandbox::run(id, dash >= 0 ? args.mid(dash + 1) : QStringList(), background, extra);
    }
    if (cmd == u"launch" && validAppId(target)) {
        return Lifecycle::launch(target) ? 0 : 1;
    }
    if (cmd == u"background") {
        if (target == u"--start-all") {
            Lifecycle::startAllReceivers();
            return 0;
        }
        if (target == u"--list" || target.isEmpty()) {
            printJson(Lifecycle::backgroundList());
            return 0;
        }
        if (validAppId(target) && (args.value(1) == u"on" || args.value(1) == u"off")) {
            Lifecycle::setBackground(target, args.value(1) == u"on");
            return 0;
        }
        usage();
    }
    if (cmd == u"share-targets") {
        printJson(Lifecycle::shareTargets(args));
        return 0;
    }
    if (cmd == u"share" && validAppId(target)) {
        QStringList files = args.mid(1);
        QString text;
        if (const int t = files.indexOf("--text"); t >= 0) {
            text = files.value(t + 1);
            files.remove(t, qMin<qsizetype>(2, files.size() - t));
        }
        const QString dir = Lifecycle::share(target, files, text);
        emitEvent("done", {{"id", target}, {"folder", dir}});
        return 0;
    }
    if (cmd == u"grants" && validAppId(target)) {
        if (args.value(1) == u"--remove" && !args.value(2).isEmpty()) {
            Lifecycle::removeGrant(target, args.value(2));
        }
        printJson(QJsonArray::fromStringList(Lifecycle::grants(target)));
        return 0;
    }
    if (cmd == u"verify" && !target.isEmpty()) {
        QString title;
        if (const QString e = Installer::checkFile(target, &title); !e.isEmpty()) {
            fail(e);
        }
        std::printf("signed for %s\n", qPrintable(title));
        return 0;
    }
    usage();
}
