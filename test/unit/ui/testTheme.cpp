#include "test/test_helpers.h"

#include <QApplication>
#include <QFile>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QWidget>

TEST_CASE("Plain text fields follow the selected theme", "[ui][theme]")
{
    for (const QString& theme : {QStringLiteral("dark"), QStringLiteral("light")}) {
        CAPTURE(theme);
        QFile stylesheet(QStringLiteral(":/src/ui/%1.css").arg(theme));
        REQUIRE(stylesheet.open(QIODevice::ReadOnly));

        QWidget central;
        central.setObjectName("centralWidget");
        QLineEdit lineEdit(&central);
        QPlainTextEdit plainTextEdit(&central);
        QPushButton primary(&central);
        QPushButton warning(&central);
        warning.setProperty("buttonstyle", "warning");
        central.setStyleSheet(QString::fromUtf8(stylesheet.readAll()));
        central.show();
        QApplication::processEvents();

        CHECK(plainTextEdit.palette().color(QPalette::Base)
              == QColor(theme == QLatin1String("dark") ? "#22272a" : "#fcfcfc"));
        CHECK(plainTextEdit.palette().color(QPalette::Text)
              == QColor(theme == QLatin1String("dark") ? "#EBEBEB" : "#31363b"));
        CHECK(plainTextEdit.palette().color(QPalette::Base) == lineEdit.palette().color(QPalette::Base));
        CHECK(plainTextEdit.palette().color(QPalette::Text) == lineEdit.palette().color(QPalette::Text));
        CHECK(primary.palette().color(QPalette::ButtonText) == QColor("#ffffff"));
        CHECK(warning.palette().color(QPalette::ButtonText) == QColor("#31363b"));

        plainTextEdit.setDisabled(true);
        lineEdit.setDisabled(true);
        QApplication::processEvents();
        CHECK(plainTextEdit.palette().color(QPalette::Disabled, QPalette::Text)
              == lineEdit.palette().color(QPalette::Disabled, QPalette::Text));
    }
}
