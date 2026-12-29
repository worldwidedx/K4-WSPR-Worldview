#pragma once
#include "spotmap.h"

namespace wspr {
inline QStringList hfBands();
inline QColor reliabilityColor(int);
inline QColor bandColor(int);
inline void attachLegend(SpotMap *m){
    m->drawLegend=[m](QPainter &p){
        bool best=m->hfLegend=="Best";
        auto names=best?m->hfLegendBands:m->hfLegend=="Margin"?QStringList{"<0","0","3","10","20+ dB"}:
            m->hfLegend=="SNR"?QStringList{"<−10","−10","−7","0","10+ dB"}:
            m->hfLegend=="dBm"?QStringList{"<−120","−120","−117","−110","−100+ dBm"}:
            QStringList{"10","25","50","75","90+"};
        int colors[]={10,25,50,75,90};
        p.save();
        QFont font("DejaVu Sans");font.setPixelSize(14);font.setBold(true);p.setFont(font);
        QString caption=best?"Band (m)":m->hfLegend=="Reliability"?"Reliability (%)":m->hfLegend;
        int labelWidth=p.fontMetrics().horizontalAdvance(caption)+21;
        int width=labelWidth;for(auto t:names)width+=p.fontMetrics().horizontalAdvance(t)+33;
        double factor=m->hdmiScale?m->hdmiScale:1.;
        p.translate((m->width()-width*factor)/2,m->idleMap?55*factor:m->height()-34*factor);
        p.scale(factor,factor);
        p.fillRect(QRect(-4,0,width+8,29),QColor(3,15,25,226));
        p.setPen(QColor("#cce5ed"));p.drawText(5,20,caption);
        int x=6+labelWidth,i=0;
        for(auto t:names){
            p.fillRect(x,8,14,13,best?bandColor(hfBands().indexOf(t)):reliabilityColor(colors[i]));
            p.setPen(Qt::white);p.drawText(x+20,20,t);x+=p.fontMetrics().horizontalAdvance(t)+33;i++;
        }
        p.restore();
    };
}
inline QStringList hfBands(){return {"160","80","60","40","30","20","17","15","12","10"};}
inline QString predictionBand(const QJsonObject &show){
    auto b=show.value("hfBand").toString(show.value("band").toString());
    return hfBands().contains(b) || b=="Follow" || b=="Rotate"?b:"20";
}
inline QStringList liveHF(){return {"160","80","40","30","20","17","15","12","10"};}
inline QStringList rotationBands(const QJsonObject &show,bool prediction){
    const auto list=show.value(prediction?"hfBands":"liveBands").toArray();
    const auto allowed=prediction?hfBands():liveHF()+QStringList{"6"};
    QStringList result;
    for(const auto &b:allowed)if(list.contains(b))result<<b;
    if(result.size()>=2)return result;
    return prediction && show.value("band")!="Rotate"?hfBands():liveHF();
}
inline QStringList comparisonBands(const QJsonObject &show){
    return predictionBand(show)=="Rotate" && show.value("limitHF").toBool()?rotationBands(show,true):hfBands();
}
inline QStringList hfMaps(){return {"Reliability","Signal","Best","Forecast","Compare"};}
inline QString hfName(QString name){
    static const QStringList names={"Reliability","Signal strength","Best band","24 h forecast","Predicted vs observed"};
    return names.value(hfMaps().indexOf(name),"Live MUF");
}
inline QColor bandColor(int i){
    static const QStringList colors={"#772eb5","#be73fe","#6163f2","#248ef7","#22e2fc","#38de87","#afe347","#ffe342","#ff9435","#ff5344"};
    return QColor(colors.value(i,"#657486"));
}
inline QColor reliabilityColor(int v){
    return v>=90?QColor("#009868"):v>=75?QColor("#46ee96"):v>=50?QColor("#f7df63"):
           v>=25?QColor("#ff9446"):v>=10?QColor("#fd5556"):QColor("#243443");
}
inline QString hfTime(QJsonObject v){
    auto d=QDateTime::fromSecsSinceEpoch(v["epoch"].toDouble(),Qt::UTC);
    return d.toString("dd MMM HH:mm 'UTC'")+(v["localOffset"].isDouble()?d.addSecs(v["localOffset"].toInt()).toString("  HH:mm 'local'"):"");
}
inline QJsonArray matchingSpots(const QJsonObject &s,QString band,bool region,const QStringList &only={}){
    QJsonArray rows;
    auto call=s["call"].toString(),grid=s["grid"].toString().left(4);
    auto now=QDateTime::currentSecsSinceEpoch();
    auto dials=s["dials"].toObject();
    for(bool nearby:{false,true}){
        if(nearby && !region)continue;
        if(!nearby && (call.isEmpty() || s["stationGrid"].toString().left(4)!=grid))continue;
        for(auto item:s[nearby?"public":"paths"].toArray()){
            auto r=item.toObject();
            if(nearby && (r["tx_sign"]==call || r["rx_sign"]==call))continue;
            double age=now-r["epoch"].toDouble();
            if(age<0 || age>=1800)continue;
            auto frequency=r["freq"].toVariant().toLongLong();
            auto matches=[&](const QString &b){return dials.contains(b) && wsprOffset(frequency-dials[b].toInt());};
            if(band=="All"?(only.isEmpty() || std::any_of(only.begin(),only.end(),matches)):matches(band))rows.append(item);
        }
    }
    return rows;
}

// A frame belongs to one view, band and UTC hour. Reject replies to earlier taps.
struct HFFrame {
    QString view,band;
    QStringList compared;
    QJsonObject data;
    int hour=0,serial=0;
    bool playing=false;
    qint64 due=0;
    void select(QString v,QString b,int h,QStringList choices={}){
        if(!hfMaps().contains(v))v.clear();
        if(v!="Best")choices.clear();
        else if(choices.isEmpty())choices=hfBands();
        if(v==view && b==band && h==hour && choices==compared)return;
        compared=choices;
        view=v;band=b;hour=h;data={};++serial;
    }
    QJsonObject request(QString prefix)const{
        if(view.isEmpty() || band.isEmpty())return {};
        QJsonObject cmd{{"op","hf"},{"token",prefix+QString::number(serial)},{"band",band},{"view",view},
                        {"hour",hour},{"digest",data.value("digest")}};
        if(view=="Best" && compared!=hfBands())cmd["bands"]=QJsonArray::fromStringList(compared);
        if(view=="Forecast" && prefix=="I")cmd["slideshow"]=true;
        return cmd;
    }
    bool receive(QJsonObject reply,QString prefix){
        if(reply["token"].toString()!=prefix+QString::number(serial))return false;
        if(reply["digest"].isString() && reply["digest"]==data.value("digest"))
            reply["pixels"]=data.value("pixels");
        if(reply==data)return false;
        data=reply;
        return true;
    }
    QString paint(SpotMap *m,const QJsonObject &s)const{
        m->hfLegend.clear();m->hfWarn.clear();m->hfGrid=QImage();
        m->hfCompare=view=="Compare";
        if(view.isEmpty())return {};
        m->solarOnly=!m->hfCompare;m->combine=false;
        if(view=="Forecast" && data.contains("epoch"))m->timeCursor=data["epoch"].toDouble();
        int step=data["step"].toInt();
        if(!step)return data["error"].toString(data["waiting"].toString(band.isEmpty()?"Waiting for K4 band":"Calculating P.533…"));
        auto buf=QByteArray::fromBase64(data["pixels"].toString().toLatin1());
        if((step!=2 && step!=6 && step!=10) || buf.size()!=64800*4/(step*step))return "Invalid prediction grid";
        auto cfg=s["settings"].toObject()["hf"].toObject();
        auto metric=cfg["metric"].toString("Margin");
        bool best=view=="Best",signal=view=="Signal";
        m->hfLegend=best?"Best":signal?metric:"Reliability";
        m->hfLegendBands=compared;
        int w=360/step,h=180/step;
        QImage img(w,h,QImage::Format_ARGB32_Premultiplied);
        const auto p=reinterpret_cast<const unsigned char*>(buf.constData());
        for(int i=0;i<w*h;++i){
            int rel=p[4*i],idx=p[4*i+3];
            QColor c(Qt::transparent);
            if(rel==255)c=QColor(111,130,148,72);
            else if(best){
                if(idx){c=bandColor(idx-1);c.setAlpha(158);}
            }else if(signal){
                int value=metric=="dBm"?p[4*i+2]-200:p[4*i+1]-128-(metric=="Margin"?data["target"].toInt():0);
                int score=metric=="dBm"?value+120:metric=="Margin"?value:value+10;
                c=reliabilityColor(score>=20?90:score>=10?75:score>=3?50:score>=0?25:10);
                c.setAlpha(score<0?80:153);
            }else if(rel>=10){
                const int cut[]={10,25,50,75,90,100};
                int k=0;while(k<4 && rel>cut[k+1])k++;
                QColor lo=reliabilityColor(cut[k]),hi=reliabilityColor(cut[k+1]);
                double r=double(rel-cut[k])/(cut[k+1]-cut[k]);
                c=QColor(qRound(lo.red()*(1-r)+hi.red()*r),qRound(lo.green()*(1-r)+hi.green()*r),
                    qRound(lo.blue()*(1-r)+hi.blue()*r),qMin(148,65+rel*2));
            }
            img.setPixelColor(i%w,i/w,c);
        }
        // Wrap the first/last cell centers when interpolating over the date line.
        QImage wrap(w+2,h,img.format());
        QPainter q(&wrap);q.setCompositionMode(QPainter::CompositionMode_Source);
        q.drawImage(1,0,img);q.drawImage(0,0,img,w-1,0,1,h);q.drawImage(w+1,0,img,0,0,1,h);q.end();
        if(m->hdmiScale){
            m->hfGrid=wrap;
            m->overlay=QImage();
        }else{
            int factor=step*2;
            m->overlay=wrap.scaled((w+2)*factor,h*factor,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).copy(factor,0,w*factor,h*factor);
        }
        if(m->hfCompare){
            for(auto &r:m->reports.paths){
                int x=qBound(0,int((r.remote.x()+180)/step),w-1),y=qBound(0,int((90-r.remote.y())/step),h-1);
                if(p[4*(y*w+x)]<25)m->hfWarn.append(r.remote);
            }
        }
        QString info=data["mode"].toString()+"  "+QString::number(data["watts"].toDouble())+" W  ·  "+data["arc"].toString();
        if(view=="Forecast")info=hfTime(data);
        if(view=="Compare")info=band=="60"?"60 m predictions only   ·   No WSPR feed for this band":
            "30 min   Teal RX   Gold TX   White regional   Ring <25%";
        if(cfg["weather"].toBool() && !hour){
            auto feeds=s["feeds"].toObject();
            auto now=QDateTime::currentSecsSinceEpoch();
            auto current=[&](QString key,int limit){
                auto ob=feeds[key].toObject();
                return now-ob["epoch"].toDouble()<limit && now>=ob["epoch"].toDouble()?ob:QJsonObject{};
            };
            auto aur=current("aurora",5400)["cells"].toArray(),absorb=current("drap",1800)["cells"].toArray();
            auto model=current("model",3600);
            double freq=band=="60"?5.36:(s["dials"].toObject()[band].toInt()+1500)/1e6;
            if(m->overlay.isNull()){
                m->overlay=QImage(720,360,QImage::Format_ARGB32_Premultiplied);
                m->overlay.fill(Qt::transparent);
            }
            QPainter weather(&m->overlay);
            for(int y=0;y<90;y++){
                auto a=aur.at(y).toArray(),d=absorb.at(y).toArray();
                for(int x=0;x<180;x++){
                    if(a.at(x).toInt()>=30)weather.fillRect(x*4,y*4,4,4,QColor(194,93,255,142));
                    if(!best && d.at(x/2).toDouble()/10>=freq)weather.fillRect(x*4,y*4,4,4,QColor(255,24,43,170));
                }
            }
            weather.end();
            if(!best && model["sectors"].toArray().size()==24){
                auto img=m->overlay;
                m->regional=model;m->coverage(freq);
                QPainter combine(&img);combine.setOpacity(.75);combine.drawImage(0,0,m->overlay);combine.end();
                m->overlay=img;
            }
            if(!aur.isEmpty())info+="   Purple aurora";
            if(!best && !absorb.isEmpty())info+="   Red D-RAP";
            if(!best && !model.isEmpty())info+="   Teal F2";
            if(aur.isEmpty() && (best || (absorb.isEmpty() && model.isEmpty())))info+="   No live data";
        }
        if(data["solar"]=="Cached")info+="   Cached R12";
        return info+(step>2?QString("   ·   %1° preview").arg(step):QString("   ·   2°"));
    }
};
}
