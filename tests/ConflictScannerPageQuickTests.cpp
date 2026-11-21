#include <QtQuickTest/quicktest.h>

#include <QQuickStyle>

class ConflictScannerPageTestSetup final : public QObject {
    Q_OBJECT

  public slots:
    void applicationAvailable() { QQuickStyle::setStyle(QStringLiteral("Basic")); }
};

QUICK_TEST_MAIN_WITH_SETUP(conflict_scanner_page, ConflictScannerPageTestSetup)

#include "ConflictScannerPageQuickTests.moc"
