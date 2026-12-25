#pragma once
#include <QPointer>
#include <QVariant>
#include <QPushButton>
#include <QStylePainter>
#include <QStyleOptionButton>

// Shared by both plugins. Keep in sync with K4-FT8's ActionButton.
// The generic QPushButton font is oversized on the physical Fn tray.
namespace wspr {
class ActionButton : public QPushButton
{
public:
    ActionButton(const QString &label, QWidget *factoryKey, QWidget *parent)
        : QPushButton(label, parent), factoryKey(factoryKey)
    {
        setFont(factoryKey->font());
        setStyleSheet(factoryKey->styleSheet());
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        if (!factoryKey) {
            QPushButton::paintEvent(event);
            return;
        }
        // KUI paints the button face first, then draws the tap label with its own font.
        QStyleOptionButton face;
        initStyleOption(&face);
        face.text.clear();
        QStylePainter painter(this);
        painter.drawControl(QStyle::CE_PushButton, face);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(factoryKey->property("actionColor").value<QColor>());
        QFont actionFont = factoryKey->property("actionFont").value<QFont>();
        // The factory label inherits its weight from the button it is painted on.
        actionFont.setWeight(actionFont.resolve(factoryKey->font()).weight());
        if (QFontMetrics(actionFont).horizontalAdvance(text())>width()-6) {
            const int px=QFontInfo(actionFont).pixelSize();
            actionFont.setPixelSize(qMax(12,px*(width()-6)/QFontMetrics(actionFont).horizontalAdvance(text())));
        }
        painter.setFont(actionFont);
        const int alignment = Qt::AlignCenter | Qt::TextSingleLine | Qt::TextDontClip;
        painter.drawText(rect(), alignment, text());
    }

private:
    QPointer<QWidget> factoryKey;
};

}
