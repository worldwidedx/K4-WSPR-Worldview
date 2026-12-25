#pragma once

#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTimer>
#include <QtGui/QHideEvent>
#include <QtGui/QShowEvent>
#include <QtNetwork/QLocalSocket>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>
#include "passwordkeys.h"

// Keep the app's login separate from station settings and the stock Globe UI.
// The service reports whether a password is saved, never its value or digest.
class WsprPasswordPage final : public QWidget
{
public:
    explicit WsprPasswordPage(QWidget *parent) : QWidget(parent)
    {
        setObjectName("k4PasswordPage");
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(6);
        auto *header = new QHBoxLayout;
        auto *title = label("K4 remote password","k4PasswordTitle");
        title->setStyleSheet("font:bold 22px sans-serif;");
        header->addWidget(title);
        header->addStretch();
        state = label("","k4PasswordState");
        header->addWidget(state);
        layout->addLayout(header);
        auto *help = label("Use your Globe password. WSPR saves its own login across reboots.","");
        help->setWordWrap(true);
        layout->addWidget(help);

        auto *field = new QHBoxLayout;
        password = new QLineEdit(this);
        password->setObjectName("k4PasswordInput");
        password->setEchoMode(QLineEdit::Password);
        password->setInputMethodHints(Qt::ImhHiddenText | Qt::ImhSensitiveData |
                                      Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
        password->setContextMenuPolicy(Qt::NoContextMenu);
        password->setDragEnabled(false);
        field->addWidget(password,1);
        eye=addEye(field,password);
        password->setMinimumHeight(44);
        eye->setFixedHeight(58);
        clear = button("Clear","k4PasswordClear");
        clear->setFixedHeight(58);
        field->addWidget(clear);
        layout->addLayout(field);
        connect(clear,&QPushButton::clicked,this,[this] { resetField(); });
        connect(password,&QLineEdit::textChanged,this,[this] { updateActions(); });
        connect(password,&QLineEdit::returnPressed,this,[this] { savePassword(); });

        keyboard = new PasswordKeys(password);
        layout->addWidget(keyboard);

        status = label("","k4PasswordStatus");
        status->setWordWrap(true);
        status->setMinimumHeight(42);
        layout->addWidget(status);
        layout->addStretch();
        auto *actions = new QHBoxLayout;
        save = button("Save","k4PasswordSave");
        retry = button("Retry","k4PasswordRetry");
        forget = button("Forget","k4PasswordForget");
        confirm = button("Forget Password","k4PasswordConfirm");
        keep = button("Keep Password","k4PasswordKeep");
        confirm->setStyleSheet("background:#8e382c;border-color:#f39379;color:white;");
        keep->setStyleSheet("background:#22536c;border-color:#79dccc;");
        // A second tap at the Forget position retains the login.
        actions->addWidget(save);
        actions->addWidget(retry);
        actions->addWidget(confirm);
        actions->addStretch();
        actions->addWidget(forget);
        actions->addWidget(keep);
        layout->addLayout(actions);
        connect(save,&QPushButton::clicked,this,[this] { savePassword(); });
        connect(retry,&QPushButton::clicked,this,[this] { request("status"); });
        connect(forget,&QPushButton::clicked,this,[this] {
            resetField();
            confirming = true;
            status->setText("Forget the WSPR login on this K4? The Globe password will stay unchanged.");
            updateActions();
        });
        connect(keep,&QPushButton::clicked,this,[this] { request("status"); });
        connect(confirm,&QPushButton::clicked,this,[this] { request("forget"); });
        updateActions();
    }

protected:
    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        if (!socket) request("status");
    }

    void hideEvent(QHideEvent *event) override
    {
        resetField();
        keyboard->findChild<QPushButton*>("k4PasswordCaps")->setChecked(false);
        keyboard->findChild<QPushButton*>("k4PasswordSymbols")->setChecked(false);
        confirming = false;
        QWidget::hideEvent(event);
    }

private:
    QLabel *label(const QString &text,const QString &name)
    {
        auto *l = new QLabel(text,this);
        l->setObjectName(name);
        l->setTextFormat(Qt::PlainText);
        return l;
    }

    QPushButton *button(const QString &text,const QString &name)
    {
        auto *b = new QPushButton(text,this);
        b->setObjectName(name);
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    }

