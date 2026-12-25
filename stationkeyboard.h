#pragma once
#include <QLineEdit>
#include <QBoxLayout>
#include <QPushButton>
namespace wspr {
// Same physical layout, stretches and key spacing as K4-FT8.
inline void stationKeyboard(QWidget *keyboard,QLineEdit *input){
    auto area=new QWidget(keyboard);
    area->setGeometry(32,164,960,304);
    auto rows=new QVBoxLayout(area);
    rows->setContentsMargins(0,0,0,0);rows->setSpacing(6);
    for(QString chars:QStringList{"1234567890","QWERTYUIOP","ASDFGHJKL/","ZXCVBNM"}){
        auto line=new QHBoxLayout;line->setSpacing(5);rows->addLayout(line);
        auto add=[&](QString text,int stretch){
            auto b=new QPushButton(text,area);
            b->setFocusPolicy(Qt::NoFocus);
            b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
            line->addWidget(b,stretch);
            QObject::connect(b,&QPushButton::clicked,input,[input,text]{
                if(text=="Backspace")input->backspace();else input->insert(text);
            });
        };
        for(QChar ch:chars)add(QString(ch),1);
        if(chars.size()==7)add("Backspace",3);
    }
}
}
