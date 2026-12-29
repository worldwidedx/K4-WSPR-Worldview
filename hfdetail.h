#pragma once
#include "hfmap.h"
#include <QPushButton>

namespace wspr {
class HFChart final:public QWidget{
    int labelWidth()const{return qMax(66,width()/16);}
    int headerHeight()const{return qMax(36,height()/9);}
    int textSize()const{return qBound(13,qMin(width()/82,height()/18),34);}
    int column(int h)const{return labelWidth()+(width()-labelWidth())*h/24;}
    int row(int b)const{return headerHeight()+(height()-headerHeight())*b/indices.size();}
    void resizeEvent(QResizeEvent *)override{
        zone->setGeometry(2,1,labelWidth()-5,headerHeight()-3);
        zone->setStyleSheet(QString("QPushButton {background:#122f41;color:#81efda;border:1px solid #488878;"
            "border-radius:5px;font:bold %1px 'DejaVu Sans'} QPushButton:hover {background:#1c4959}"
            "QPushButton:pressed {background:#22656a} QPushButton:disabled {color:#9fbacf;border:none}").arg(textSize()));
    }
public:
    QPushButton *zone;
    QJsonArray hours,offsets;
    QVector<int> indices;
    int selected=0,band=5;
    qint64 first=0;
    void useBands(const QStringList &list,QString initial){
        indices.clear();
        auto all=hfBands();
        for(int i=0;i<all.size();++i)if(list.contains(all[i]))indices<<i;
        if(indices.isEmpty())indices<<all.indexOf("20");
        band=all.indexOf(initial);
        if(!indices.contains(band))band=indices.contains(all.indexOf("20"))?all.indexOf("20"):indices.first();
    }
    explicit HFChart(QWidget *parent):QWidget(parent){
        useBands(hfBands(),"20");
        zone=new QPushButton("UTC",this);
        zone->setObjectName("hfTimeZone");
        zone->setCheckable(true);
        zone->setCursor(Qt::PointingHandCursor);
    }
    void setData(const QJsonObject &data){
        hours=data["hours"].toArray();offsets=data["offsets"].toArray();
        first=qint64(data["epoch"].toDouble())-3600*selected;
        bool available=offsets.size()>=24;
        for(auto v:offsets)available&=v.isDouble();
        zone->setEnabled(available);
        zone->setText(local()?"Local":"UTC");
        update();
    }
    bool local()const{return zone->isEnabled() && zone->isChecked();}
    QDateTime hour(int h)const{
        // The UTC instant stays fixed. Use each slot's own station offset across DST changes.
        qint64 t=first+h*3600;
        if(local())t+=offsets.at(h).toInt();
        return QDateTime::fromSecsSinceEpoch(t,Qt::UTC);
    }
    QString heading(int h)const{
        auto t=hour(h).time();
        return t.toString(t.minute()?"HH:mm":"HH");
    }
    void paintEvent(QPaintEvent *)override{
        QPainter p(this);p.fillRect(rect(),QColor("#091a29"));
        QFont font("DejaVu Sans");font.setBold(true);font.setPixelSize(textSize());p.setFont(font);
        for(int b=0;b<indices.size();b++){
            p.setPen(QColor(indices[b]==band?"#ffce63":"#d7e5f2"));
            p.drawText(0,row(b),labelWidth()-2,row(b+1)-row(b),Qt::AlignCenter,hfBands()[indices[b]]+" m");
        }
        if(hours.size()!=24)return;
        for(int h=0;h<24;h++){
            int x=column(h),w=column(h+1)-x-1;
            p.setPen(QColor(h==selected?"#ffce63":"#d7e5f2"));
            QString label=heading(h);
            QFont head=font;
            while(head.pixelSize()>9 && QFontMetrics(head).horizontalAdvance(label)>w-1)
                head.setPixelSize(head.pixelSize()-1);
            p.setFont(head);p.drawText(x,0,w,headerHeight(),Qt::AlignCenter,label);p.setFont(font);
            auto values=hours.at(h).toArray();
            for(int b=0;b<indices.size();b++){
                auto val=values.at(indices[b]).toArray();
                if(val.isEmpty())continue;
                int y=row(b),rh=row(b+1)-y-1;
                int score=qRound(val.at(0).toDouble());
                p.fillRect(x,y,w,rh,reliabilityColor(score));
                p.setPen(score<10?QColor("#a4b6c7"):QColor("#061321"));
                p.drawText(x,y,w,rh,Qt::AlignCenter,QString::number(score));
                if(h==selected && indices[b]==band){p.setPen(QPen(Qt::white,2));p.drawRect(x+1,y+1,w-2,rh-2);}
            }
        }
    }
};
}
