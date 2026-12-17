// The calculator's sums, checked off the phone by the store pipeline
// (ctest runs it after the first of the two builds).
#include <QCoreApplication>
#include <QFile>
#include <QJSEngine>

#include <cmath>
#include <cstdio>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QFile f(QStringLiteral(ENGINE_JS));
    if (!f.open(QIODevice::ReadOnly)) {
        std::fprintf(stderr, "cannot read %s\n", ENGINE_JS);
        return 1;
    }
    // ".pragma library" is a QML directive, not JavaScript.
    QString source = QString::fromUtf8(f.readAll()).replace(QStringLiteral(".pragma library"), QString());
    QJSEngine js;
    const QJSValue loaded = js.evaluate(source, QStringLiteral(ENGINE_JS));
    if (loaded.isError()) {
        std::fprintf(stderr, "%s\n", qPrintable(loaded.toString()));
        return 1;
    }
    const struct { const char *sum; double want; } cases[] = {
        {"1+2", 3}, {"2+3×4", 14}, {"10÷4", 2.5}, {"7−10", -3}, {"−5+2", -3},
        {"50%", 0.5}, {"200×10%", 20}, {"1.5×2", 3}, {"3+", 3}, {"8÷2×3", 12},
    };
    int failed = 0;
    for (const auto &c : cases) {
        const double got = js.globalObject().property("evaluate").call({QString::fromUtf8(c.sum)}).toNumber();
        if (std::fabs(got - c.want) > 1e-9) {
            std::fprintf(stderr, "%s gave %g, want %g\n", c.sum, got, c.want);
            ++failed;
        }
    }
    if (!std::isnan(js.globalObject().property("evaluate").call({QString()}).toNumber())) {
        std::fprintf(stderr, "an empty sum should give no answer\n");
        ++failed;
    }
    std::printf("%d of %zu sums right\n", int(std::size(cases)) - failed, std::size(cases));
    return failed == 0 ? 0 : 1;
}
