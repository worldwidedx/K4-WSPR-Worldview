#pragma once
#include <functional>
#include <QHash>
#include <QLabel>
#include <QPushButton>
#include <QDateTime>
#include <QRegularExpression>
#include <QJsonObject>
#include <QtMath>
#include "countries.inc"

namespace wspr {
inline int heading(QPointF a,QPointF b){
    auto x=qDegreesToRadians(a.y()),y=qDegreesToRadians(b.y()),d=qDegreesToRadians(b.x()-a.x());
    return (360+qRound(qRadiansToDegrees(qAtan2(qSin(d)*qCos(y),qCos(x)*qSin(y)-qSin(x)*qCos(y)*qCos(d)))))%360;
}
inline QString distanceText(double km,bool miles){
    return QString::number(qRound(miles?km*.621371:km))+(miles?" mi":" km");
}
inline QString entity(QString call){
    static const auto countries=[]{
        QHash<QString,QString> names;
        for(auto entry:QString::fromLatin1(countryData).split(';')){
            auto fields=entry.trimmed().split(':');
            if(fields.size()<9 || fields[7].trimmed().startsWith('*'))continue;
            for(auto key:fields[8].split(',')){
                key=key.trimmed();
                int end=0;
                while(end<key.size() && (key[end].isLetterOrNumber() || key[end]=='/' || key[end]=='='))++end;
                if(end)names.insert(key.left(end),fields[0].trimmed());
            }
        }
        return names;
    }();
    if(countries.contains("="+call))return countries.value("="+call);
    for(;!call.isEmpty();call.chop(1))
        if(countries.contains(call))return countries.value(call);
    return {};
}
struct MapItem {
    QPointF pos;
    QString title,source;
    QJsonObject data;
    bool sensor=false;
    double distance=0;
};

class MapInfo final:public QWidget {
    QVector<MapItem> items;
    int current=0;
    QLabel *title,*source,*place,*position,*signal,*when,*page;
    QPushButton *prev,*next,*plan;
    static void put(QLabel *l,QString text){
        l->setText(l->fontMetrics().elidedText(text,Qt::ElideRight,l->width()));
    }
    void showItem(){
        auto item=items[current];
        auto r=item.data;
        title->resize(analyze?181:280,32);
        put(title,item.title);
        put(source,item.source);
        const auto p=item.pos;
        auto coord=[](double v,QString positive,QString negative){
            return QString::number(qAbs(v),'f',2)+"°"+(v<0?negative:positive);
        };
        auto az=heading(home,p);
        put(position,coord(p.y(),"N","S")+"  "+coord(p.x(),"E","W")+
            (item.distance<0?"":"   "+distanceText(item.distance,miles)+"  "+QString::number(az)+"°"));
        const qint64 stamp=r["epoch"].toVariant().toLongLong();
        put(when,stamp?QDateTime::fromSecsSinceEpoch(stamp,Qt::UTC).toString("dd MMM yyyy    HH:mm 'UTC'"):"Time unavailable");
        if(r.contains("hops")){
            put(signal,QString("%1 m   ·   %2 hops   ·   MUF %3 MHz").arg(r["band"].toString()).arg(r["hops"].toInt()).arg(r["limit"].toDouble(),0,'f',1));
            put(place,r["reason"].toString());
        }else if(r["point"].toBool()){
            put(signal,item.distance<0?"Set your grid for bearings":QString("Short path   %1°    %2").arg(az).arg(distanceText(item.distance,miles)));
            put(place,item.distance<0?"":QString("Long path    %1°    %2").arg((az+180)%360).arg(distanceText(40030-item.distance,miles)));
            put(when,"Great-circle distance from QTH");
        }else if(item.sensor){
            put(place,r["name"].toString());
            put(signal,QString("MUF (3000 km)    %1 MHz").arg(r["mhz"].toDouble(),0,'f',1));
        }else{
            auto grid=r["tx_sign"].toString()==item.title?r["tx_loc"]:r["rx_loc"];
            put(place,grid.toString()+"    "+entity(item.title));
            auto freq=r["freq"].toVariant().toLongLong();
            put(signal,(freq?QString::number(freq/1e6,'f',6)+" MHz":"Frequency unavailable")+
                (r["snr"].isDouble()?QString("    %1 dB").arg(r["snr"].toInt()):"")+
                (r["power"].isDouble()?QString("    %1 dBm").arg(r["power"].toInt()):""));
        }
        plan->setVisible(bool(analyze));
        prev->setVisible(items.size()>1);
        next->setVisible(items.size()>1);
        page->setVisible(items.size()>1);
        put(page,QString("%1 / %2").arg(current+1).arg(items.size()));
        resize(407,items.size()>1?271:217);
        parentWidget()->update();
    }
public:
    std::function<void(QPointF,QString)> analyze;
    bool miles=false;
    QPointF home;
    explicit MapInfo(QWidget *map):QWidget(map){
        setObjectName("mapDetail");
        setAttribute(Qt::WA_StyledBackground);
        setStyleSheet("#mapDetail{background:#061321;border:1px solid #84b2c8;border-radius:8px}");
        auto line=[this](int y,int size,int width,QString color){
            auto label=new QLabel(this);
            label->setGeometry(16,y,width,32);
            label->setTextFormat(Qt::PlainText);
            label->setStyleSheet(QString("background:transparent;border:none;color:%1;font:bold %2px 'DejaVu Sans'").arg(color).arg(size));
            return label;
        };
        title=line(10,23,280,"#ffcc57");
        source=line(43,16,280,"#69e0cb");
        signal=line(78,17,376,"white");
        place=line(110,18,376,"white");
        position=line(142,16,376,"#b8d3e6");
        when=line(174,16,376,"#b8d3e6");
        page=line(221,16,120,"white");
        page->move(144,221);page->setAlignment(Qt::AlignCenter);
        auto button=[this](QRect r,QString text){
            auto b=new QPushButton(text,this);b->setGeometry(r);return b;
        };
        auto close=button({302,12,92,50},"Close");
        plan=button({202,12,92,50},"Predict");plan->hide();
        connect(plan,&QPushButton::clicked,this,[this]{if(analyze && !items.isEmpty())analyze(selected(),items[current].title);});
        prev=button({14,213,116,46},"Previous");
        next=button({278,213,116,46},"Next");
        connect(close,&QPushButton::clicked,this,[this]{hide();parentWidget()->update();});
        connect(prev,&QPushButton::clicked,this,[this]{current=(current+items.size()-1)%items.size();showItem();});
        connect(next,&QPushButton::clicked,this,[this]{current=(current+1)%items.size();showItem();});
        hide();
    }
    void open(QVector<MapItem> selection,int x){
        if(selection.isEmpty()){hide();parentWidget()->update();return;}
        items=selection;current=0;
        showItem();
        move(x<parentWidget()->width()/2?parentWidget()->width()-width()-12:12,(parentWidget()->height()-height())/2);
        show();raise();
    }
    QPointF selected()const{return items[current].pos;}
};
}
