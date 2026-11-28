#include <QApplication>
#include <QMessageBox>
#include <QString>

#include "core/Library.h"
#include "ui/MainWindow.h"

int main(int argc, char* argv[]) {
    // Il bundle a file unico passa la cartella di estrazione dei file interni.
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg.startsWith(QStringLiteral("--appdir="))) {
            QString value = arg.mid(9);
            if (value.size() >= 2 && value.startsWith('"') && value.endsWith('"'))
                value = value.mid(1, value.size() - 2);
            qputenv("SOUNDFONTMIDIPERFORMER_APP_DIR", value.toUtf8());
        }
    }

    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling, true);
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("SoundfontMidiPerformer"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));
    app.setOrganizationName(QStringLiteral("SoundfontMidiPerformer"));

    try {
        sint::MainWindow window;
        window.show();
        return app.exec();
    } catch (const std::exception& e) {
        sint::logMessage(std::string("Errore fatale: ") + e.what());
        QMessageBox::critical(nullptr, QStringLiteral("SoundfontMidiPerformer"),
                              QStringLiteral("Errore fatale durante l'avvio: ") +
                                  QString::fromUtf8(e.what()));
        return 1;
    }
}
