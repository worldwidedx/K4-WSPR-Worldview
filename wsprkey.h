#pragma once
#include "fnapp.h"
#include <QFileInfo>
#include <QPluginLoader>
#include <QStylePainter>
#include <QStyleOptionButton>
#include <QPushButton>
#include <QPointer>
#include <QElapsedTimer>
#include <QTimer>
#include <functional>

namespace wspr {
// Same Fn face and release handling as the K4-Phase / IQ key.
class WsprKey final:public QPushButton{
    const QRect safe{22,36,980,540};
    QElapsedTimer press;
    QTimer timer;
    bool held=false;
    void paintEvent(QPaintEvent*)override{
        QStyleOptionButton face;initStyleOption(&face);face.text.clear();
        QStylePainter p(this);p.drawControl(QStyle::CE_PushButton,face);
        auto draw=[&](QRect r,QString text,QColor color,int size){
            QFont f=font();f.setBold(true);f.setPixelSize(size);
            while(f.pixelSize()>8 && (QFontMetrics(f).horizontalAdvance(text)>r.width()-6 ||
                 QFontMetrics(f).height()>r.height()))f.setPixelSize(f.pixelSize()-1);
            p.setFont(f);p.setPen(color);p.drawText(r,Qt::AlignCenter,text);
        };
        int split=height()*54/100;
        draw(QRect(0,1,width(),split-1),"WSPR",Qt::white,19);
        if(world)draw(QRect(0,split,width(),height()-split-1),"WorldView",QColor("#ffdf38"),17);
    }
    void fit(){
        if(!parentWidget()||window()->size()!=QSize(1024,600))return;
        QRect bounds(parentWidget()->mapFrom(window(),safe.topLeft()),safe.size());
        auto clipped=geometry().intersected(bounds);
        if(clipped.isValid()&&clipped!=geometry())setGeometry(clipped);
    }
    void hideEvent(QHideEvent *e)override{timer.stop();setDown(false);QPushButton::hideEvent(e);}
    void showEvent(QShowEvent*)override{fit();}
    void resizeEvent(QResizeEvent*)override{fit();}
    void moveEvent(QMoveEvent*)override{fit();}
public:
    QPointer<QPushButton> world;
    std::function<void()> openWspr;
    explicit WsprKey(QWidget *key,QWidget *row):QPushButton(row){
        setFont(key->font());setStyleSheet(key->styleSheet());setFocusPolicy(Qt::NoFocus);
        setAccessibleName("WSPR");
        setAccessibleDescription("Hold for WorldView");
        timer.setTimerType(Qt::PreciseTimer);
        timer.setSingleShot(true);
        connect(this,&QPushButton::pressed,this,[this]{held=false;press.start();timer.start(600);});
        connect(this,&QPushButton::released,this,[this]{timer.stop();});
        connect(&timer,&QTimer::timeout,this,[this]{
            if(isVisible()&&isDown()&&world){held=true;world->click();}
        });
        connect(this,&QPushButton::clicked,this,[this]{
            if(held)return;
            if(world&&press.isValid()&&press.elapsed()>=600)world->click();
            else openWspr();
        });
    }
    void attachWorld(QWidget *fn,QWidget *row,QWidget *key,int slot,const QString &path){
        auto loader=new QPluginLoader(path,this);
        if(auto app=qobject_cast<K4FnApp*>(loader->instance())){
            world=qobject_cast<QPushButton*>(app->createButton(fn,row,key,slot));
            if(world)world->hide();
        }
        if(!world)qWarning("WorldView unavailable: %s",qPrintable(loader->errorString()));
    }
};
}
