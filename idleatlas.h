#pragma once
#include "hfmap.h"
#include <QPushButton>
#include <QLabel>
#include <QJsonDocument>
#include <QTimer>

namespace wspr {
inline double monitorMapScale(QSize size){
    return qBound(.90,qMin(size.height()/1080.,size.width()/1920.),1.65);
}
// A separate map keeps slideshow gestures, zoom and timers out of manual use.
class IdleAtlas final:public QWidget {
    friend struct IdleTest;
    QJsonObject state,settings,options,feeds,dials;
    QJsonArray lastPosition;
    struct Slide { QString layer,group; };
    QVector<Slide> tour;
    QStringList liveCycle,predictionCycle,compare;
    int hours=1;
    const QStringList hf=liveHF();
    int index=0;
    qint64 deadline=0,stamp=0;
    bool external,full=false,paused=false,started=false;
    QString special,eventLabel,overrideBand,openingArea;
    QSet<QString> active;
    QLabel *title,*legend,*clock;
    QPushButton *next,*pause,*sizeButton,*alerts,*back;
    SpotMap *map;
    QTimer fade;
    bool controlsVisible=true,cycling=false;
    void navigation(){
        bool visible=!external || controlsVisible;
        back->setVisible(visible && (!external || settings["externalIdle"].toInt()>0));
        alerts->setVisible(visible);sizeButton->setVisible(visible);
        pause->setVisible(visible && cycling);next->setVisible(visible && cycling);
        if(external){
            QRegion occupied;
            for(QWidget *w:QList<QWidget*>{back,alerts,sizeButton,pause,next,title,legend,clock})
                if(!w->isHidden())occupied+=w->geometry().translated(-map->pos()).adjusted(-4,-4,4,4);
            if(occupied!=map->reserved){map->reserved=occupied;map->update();}
        }
    }
    const Slide &current()const{return tour.at(index%tour.size());}
    QString view()const{return special.isEmpty()?current().layer:special;}
    int count()const{return tour.size()*hours;}
    QString selection(bool planning)const{
        auto b=planning?predictionBand(options):options.value("band").toString("All");
        if(b!="Follow")return b;
        auto radio=state["radio"].toString();
        return !planning && radio=="60"?QString():radio;
    }
    void buildTour(){
        tour.clear();
        auto maps=options.value("maps").toArray();
        if(maps.isEmpty())maps.append("WSPR");
        hours=maps.contains("Forecast")?24:1;
        auto live=selection(false),plan=selection(true);
        liveCycle=rotationBands(options,false);predictionCycle=rotationBands(options,true);
        compare=comparisonBands(options);
        bool hasLive=false,hasPlan=false;
        for(auto item:maps){
            if(!hfMaps().contains(item.toString()))hasLive=true;
            else if(item!="Best")hasPlan=true;
        }
        if((!hasLive || live!="Rotate") && (!hasPlan || plan!="Rotate")){
            for(auto item:maps)tour.append(Slide{item.toString(),{}});
            return;
        }
        // One pass in frequency order. The two checklists are membership
        // filters, never independent counters. Preserve the user's map order
        // inside each band and show the multi-band comparison just once.
        auto order=hfBands()+QStringList{"6"};
        bool bestAdded=false;
        for(const auto &b:order){
            bool showLive=hasLive && (live=="Rotate"?liveCycle.contains(b):live==b);
            bool showPlan=hasPlan && (plan=="Rotate"?predictionCycle.contains(b):plan==b);
            if(!showLive && !showPlan)continue;
            bool first=tour.isEmpty();
            for(auto item:maps){
                auto v=item.toString();
                if(v=="Best"){
                    if(bestAdded || (hasPlan && !showPlan && !plan.isEmpty()))continue;
                    bestAdded=true;
                }else if(hfMaps().contains(v)){
                    if(!showPlan && !(first && plan.isEmpty()))continue;
                    if(plan=="Rotate" && b=="60" && v=="Compare")continue;
                }else{
                    if(!showLive && live!="All" && !(first && live.isEmpty()))continue;
                    if(live=="Rotate" && b=="6" && v!="WSPR" && v!="RX" && v!="TX" && v!="Openings")continue;
                }
                tour.append(Slide{v,b});
            }
        }
        // A rotating list always has at least two bands, so a supported layer
        // remains even if the first band was observation-only.
        if(tour.isEmpty())tour.append(Slide{maps.first().toString(),{}});
    }
    QString mapBand(bool planning)const{
        auto b=selection(planning);
        if(b=="Rotate"){
            const auto &cycle=planning?predictionCycle:liveCycle;
            auto group=current().group;
            return cycle.contains(group)?group:QString();
        }
        return b;
    }
    QString band()const{
        if(!overrideBand.isEmpty())return overrideBand;
        auto v=view();
        auto b=mapBand(hfMaps().contains(v));
        if(v=="Best" && !compare.contains(b))
            return compare.contains("20")?QString("20"):compare.first();
        return b;
    }
    int interval()const{return options.value("seconds").toInt(60);}
    QJsonObject feed(QString key)const{return feeds[key].toObject();}
    bool fresh(QString key,int seconds)const{
        double age=stamp-feed(key)["epoch"].toDouble();
        return age>=-60 && age<seconds;
    }
    double frequency(QString b)const{return dials[b].toInt()?(dials[b].toInt()+1500)/1e6:0;}
    bool matches(QJsonObject r,QString b)const{
        return b=="All" || (dials.contains(b) && wsprOffset(r["freq"].toVariant().toLongLong()-dials[b].toInt()));
    }
    static double sun(QPointF p,qint64 epoch){
        auto t=QDateTime::fromSecsSinceEpoch(epoch,Qt::UTC);
        double dec=.4091*qSin(2*M_PI*(t.date().dayOfYear()-81)/365.24);
        double lat=qDegreesToRadians(p.y());
        return qAsin(qBound(-1.,qSin(lat)*qSin(dec)+qCos(lat)*qCos(dec)*
            qCos(qDegreesToRadians(p.x()-180+t.time().msecsSinceStartOfDay()/240000.)),1.))*180/M_PI;
    }
    QJsonArray observations(QString v,QString b)const{
        QJsonArray rows;
        auto call=state["call"].toString();
        bool opening=v=="Openings";
        auto grid=state["grid"].toString();
        if(!opening && (call.isEmpty() || state["stationGrid"].toString().left(4)!=grid.left(4)))return {};
        for(auto val:state[opening?"openPaths":"paths"].toArray()){
            auto r=val.toObject();
            if(opening && !openingArea.isEmpty() && r["area"].toString()!=openingArea)continue;
            double age=stamp-r["epoch"].toDouble();
            if(age<0 || age>=(opening?900:86400) || !matches(r,b))continue;
            bool tx=r["tx_sign"].toString()==call;
            if((v=="RX" && tx)||(v=="TX" && !tx))continue;
            if(!opening && (tx==(r["rx_sign"].toString()==call) ||
                r[tx?"tx_loc":"rx_loc"].toString().left(4)!=grid.left(4)))continue;
            QPointF dest;
            if(!location(r[(r["public"].toBool()?r["nearTx"].toBool():tx)?"rx_loc":"tx_loc"].toString(),dest))continue;
            rows.append(val);
        }
        return rows;
    }
    bool available(QString v,QString b)const{
        if(hfMaps().contains(v))return (v=="Best" || hfBands().contains(b)) && !state["grid"].toString().isEmpty()
            && (v!=frame.view || b!=frame.band || !frame.data.contains("error"));
        if(v=="Greyline")return true;
        if(v=="Aurora")return fresh("aurora",5400) && !feed("aurora")["cells"].toArray().isEmpty();
        if(v=="Absorption")return fresh("drap",1800) && !feed("drap")["cells"].toArray().isEmpty();
        if(b.isEmpty())return false;
        if(v=="MUF")return b!="6" && (fresh("model",3600) || !sites().isEmpty());
        if(v=="Paths"){
            if(b=="6" || !fresh("model",3600))return false;
            double minimum=frequency(b=="All"?"160":b);
            for(auto row:state["routes"].toArray())if(minimum>0 && row.toArray().at(4).toDouble()>=minimum)return true;
            return false;
        }
        return !observations(v,b).isEmpty();
    }
    QJsonArray sites()const{
        QJsonArray result;
        for(auto v:feed("sensors")["sites"].toArray()){
            auto age=stamp-v.toObject()["epoch"].toDouble();
            if(age>=0 && age<3600)result.append(v);
        }
        return result;
    }
    void skipMissing(int step){
        if(!options.value("skip").toBool(true))return;
        int original=index,total=count();
        // Check one sweep only, even if the forecast has 24 more hours.
        for(int i=0;i<tour.size();++i){
            if(available(view(),band()))return;
            index=(index+total+step)%total;
        }
        index=original;
    }
    void advance(int step){
        if(!started)return;
        if(!step){
            paused=!paused;pause->setText(paused?"Resume":"Pause");deadline=stamp+interval();
            return;
        }
        map->dismiss();
        if(special.isEmpty())index=(index+step+count())%count();
        special.clear();eventLabel.clear();overrideBand.clear();openingArea.clear();
        skipMissing(step);
        deadline=stamp+interval();paintMap();
    }
    double kp()const{
        auto values=feed("solar")["kp"].toArray();
        if(values.isEmpty())return -1;
        auto last=values.last().toArray();
        return stamp-last.at(0).toDouble()<28800?last.at(1).toDouble():-1;
    }
    void detect(){
        if(options.value("mode")!="Adaptive" || paused || map->viewingDetail() || !special.isEmpty())return;
        auto enabled=options.value("triggers").toArray();
        QSet<QString> seen;
        auto trigger=[&](QString name,QString tag,QString target,QString label,QString b){
            if(!enabled.contains(name) || !available(target,b))return;
            seen.insert(tag);
            if(!active.contains(tag) && special.isEmpty()){
                special=target;eventLabel=label;overrideBand=b;deadline=stamp+interval();
                if(name=="Opening")openingArea=label;
            }
        };
        auto b=mapBand(false),prediction=mapBand(true);
        auto flux=feed("xray")["points"].toArray();
        if(fresh("xray",1800) && !flux.isEmpty() && flux.last().toArray().at(1).toDouble()>=1e-5)
            trigger("Flare","flare","Absorption","Flare",b);
        if(kp()>=5)trigger("Storm","storm","Aurora","Storm",b);
        for(auto entry:state["inbox"].toArray()){
            auto item=entry.toObject();auto ob=item["band"].toString();
            if(item["current"].toBool() && item["status"]=="Active" && stamp-item["first"].toDouble()<900 &&
               (b=="All" || ob==b))
                trigger("Opening","open"+QString::number(item["id"].toInt()),"Openings",item["region"].toString(),ob);
        }
        for(auto val:state["hfEvents"].toArray()){
            auto item=val.toObject();
            auto name=item["event"].toString(),ob=item["band"].toString();
            if(name=="Better"?compare.contains(ob):ob==prediction)
                trigger(name,name+ob,name=="Better"?"Best":name=="Surprise"?"Compare":"Reliability",name,ob);
        }
        auto trend=state["trend"].toObject();
        for(auto h:hf)if((b=="All"||b==h) && trend[h+"coverage"].toDouble()>=.15 && fresh("model",3600)){
            trigger("Improving","gain"+h,"MUF","Improving",h);break;
        }
        QPointF home;
        if(location(state["grid"].toString(),home) && qAbs(sun(home,stamp))<=6)
            trigger("Twilight","dusk","Greyline","Twilight",b);
        active=seen;
    }
    void predict(QString b,bool twilight=false){
        // Show one supported route per 10 degree sector, favoring long paths.
        QMap<int,SpotMap::Prediction> pick;
        QMap<int,double> score;
        for(auto value:state["routes"].toArray()){
            auto r=value.toArray();if(r.size()<11)continue;
            if(twilight && qAbs(sun({r[0].toDouble(),r[1].toDouble()},stamp))>6)continue;
            auto limit=r[4].toDouble();
            QString use=b;
            if(b=="All")for(auto h:hf)if(frequency(h)>0 && frequency(h)<=limit)use=h;
            auto f=frequency(use);
            if(f<=0 || f>limit || use=="6")continue;
            int sector=int(r[5].toDouble()/10)%36;
            bool absorbed=fresh("drap",1800) && r[7].toDouble()/10>=f;
            bool auroral=fresh("aurora",5400) && r[8].toInt()>=30;
            bool storm=kp()>=5 && r[9].toInt()>=60;
            bool risk=absorbed||auroral||storm;
            bool marginal=f>.85*limit || (f<8 && r[10].toDouble()>.5);
            double rank=r[2].toDouble()+(risk?0:marginal?1200:2500);
            if(rank<=score.value(sector))continue;
            auto reason=absorbed?"D-region absorption risk":auroral?"Auroral zone crossing":storm?"Polar storm risk":
                f>.85*limit?"Near the path MUF":marginal?"Sunlit low-band path":"Below 85% of path MUF";
            QColor color(twilight?"#ffd690":risk?"#ff7069":marginal?"#ffca52":"#53ed9b");
            QJsonObject data{{"limit",limit},{"band",use},{"reason",reason},{"hops",r[3]},{"epoch",feed("model")["epoch"]}};
            pick[sector]=SpotMap::Prediction{{r[0].toDouble(),r[1].toDouble()},r[3].toInt(),color,r[6].toString(),data};
            score[sector]=rank;
        }
        for(auto p:pick)map->predictions.append(p);
    }
    void paintMap(){
        if(!started)return;
        auto v=view(),b=band();
        bool ready=available(v,b);
        bool planning=hfMaps().contains(v);
        // Tapping a destination works while waiting for the prediction grid too.
        map->predictionMap=planning;
        // A forecast occupies one normal map slot. Compare each selected band
        // at the same lead time before moving on to the next forecast hour.
        int lead=v=="Forecast"?index/tour.size():0;
        frame.select(v,b,lead,compare);
        if(planning && v!="Best")b=frame.band;
        bool obs=v=="RX"||v=="TX"||v=="WSPR"||v=="Openings";
        auto grid=state["grid"].toString();
        bool combine=!obs && options.value("overlay").toBool();
        auto rows=(combine||obs)?observations(v,b):QJsonArray{};
        if(planning && (combine || v=="Compare"))rows=matchingSpots(state,v=="Best"?"All":frame.band,v=="Compare",
            v=="Best" && compare.size()<hfBands().size()?compare:QStringList{});
        map->reports.load(state["call"].toString().isEmpty()?"@":state["call"].toString(),grid,rows);
        map->combine=combine;map->solarOnly=!obs;map->greyline=v=="Greyline";
        map->focusEvent=v=="Openings";map->timeCursor=0;
        map->predictions.clear();map->overlay=QImage();map->hfGrid=QImage();
        map->regional=fresh("model",3600)?feed("model"):QJsonObject{};
        map->sites=sites();map->setBand(dials[b].toInt());
        if(map->showingMuf()!=(v=="MUF"))map->setIonosphere(v=="MUF");
        map->miles=settings["units"]=="mi";map->borders=settings["borders"].toBool();
        map->labels=settings["labels"].toBool();map->maiden=settings["lines"].toBool();
        map->rings=settings["rings"].toBool();
        QString note;
        if(v=="Paths" && ready){
            predict(b);
            note=map->predictions.isEmpty()?"No supported F2 paths at this frequency":
                "Green favorable   ·   Amber marginal   ·   Red risk   ·   Tap endpoint";
        }else if(v=="Aurora" && ready){
            map->weatherGrid(feed("aurora")["cells"].toArray(),true);
            note="NOAA OVATION   ·   Brighter green indicates higher auroral probability";
        }else if(v=="Absorption" && ready){
            int peak=map->weatherGrid(feed("drap")["cells"].toArray(),false);
            note="NOAA D-RAP   ·   Red indicates higher affected frequencies";
            if(!peak)note="NOAA D-RAP   ·   No affected frequencies reported";
        }else if(v=="MUF" && ready){
            if(frequency(b)>0)map->coverage(frequency(b));
            note=b=="All"?"Ionosonde MUF (3000 km) in MHz":"F2 coverage   ·   Teal favorable   ·   Amber marginal";
            if(b!="All" && frequency(b)>0 && map->skip<0){
                if(!map->sampledF2)note="Insufficient F2 data for coverage on this band";
                else if(map->marginalF2)note="Amber marginal   ·   No favorable F2 paths in sampled directions";
                else note=QString("No F2 return within %1 in sampled directions").arg(distanceText(3000,map->miles));
            }
        }else if(v=="Greyline"){
            if(b!="6" && fresh("model",3600))predict(b,true);
            note=map->predictions.isEmpty()?"Gold marks sunrise and sunset":"Gold paths to twilight zones   ·   F2 estimates";
        }
        else if(v=="Openings")note=QString("%1 paths   ·   Active regions in the last 15 min").arg(map->reports.paths.size());
        else note=QString("%1 paths   ·   Last 24 h   ·   Teal RX   ·   Gold TX").arg(map->reports.paths.size());
        if(!ready)note=(b=="6" && (v=="Paths"||v=="MUF"))?"No F2 prediction for 6 m":
            (!obs && !settings["solar"].toBool(true))?"Solar data disabled in Setup":
            ((v=="Paths" || obs) && grid.isEmpty())?"Set your station grid in Setup":
            (v=="Paths" && fresh("model",3600) && !state["routes"].toArray().isEmpty())?"No supported F2 paths at this frequency":
            obs?"No matching recent reports":b.isEmpty()?"Waiting for K4 band":"No current data for this map";
        if(planning){
            note=frame.paint(map,state);
            if(combine && v!="Compare")map->combine=true;
        }else{map->hfLegend.clear();map->hfWarn.clear();map->hfCompare=false;}
        if(combine && !rows.isEmpty() && v!="Compare")note+="   ·   White WSPR";
        QString name=v=="Paths"?"Predicted F2 paths":v=="WSPR"?"WSPR RX + TX":
            v=="RX"||v=="TX"?"WSPR "+v:v=="Openings"?"Band openings":v;
        QString bandText=b.isEmpty()?"Follow K4":b=="All"?"All bands":b+" m";
        auto heading=(eventLabel.isEmpty()?QString():eventLabel+"   /   ")+name+"   ·   "+bandText;
        if(planning){
            heading=(v=="Compare"?QString("Predicted vs observed"):hfName(v));
            if(v!="Best")heading+="  ·  "+(frame.band.isEmpty()?QString("Follow K4"):frame.band+" m");
            else if(compare.size()<hfBands().size())heading+=QString("  ·  %1 bands").arg(compare.size());
            if(v=="Forecast")heading+=lead?QString("  ·  +%1 h").arg(lead):QString("  ·  This hour");
            else if(frame.data.contains("ssn"))heading+="   "+frame.data["mode"].toString()+" "+QString::number(frame.data["watts"].toDouble())+" W";
            if(!eventLabel.isEmpty())heading=eventLabel+"   ·   "+heading;
        }
        title->setText(title->fontMetrics().elidedText(heading,Qt::ElideRight,title->width()-14));
        legend->setText(legend->fontMetrics().elidedText(note,Qt::ElideRight,legend->width()-12));
        map->update();
    }
    void layout(){
        if(external){
            double factor=monitorMapScale(size());
            auto px=[factor](int n){return qRound(n*factor);};
            int h=px(38),edge=px(14),gap=px(8),bar=full?0:2*edge+h;
            map->hdmiScale=factor;
            map->resizeChart(height()-2*bar,width());map->move(0,bar);
            auto style=[&](QLabel *l,int font,QString color){
                l->setStyleSheet(QString("background:rgba(5,17,30,178);color:%1;font:600 %2px 'DejaVu Sans';border-radius:5px").arg(color).arg(px(font)));
                l->setAttribute(Qt::WA_TransparentForMouseEvents);
            };
            style(title,20,"#86efdc");style(clock,18,"#ffcf75");style(legend,15,"#dfebf7");
            for(auto b:{back,alerts,sizeButton,pause,next})
                b->setStyleSheet(QString("QPushButton{background:rgba(10,29,45,192);border:1px solid rgba(160,204,230,108);border-radius:5px;font:600 %1px 'DejaVu Sans'} QPushButton:hover{background:#214864} QPushButton:pressed{background:#145553}").arg(px(16)));
            back->setGeometry(edge,edge,px(64),h);
            alerts->setGeometry(edge+(settings["externalIdle"].toInt()?px(64)+gap:0),edge,px(120),h);
            sizeButton->setGeometry(width()-edge-px(108),edge,px(108),h);
            sizeButton->setText(full?"Exit full":"Full map");
            clock->setGeometry(sizeButton->x()-gap-px(268),edge,px(268),h);
            int left=alerts->x()+alerts->width()+gap;
            int span=qMin(px(510),clock->x()-gap-left);
            title->setGeometry(qMin((width()-span)/2,clock->x()-gap-span),edge,span,h);
            int y=height()-edge-h;
            next->setGeometry(width()-edge-px(78),y,px(78),h);
            pause->setGeometry(next->x()-gap-px(96),y,px(96),h);
            legend->setGeometry(edge,y,qMin(px(760),pause->x()-gap-edge),h);
            navigation();return;
        }
        map->setGeometry(32,full?38:96,960,full?534:415);map->resizeChart(full?534:415);
        int y=full?46:39;
        back->setGeometry(39,y,86,46);alerts->setGeometry(131,y,105,46);
        title->setGeometry(242,y,455,46);clock->setGeometry(703,y,152,46);
        sizeButton->setGeometry(861,y,124,46);sizeButton->setText(full?"Exit full":"Full map");
        y=full?518:525;
        legend->setGeometry(39,y,722,46);
        pause->setGeometry(767,y,114,46);next->setGeometry(887,y,98,46);
    }
public:
    HFFrame frame;
    SpotMap *chart()const{return map;}
    void refreshHF(){if(started)paintMap();}
    void motion(){
        if(!external)return;
        if(!controlsVisible){controlsVisible=true;navigation();}
        fade.start(10000);
    }
    void monitorSize(QSize size){
        if(!external)return;
        resize(size);layout();paintMap();
    }
    std::function<void()> leave,inbox;
    explicit IdleAtlas(QWidget *parent,bool hdmi):QWidget(parent),external(hdmi){
        setGeometry(parent->rect());map=new SpotMap(this,415);map->setObjectName("idleMap");
        map->atlas=map->night=map->idleMap=true;
        attachLegend(map);
        map->advance=[this](int step){advance(step);};
        auto label=[this](int px,QString color){
            auto l=new QLabel(this);l->setAlignment(Qt::AlignCenter);l->setTextFormat(Qt::PlainText);
            l->setStyleSheet(QString("background:rgba(5,17,30,216);color:%1;font:bold %2px 'DejaVu Sans';border-radius:5px").arg(color).arg(px));
            return l;
        };
        title=label(19,"#86efdc");legend=label(15,"#dfebf7");clock=label(16,"#ffcf75");
        auto key=[this](QString text,QString id,std::function<void()> fn){
            auto b=new QPushButton(text,this);b->setObjectName(id);connect(b,&QPushButton::clicked,this,fn);return b;
        };
        next=key("Next","idleNext",[this]{advance(1);});
        pause=key("Pause","idlePause",[this]{advance(0);});
        sizeButton=key("Full map","idleSize",[this]{full=!full;layout();paintMap();});
        alerts=key("Alerts","idleAlerts",[this]{if(inbox)inbox();});
        back=key("K4","idleBack",[this]{if(leave)leave();});
        fade.setSingleShot(true);
        connect(&fade,&QTimer::timeout,this,[this]{
            controlsVisible=false;navigation();
        });
        layout();hide();
    }
    void start(){started=false;lastPosition=QJsonArray();map->dismiss();map->zoom(0);show();motion();}
    void sync(const QJsonObject &data,qint64 now,bool changed){
        bool timed=settings["externalIdle"].toInt()>0;
        bool retuned=state.value("radio")!=data.value("radio");
        state=data;stamp=now;settings=data["settings"].toObject();
        if(settings.isEmpty())return;
        feeds=data["feeds"].toObject();dials=data["dials"].toObject();
        auto k=external?QString("external"):QString("main");
        auto cfg=settings[k+"Show"].toObject();
        auto newFull=settings[k+"Full"].toBool();
        if(!started || cfg!=options || data["settings"].toObject()[k+"Full"]!=savedFull){
            options=cfg;full=newFull;savedFull=settings[k+"Full"];layout();
            buildTour();
            index=0;special.clear();eventLabel.clear();overrideBand.clear();openingArea.clear();active.clear();
            started=true;paused=false;pause->setText("Pause");skipMissing(1);
            deadline=stamp+interval();changed=true;
        }else if(retuned && (cfg["band"]=="Follow" || predictionBand(cfg)=="Follow")){
            // Keep the displayed map and forecast hour if VFO A moves a
            // followed layer to a different place in a mixed rotation.
            auto old=current();
            int hour=index/tour.size();
            buildTour();
            int pos=0;
            for(int i=0;i<tour.size();++i)if(tour[i].layer==old.layer){
                pos=i;
                if(tour[i].group==old.group)break;
            }
            index=hour*tour.size()+pos;changed=true;
        }
        if(external && changed){
            auto position=settings["remember"].toBool()?data["position"].toArray():QJsonArray();
            if(position!=lastPosition){
                lastPosition=position;
                if(position.size()==3)map->restoreView(position);
                else map->zoom(0);
            }
        }
        if(external && timed!=(settings["externalIdle"].toInt()>0))layout();
        auto date=QDateTime::fromSecsSinceEpoch(stamp,Qt::UTC);
        clock->setText(date.toString("HH:mm 'UTC'")+(data["utcOffset"].isDouble()?(external?"   ·   ":"\n")+date.addSecs(data["utcOffset"].toInt()).toString("HH:mm 'local'"):""));
        if(changed){
            int unread=0;for(auto item:data["inbox"].toArray())unread+=item.toObject()["unread"].toBool();
            alerts->setText(unread>99?"Alerts 99+":unread?QString("Alerts %1").arg(unread):"Alerts");
        }
        cycling=count()>1 || options.value("mode")=="Adaptive";
        navigation();
        if(map->viewingDetail())deadline=stamp+interval();
        if(!paused && cycling && stamp>=deadline){advance(1);return;}
        if(changed || minute!=stamp/60){
            minute=stamp/60;
            if(!paused && special.isEmpty())skipMissing(1);
            detect();paintMap();
        }
    }
private:
    QJsonValue savedFull;
    qint64 minute=-1;
};
}