    static QIcon eyeIcon(bool revealed) {
        QPixmap image(30,24); image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        QColor color(revealed?"#68d6ff":"#edf3f9");
        painter.setPen(QPen(color,2.2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        QPainterPath lid;
        lid.moveTo(2,12);
        lid.cubicTo(9,1,21,1,28,12);
        lid.cubicTo(21,23,9,23,2,12);
        painter.drawPath(lid);
        painter.drawEllipse(QPointF(15,12),3.6,3.6);
        if(revealed)painter.drawLine(5,2,25,22);
        painter.end();
        return QIcon(image);
    }
    static QPushButton *addEye(QBoxLayout *row,QLineEdit *entry) {
        entry->setContextMenuPolicy(Qt::NoContextMenu);
        entry->setDragEnabled(false);
        auto eye=new QPushButton;
        eye->setObjectName("passwordVisibility");
        eye->setCheckable(true);eye->setAutoDefault(false);
        eye->setFocusPolicy(Qt::NoFocus);
        eye->setIconSize(QSize(30,24));eye->setFixedWidth(116);
        row->addWidget(eye);
        auto timeout=new QTimer(eye);
        timeout->setSingleShot(true);timeout->setInterval(20000);
        auto toggle=[=](bool visible){
            entry->setEchoMode(visible?QLineEdit::Normal:QLineEdit::Password);
            entry->setInputMethodHints(entry->inputMethodHints()|Qt::ImhSensitiveData|Qt::ImhNoPredictiveText|Qt::ImhNoAutoUppercase);
            eye->setText(visible?"Hide":"Show");
            eye->setAccessibleName(visible?"Hide password":"Show password");
            eye->setIcon(eyeIcon(visible));
            if(visible)timeout->start();else timeout->stop();
        };
        toggle(false);
        connect(eye,&QPushButton::toggled,entry,toggle);
        connect(eye,&QPushButton::clicked,entry,[=]{entry->setFocus();});
        connect(timeout,&QTimer::timeout,eye,[=]{eye->setChecked(false);});
        connect(entry,&QLineEdit::textChanged,eye,[=](const QString &text){
            if(text.isEmpty())eye->setChecked(false);
            else if(eye->isChecked())timeout->start();
        });
        return eye;
    }

    void resetField()
    {
        // setText also drops the edit history.
        eye->setChecked(false);
        password->setText(QString());
    }

    void updateActions()
    {
        const bool editable = available && !socket && !confirming;
        password->setEnabled(editable);
        eye->setEnabled(editable);
        clear->setEnabled(editable && !password->text().isEmpty());
        keyboard->setEnabled(editable);
        save->setVisible(!confirming && available);
        save->setText(saved ? "Replace Password" : "Save Password");
        save->setEnabled(editable && !password->text().isEmpty());
        retry->setVisible(!available && !socket);
        forget->setVisible(!confirming && available && saved);
        forget->setEnabled(editable);
        confirm->setVisible(confirming);
        keep->setVisible(confirming);
    }

    void savePassword()
    {
        if (!save->isEnabled() || socket || confirming) return;
        QByteArray entered = password->text().toUtf8();
        if (entered.isEmpty()) return;
        const auto digest = QCryptographicHash::hash(entered,QCryptographicHash::Sha384).toHex();
        entered.fill(0);
        resetField();
        request("save",digest);
    }

    void request(const QString &op,const QByteArray &digest={})
    {
        if (socket) return;
        confirming = false;
        auto *client = socket = new QLocalSocket(this);
        client->setReadBufferSize(4096);
        if (op=="status") {
            state->setText("Checking…");
            status->clear();
        } else {
            status->setText(op=="save" ? "Saving…" : "Forgetting…");
        }
        updateActions();
        connect(client,&QLocalSocket::connected,this,[this,op,digest] {
            QJsonObject body{{"op",op}};
            if (op=="save") body.insert("digest",QString::fromLatin1(digest));
            const auto data = QJsonDocument(body).toJson(QJsonDocument::Compact)+'\n';
            if (socket->write(data)!=data.size()) finish({});
        });
        connect(client,&QLocalSocket::readyRead,this,[this] {
            if (socket->canReadLine()) finish(QJsonDocument::fromJson(socket->readLine()).object());
            else if (socket->bytesAvailable()>=socket->readBufferSize()) finish({});
        });
        connect(client,&QLocalSocket::disconnected,this,[this] {
            finish(QJsonDocument::fromJson(socket->readLine()).object());
        });
#if QT_VERSION >= QT_VERSION_CHECK(5,15,0)
        connect(client,&QLocalSocket::errorOccurred,this,
#else
        connect(client,static_cast<void (QLocalSocket::*)(QLocalSocket::LocalSocketError)>(
                    &QLocalSocket::error),this,
#endif
                [this](QLocalSocket::LocalSocketError error) {
            if (error!=QLocalSocket::PeerClosedError) finish({});
        });
        QTimer::singleShot(5000,client,[this,client] { if (socket==client) finish({}); });
        client->connectToServer(qEnvironmentVariable("K4_WSPR_AUTH_SOCKET","/run/k4-wspr/auth.sock"));
    }

    void finish(const QJsonObject &reply)
    {
        if (!socket) return;
        disconnect(socket,nullptr,this,nullptr);
        socket->abort();
        socket->deleteLater();
        socket = nullptr;
        available = reply.value("ok").isBool() && reply.value("saved").isBool();
        saved = available && reply.value("saved").toBool();
        bool fallback=available && !saved && reply.value("fallback").toBool();
        state->setText(!available ? "Unavailable" : saved ? "Saved" : fallback ? "Using FT8 login" : "Not saved");
        state->setStyleSheet(saved ? "color:#78dfbc;font-weight:bold;" : "color:#ffd08d;");
        password->setPlaceholderText(saved ? "Enter a replacement password" : "Enter password");
        status->setText(fallback ? "Using the saved FT8 login. Save here to use a separate WSPR login."
                                  : available ? reply.value("text").toString()
                                  : "Password service unavailable. Tap Retry to check the saved login.");
        status->setStyleSheet(reply.value("ok").toBool() ? "" : "color:#ffb69a;");
        updateActions();
        if (available && isVisible()) password->setFocus(Qt::OtherFocusReason);
    }

    QLabel *state,*status;
    QLineEdit *password;
    QWidget *keyboard;
    QPushButton *clear,*save,*retry,*forget,*confirm,*keep,*eye;
    QLocalSocket *socket = nullptr;
    bool available=false,saved=false,confirming=false;
};
