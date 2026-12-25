#pragma once
#include <QGuiApplication>
#include <QScreen>
namespace wspr {
inline bool independentOutput(QString name,QRect panel,QRect monitor){
    return (name.startsWith("HDMI") || name.startsWith("DP-")) &&
        panel.size()==QSize(1024,600) && monitor.isValid() && !panel.intersects(monitor);
}
inline QScreen *externalScreen(){
    QRect panel;
    for(auto s:QGuiApplication::screens())
        if(s->name().startsWith("eDP"))panel=s->geometry();
    for(auto s:QGuiApplication::screens())
        if(independentOutput(s->name(),panel,s->geometry()))return s;
    return nullptr;
}
}
