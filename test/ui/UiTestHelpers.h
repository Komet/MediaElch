#pragma once

#include "third_party/catch2/catch.hpp"

#include <QAbstractItemView>
#include <QLineEdit>
#include <QTest>

namespace test {

template<typename T>
T* requireChild(QObject& parent, const char* name)
{
    INFO("Required control: " << name);
    auto* child = parent.findChild<T*>(name);
    REQUIRE(child);
    return child;
}

inline void replaceText(QLineEdit& editor, const char* text)
{
    QTest::mouseClick(&editor, Qt::LeftButton);
    QTest::keyClick(&editor, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(&editor, text);
    REQUIRE(editor.text() == QLatin1String(text));
}

inline void selectIndex(QAbstractItemView& view, const QModelIndex& index)
{
    view.scrollTo(index);
    const auto cell = view.visualRect(index).intersected(view.viewport()->rect());
    REQUIRE(cell.isValid());
    REQUIRE(view.indexAt(cell.center()) == index);
    QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, cell.center());
    REQUIRE(view.currentIndex() == index);
}

inline void waitForText(QLineEdit& editor, const QString& expected)
{
    const bool matched = QTest::qWaitFor([&]() { return editor.text() == expected; }, 3000);
    INFO("Editor displays " << editor.text().toStdString());
    REQUIRE(matched);
}

} // namespace test
