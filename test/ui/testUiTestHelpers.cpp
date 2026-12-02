#include "test/ui/UiTestHelpers.h"

#include <QTimer>

TEST_CASE("Text waits tolerate intermediate updates", "[ui][helpers]")
{
    QLineEdit editor;
    SECTION("An intermediate update has already arrived")
    {
        editor.setText("Intermediate");
    }
    SECTION("An intermediate update arrives while waiting")
    {
        QTimer::singleShot(0, &editor, [&]() { editor.setText("Intermediate"); });
    }
    QTimer::singleShot(100, &editor, [&]() { editor.setText("Expected"); });

    test::waitForText(editor, "Expected");
    CHECK(editor.text() == "Expected");
}
