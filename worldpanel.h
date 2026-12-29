#pragma once
#include "spotmap.h"
#include "idleatlas.h"
#include "hfdetail.h"
#include "maintenance.h"
#include "stationkeyboard.h"
#include "displaytarget.h"
#include <QLocalSocket>
#include <QTimer>
#include <QElapsedTimer>
#include <QApplication>
#include <QCheckBox>
#include <functional>
#include <cmath>
#include <QMap>

namespace wspr {
// NOAA rows contain [UTC interval start, Kp, linear ap]. Only closed UTC
// days with all eight distinct three-hour intervals have a daily Ap.
inline QJsonArray dailyAp(const QJsonArray &rows,qint64 now){
    QMap<qint64,QMap<int,int>> days;
    const qint64 today=now-now%86400;
    for(auto row:rows){
        auto a=row.toArray();
        if(a.size()<3 || !a[0].isDouble())continue;
        qint64 t=a[0].toDouble();
        int ap=a[2].toInt(-1);
        if(t<today-7*86400 || t>=today || t%10800 || ap<0 || ap>400)continue;
        days[t-t%86400][int(t%86400)/10800]=ap;
    }
    QJsonArray result;
    for(auto it=days.cbegin();it!=days.cend();++it){
        if(it.value().size()!=8)continue;
        int total=0;
        for(int ap:it.value())total+=ap;
        result.append(QJsonArray{double(it.key()),(total+4)/8});
    }
    return result;
}

class TrendPlot:public QWidget {
public:
    bool daily=false,forecast=false;
    QVector<QPointF> series;
    QString heading,unit;
    using QWidget::QWidget;
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(),QColor("#08182a"));
        QFont f("DejaVu Sans");f.setPixelSize(17);f.setBold(true);p.setFont(f);
        p.setPen(QColor("#dcebf5"));
        p.drawText(18,28,heading);
        if(series.isEmpty()){p.drawText(rect(),Qt::AlignCenter,"No readings available");return;}
        double lo=series.first().y(),hi=lo;
        for(auto v:series){lo=qMin(lo,v.y());hi=qMax(hi,v.y());}
        if(lo==hi){lo-=.5;hi+=.5;}
        auto left=series.first().x(),right=series.last().x();
        auto stamp=[this](double t){return QDateTime::fromSecsSinceEpoch(t,Qt::UTC).toString(daily?"dd MMM":"dd MMM  HH:mm");};
        auto fmt=[&](double y){return QString::number(y,'f',1)+unit;};
        int w=width()-118,h=height()-106;
        for(int i=0;i<=3;i++){
            int y=58+i*h/3;
            p.setPen(QColor("#25425c"));p.drawLine(86,y,width()-32,y);
            p.setPen(QColor("#a5c4d5"));p.drawText(10,y+6,fmt(hi-i*(hi-lo)/3));
        }
        if(forecast){
            qint64 day=qint64(left)/86400*86400;
            double end=right+10800;
            for(;day<end;day+=86400){
                double x=86+w*(qMax(left,double(day))-left)/(end-left);
                double next=86+w*(qMin(end,double(day+86400))-left)/(end-left);
                if(day>left){
                    p.setPen(QPen(QColor("#57718a"),1,Qt::DashLine));
                    p.drawLine(QPointF(x,43),QPointF(x,58+h));
                }
                p.setPen(QColor("#c1d5e7"));
                auto d=QDateTime::fromSecsSinceEpoch(day,Qt::UTC);
                auto label=d.toString(next-x<88?"dd":"dd MMM");
                p.drawText(QRectF(x,height()-38,next-x,30),Qt::AlignCenter,label);
            }
            right=end;
        }
        QPainterPath path;
        for(int i=0;i<series.size();++i){
            auto v=series[i];
            QPointF pos(86+w*(v.x()-left)/qMax(1.,right-left),58+h*(hi-v.y())/(hi-lo));
            if(forecast){
                path.moveTo(pos);
                path.lineTo(pos+QPointF(w*10800./(right-left),0));
            }else if(i && (!daily || v.x()-series[i-1].x()==86400))path.lineTo(pos);else path.moveTo(pos);
            if(series.size()<75){p.setPen(Qt::NoPen);p.setBrush(QColor("#7be7cc"));p.drawEllipse(pos,3,3);}
        }
        p.setPen(QPen(QColor("#70dec6"),2));p.setBrush(Qt::NoBrush);p.drawPath(path);
        if(!forecast){
            p.setPen(QColor("#c1d5e7"));p.drawText(86,height()-14,stamp(left));p.drawText(width()-216,height()-14,stamp(right)+" UTC");
        }
    }
};
class WorldPanel final:public QWidget {
    friend struct IdleTest;
    using Fn=std::function<void()>;
    QStringList bands={"160","80","40","30","20","17","15","12","10","6"};
    QStringList tabs={"Conditions","WSPR","Solar","Activity"};
    QStringList solarModes={"SFI","A","Kp","Forecast","X-ray","Aurora","Absorption"};
    QStringList times={"15 min","30 min","1 h","6 h","24 h"};
    QList<int> periods={900,1800,3600,21600,86400};
    int period=4,dir=0,solarMode=0;
    bool region=false,fullscreen=false,playing=false,restored=false,fixture=false;
    bool external=false;
    qint64 cursor=0,since=0,minute=-1;
    int rev=-1;
    QString mode="Conditions",selected="All",actual,previous="Conditions";
    QPushButton *inboxButton,*older,*newer,*ackAll;
    QLabel *inboxHead,*inboxNote;
    QString inboxError;
    QWidget *inboxPage,*displayPage;
    QLabel *monitorStatus;
    QMap<QString,QPushButton*> outputs;
    QMap<QString,QLabel*> layoutLabels;
    QVector<QPushButton*> inboxRows;
    int offset=0;
    QJsonObject settings,draft,state,feeds;
    QLocalSocket socket;
    QTimer clock;
    SpotMap *map;
    QWidget *screen,*setup,*keyboard,*activity,*controls,*solarControls;
    QLabel *utc,*local,*date,*headline,*sub,*setupNote,*gridNote,*status;
    QPushButton *muf,*source,*direction,*interval,*play,*showHeat,*expand,*save,*activityMode;
    QLineEdit *input;
    QPushButton *recent;
    QMap<QString,QPushButton*> tabButtons,bandButtons,options,metrics;
    QVector<QPushButton*> solarButtons,events;
    QVector<Fn> eventActions;
    TrendPlot *chart;
    bool summaryOpen=true;
    qint64 now()const{return QDateTime::currentSecsSinceEpoch();}
    QString stamp(qint64 t)const{return t?QDateTime::fromSecsSinceEpoch(t,Qt::UTC).toString("HH:mm 'UTC'"):"—";}
    QString distance(double n)const{return distanceText(n,map->miles);}
    QString age(double t)const{
        if(!t)return "no data";
        int m=qMax(0,int((now()-t)/60));
        return m<60?QString("%1 min ago").arg(m):QString("%1 h ago").arg(m/60);
    }
    QJsonObject feed(QString k)const{return feeds[k].toObject();}
    void put(QLabel *l,QString s){
        l->setText(l->fontMetrics().elidedText(s,Qt::ElideRight,l->width()-2));
    }
    QLabel *label(QWidget *p,QRect r,QString text,int size=17,QString color="#e3f0fa"){
        auto l=new QLabel(p);l->setGeometry(r);l->setTextFormat(Qt::PlainText);
        l->setStyleSheet(QString("background:transparent;color:%1;font:bold %2px 'DejaVu Sans'").arg(color).arg(size));
        put(l,text);return l;
    }
    QPushButton *button(QWidget *p,QRect r,QString title,Fn fn,bool check=false){
        auto b=new QPushButton(title,p);b->setGeometry(r);b->setCheckable(check);
        connect(b,&QPushButton::clicked,this,fn);return b;
    }
    void send(QString op){
        if(socket.state()!=QLocalSocket::ConnectedState)return;
        QJsonObject cmd{{"op",op},{"rev",rev}};
        if(op=="poll")cmd["visible"]=isVisible();
        if(op=="settings")cmd["settings"]=draft;
        if(op=="close")cmd["position"]=map->view();
        socket.write(QJsonDocument(cmd).toJson(QJsonDocument::Compact)+"\n");
    }
    Maintenance *maintenance=nullptr;
    IdleAtlas *idleAtlas;
    bool idleSession=false;
#include "hfsetup.h"
#include "hfpanel.h"
    void page(QWidget *w){
        maintenance->setVisible(w==maintenance);
        for(auto p:{screen,setup,keyboard,inboxPage,openingPage,stationPage,alertPage,areasPage,clearPage,displayPage,showPage,bandPage,triggerPage,hfMenu,hfDetail,hfSetup,hfRules,hfChoices,static_cast<QWidget*>(idleAtlas)})p->setVisible(p==w);
    }
    void toggleFull(){
        fullscreen=!fullscreen;
        map->dismiss();
        if(fullscreen){
            map->move(32,38);map->resizeChart(534);map->raise();
            expand->setGeometry(866,48,112,45);expand->setText("Exit full");expand->raise();
        }else{
            map->move(32,100);map->resizeChart(302);map->lower();
            expand->setGeometry(882,516,110,51);expand->setText("Full map");
        }
        render();
    }
    void choose(QString value){
        if(mode!="Conditions")previous=mode;
        front.select("","",0);front.playing=false;
        mode=value;cursor=0;playing=false;summaryOpen=true;
        map->dismiss();render();
    }
    void pick(QString b){
        if(front.view.isEmpty())selected=b;
        else manualPrediction=b;
        if(mode=="Solar" || mode=="Activity")mode="Conditions";
        map->dismiss();render();
    }
    void resetDefaults(){
        front.select("","",0);front.playing=false;
        manualPrediction.clear();
        selected=settings["band"].toString("All");
        mode=settings["view"].toString("Conditions");
        if(!settings["regional"].toBool())region=false;
        if(!settings["remember"].toBool())map->zoom(0);
    }
    void makeScreen(){
        map=new SpotMap(screen,302);map->move(32,100);map->setObjectName("spotMap");map->night=map->atlas=true;
        if(external)label(screen,{32,40,90,51},"WORLD",18,"#73ebcf");
        else button(screen,{32,40,90,51},"Back",[this]{hide();});
        utc=label(screen,{131,36,116,38},"",31,"#ffce5e");
        utc->setAlignment(Qt::AlignCenter);
        label(screen,{131,74,116,20},"UTC",15,"#ffce5e")->setAlignment(Qt::AlignCenter);
        local=label(screen,{250,36,128,29},"",17);
        date=label(screen,{250,65,128,28},"",15,"#abbed3");
        local->setObjectName("stationClock");
        date->setObjectName("stationDate");
        for(int i=0;i<3;i++){
            auto k=solarModes[i];
            auto b=button(screen,{382+68*i,38,64,55},k,[this,i]{solarMode=i;choose("Solar");});
            b->setStyleSheet("QPushButton{background:#102536;color:#daedff;font:bold 16px 'DejaVu Sans';border:none;border-bottom:2px solid #49819c}");
            metrics[k]=b;
        }
        muf=button(screen,{590,38,163,55},"MUF",[this]{
            if(!front.view.isEmpty()){choose("Conditions");return;}
            if(mode=="Conditions")choose(previous=="Conditions"?"WSPR":previous);
            else choose("Conditions");
        },true);
        muf->setObjectName("mufLayer");
        if(external)button(screen,{874,38,118,55},"Defaults",[this]{resetDefaults();choose(mode);});
        else button(screen,{874,38,118,55},"Setup",[this]{draft=settings;showSettings();});
        headline=label(screen,{32,403,960,25},"",16,"#73ebcf");
        sub=label(screen,{32,427,960,24},"",15,"#f6cb74");
        controls=new QWidget(screen);controls->setGeometry(32,403,960,48);
        auto cycle=[this]{region=!region;cursor=0;playing=false;render();};
        source=button(controls,{0,1,151,46},"My station",cycle);
        direction=button(controls,{157,1,120,46},"RX + TX",[this]{dir=(dir+1)%3;render();});
        interval=button(controls,{283,1,107,46},"24 h",[this]{period=(period+1)%5;cursor=0;playing=false;render();});
        showHeat=button(controls,{396,1,116,46},"Heatmap",[this]{render();},true);
        play=button(controls,{518,1,116,46},"Replay",[this]{
            if(!cursor)cursor=now()-periods[period]+qMax(60,periods[period]/60);
            playing=!playing;render();
        });
        button(controls,{640,1,85,46},"Live",[this]{cursor=0;playing=false;render();});
        status=label(controls,{735,0,225,48},"",15,"#8ee7d8");
        solarControls=new QWidget(screen);solarControls->setGeometry(32,454,960,52);
        for(int i=0;i<solarModes.size();i++)solarButtons.append(button(solarControls,{137*i,0,132,51},solarModes[i],
            [this,i]{solarMode=i;render();},true));
        chart=new TrendPlot(screen);chart->setGeometry(32,100,960,302);
        for(int i=0;i<=bands.size();i++){
            QString b=i?bands[i-1]:"All";
            bandButtons[b]=button(screen,{32+i*87,455,83,50},i?b+"m":b,[this,b]{pick(b);});
            bandButtons[b]->setObjectName("mapBand"+b);
        }
        bandButtons["60"]=button(screen,{32,455,77,50},"60m",[this]{pick("60");});
        bandButtons["60"]->hide();
        for(int i=0;i<4;i++){
            auto k=tabs[i];
            tabButtons[k]=button(screen,{32+i*132,516,126,51},k,[this,k]{choose(k);},true);
        }
        button(screen,{565,516,58,51},"−",[this]{map->zoom(1/1.5);});
        button(screen,{629,516,92,51},"Reset",[this]{map->zoom(0);});
        button(screen,{727,516,58,51},"+",[this]{map->zoom(1.5);});
        button(screen,{791,516,85,51},"QTH",[this]{map->centerHome();});
        expand=button(screen,{882,516,110,51},"Full map",[this]{toggleFull();});
        expand->setObjectName("mapSize");
        activity=new QWidget(screen);activity->setGeometry(32,100,960,302);
        activity->setAttribute(Qt::WA_StyledBackground);activity->setStyleSheet("background:#081729");
        for(int i=0;i<5;i++){
            auto b=button(activity,{8,5+i*59,944,55},"",[this,i]{if(i<eventActions.size())eventActions[i]();});
            b->setStyleSheet("QPushButton{text-align:left;background:#102639;border:none;border-bottom:1px solid #274657;padding-left:15px;color:#e4eff9;font:bold 17px 'DejaVu Sans'}");
            events.append(b);
        }
        activityMode=button(screen,{771,405,221,45},"",[this]{summaryOpen=!summaryOpen;render();});
        recent=button(screen,{577,405,185,45},"Last 30 min",[this]{region=false;dir=0;selected="All";period=1;choose("WSPR");map->showRecent(state["dials"].toObject());});
        inboxButton=button(screen,{759,38,110,55},"Alerts",[this]{
            bool unread=false;
            for(auto v:state["inbox"].toArray())if(v.toObject()["unread"].toBool()){unread=true;break;}
            selectInbox(unread?Unread:Active);
        });
        inboxButton->setObjectName("openAlerts");
    }
    void acknowledge(QJsonArray ids,int through=0){
        inboxError.clear();
        if(fixture){
            QJsonArray result;
            for(auto v:state["inbox"].toArray()){
                auto item=v.toObject();
                if(through?item["id"].toInt()<=through:ids.contains(item["id"]))item["unread"]=false;
                result.append(item);
            }
            state["inbox"]=result;refreshInbox();return;
        }
        QJsonObject cmd{{"rev",rev}};
        if(through){cmd["op"]="ackAll";cmd["through"]=through;}
        else{cmd["op"]="ack";cmd["ids"]=ids;}
        if(socket.state()!=QLocalSocket::ConnectedState ||
           socket.write(QJsonDocument(cmd).toJson(QJsonDocument::Compact)+"\n")<0){
            inboxError="WorldView offline. Try marking alerts again.";
            put(inboxNote,inboxError);
        }
    }
#include "openingdetail.h"
#include "alertrules.h"
    enum InboxView { Active,Unread,History };
    InboxView inboxView=Active;
    QVector<QPushButton*> inboxTabs;
    QWidget *clearPage;
    QPushButton *inboxBack,*clearHistory,*confirmClear,*cancelClear;
    QLabel *clearTitle,*clearSummary,*clearWarning,*clearDetails,*clearKeep,*emptyInbox;
    QString clearToken;
    void selectInbox(InboxView view){
        inboxView=view;offset=0;requestId=-1;inboxOrder.clear();inboxError.clear();
        page(inboxPage);refreshInbox();
    }
    void finishClear(QString message){
        confirmClear->setEnabled(true);cancelClear->setEnabled(true);
        if(clearPage->isHidden())return;
        clearToken.clear();inboxError=message;
        page(inboxPage);refreshInbox();
    }
    void makeClearPage(){
        clearPage=new QWidget(this);clearPage->setGeometry(rect());
        clearTitle=label(clearPage,{36,40,948,54},"Opening alerts   /   Clear history",23,"#ffce5e");
        clearSummary=label(clearPage,{36,144,948,56},"",25);
        clearWarning=label(clearPage,{36,212,948,48},"",19,"#ffcd77");
        clearDetails=label(clearPage,{36,278,948,48},"Saved details for these alerts will also be deleted. This cannot be undone.",18);
        clearKeep=label(clearPage,{36,333,948,48},"Active openings, WSPR reports and alert settings will stay on the K4.",18,"#afcadd");
        cancelClear=button(clearPage,{36,493,204,60},"Cancel",[this]{finishClear("");});
        confirmClear=button(clearPage,{643,493,345,60},"Delete inactive alerts",[this]{
            if(fixture){
                QJsonArray kept;
                for(auto v:state["inbox"].toArray())if(v.toObject()["current"].toBool())kept.append(v);
                state["inbox"]=kept;finishClear("History cleared.");return;
            }
            QJsonObject cmd{{"op","clearHistory"},{"token",clearToken}};
            if(clearToken.isEmpty() || socket.state()!=QLocalSocket::ConnectedState ||
               socket.write(QJsonDocument(cmd).toJson(QJsonDocument::Compact)+"\n")<0){
                finishClear("WorldView unavailable. Check history and try again.");return;
            }
            confirmClear->setEnabled(false);cancelClear->setEnabled(false);
        });
        confirmClear->setStyleSheet("QPushButton:enabled{background:#9c3038;color:white}");
    }
    void makeInbox(){
        makeClearPage();
        inboxBack=button(inboxPage,{32,40,111,51},"Back",[this]{
            requestId=-1;
            if(idleSession){page(idleAtlas);idleAtlas->sync(state,now(),true);}
            else{page(screen);render();}
        });
        inboxHead=label(inboxPage,{161,40,427,51},"Opening alerts",20);
        if(!external)button(inboxPage,{592,40,165,51},"Alert Setup",[this]{editRules(true);});
        clearHistory=button(inboxPage,{770,40,222,51},"Clear History",[this]{
            if(inboxView!=History || displayedInbox.isEmpty())return;
            int unread=0;
            for(auto v:displayedInbox)if(v.toObject()["unread"].toBool())++unread;
            clearToken=state["historyToken"].toString();
            put(clearSummary,QString("Permanently delete %1 inactive %2?").arg(displayedInbox.size())
                .arg(displayedInbox.size()==1?"alert":"alerts"));
            put(clearWarning,unread?QString("This includes %1 unread %2.").arg(unread).arg(unread==1?"alert":"alerts"):
                "All inactive alerts have been read.");
            page(clearPage);
        });
        clearHistory->setStyleSheet("QPushButton:enabled{color:#ffaaa2;border-color:#b35f58}");
        ackAll=button(inboxPage,{770,40,222,51},"Mark all read",[this]{
            int through=0;
            for(auto item:displayedInbox)through=qMax(through,item.toObject()["id"].toInt());
            if(through)acknowledge({},through);
        });
        for(int i=0;i<3;++i){
            auto tab=button(inboxPage,{32+322*i,102,316,48},"",[this,i]{selectInbox(InboxView(i));},true);
            tab->setObjectName("alertTab"+QString::number(i));
            tab->setStyleSheet("QPushButton{background:#0c1d2d;border:none;border-bottom:2px solid #354e63;border-radius:0;color:#b9cfe1}"
                "QPushButton:checked{background:#153947;color:#77efda;border-bottom:3px solid #77efda}");
            inboxTabs.append(tab);
        }
        emptyInbox=label(inboxPage,{32,278,960,62},"",22,"#afcadd");
        emptyInbox->setAlignment(Qt::AlignCenter);
        setInboxRows(6);
        inboxNote=label(inboxPage,{32,510,661,60},"",16,"#acc9d9");
        newer=button(inboxPage,{702,516,138,49},"Previous",[this]{offset=qMax(0,offset-inboxRows.size());refreshInbox();});
        older=button(inboxPage,{854,516,138,49},"Next",[this]{offset+=inboxRows.size();refreshInbox();});
    }
    void setInboxRows(int count){
        while(inboxRows.size()>count)delete inboxRows.takeLast();
        for(int i=inboxRows.size();i<count;++i){
            auto b=button(inboxPage,{32,160+58*i,960,53},"",[this,i]{viewAlert(offset+i);});
            b->setObjectName("alertRow"+QString::number(i));
            inboxRows.append(b);
        }
        offset=offset/count*count;
    }
    void refreshInbox(){
        QJsonArray list;
        int count=0,active=0,history=0;
        for(auto v:state["inbox"].toArray()){
            auto r=v.toObject();
            bool current=r["current"].toBool(),unread=r["unread"].toBool();
            if(current)++active;else ++history;
            if(unread)++count;
            if(inboxView==Unread?unread:inboxView==Active?current:!current)list.append(v);
        }
        QStringList names={"Active","Unread","History"};
        int totals[]={active,count,history};
        for(int i=0;i<3;++i){
            inboxTabs[i]->setChecked(i==inboxView);
            inboxTabs[i]->setText(names[i]+"   "+QString::number(totals[i]));
        }
        if(!inboxPage->isHidden() || !openingPage->isHidden() || !stationPage->isHidden()){
            QHash<int,QJsonValue> current;
            for(auto v:list)current.insert(v.toObject()["id"].toInt(),v);
            QJsonArray stable;
            for(auto id:inboxOrder)if(current.contains(id))stable.append(current.take(id));
            for(auto v:list)if(current.contains(v.toObject()["id"].toInt()))stable.append(v);
            list=stable;
        }
        inboxOrder.clear();
        for(auto v:list)inboxOrder.append(v.toObject()["id"].toInt());
        displayedInbox=list;
        int rows=inboxRows.size();
        offset=qMin(offset,qMax(0,(list.size()-1)/rows*rows));
        inboxButton->setText(count?QString("Alerts %1").arg(count):"Alerts");
        inboxButton->setStyleSheet(count?"QPushButton{background:#f4c362;color:#07121e;border:none;font:bold 16px 'DejaVu Sans'}":"");
        inboxButton->setGeometry(fullscreen?QRect(36,48,112,45):QRect(759,38,110,55));
        if(fullscreen)inboxButton->raise();
        put(inboxHead,list.size()>rows?QString("Opening alerts    ·    %1–%2 of %3").arg(offset+1).arg(qMin(offset+rows,list.size())).arg(list.size()):"Opening alerts");
        emptyInbox->setVisible(list.isEmpty());
        put(emptyInbox,QStringList{"No active openings","No unread alerts","No inactive alerts"}[inboxView]);
        clearHistory->setVisible(inboxView==History);
        clearHistory->setEnabled(history>0);
        ackAll->setVisible(inboxView==Unread);
        ackAll->setEnabled(count>0);
        newer->setEnabled(offset>0);older->setEnabled(offset+rows<list.size());
        for(int i=0;i<rows;i++){
            auto b=inboxRows[i];int n=offset+i;
            b->setVisible(n<list.size());
            if(n>=list.size())continue;
            auto item=list[n].toObject();bool fresh=item["unread"].toBool();
            QString band=item["band"].toString();
            auto date=QDateTime::fromSecsSinceEpoch(item["last"].toDouble(),Qt::UTC).toString("dd MMM  HH:mm 'UTC'");
            auto txt=(fresh?QString("NEW    "):QString())+(band.isEmpty()?"":band+" m     ")+item["source"].toString()+
                "    "+item["region"].toString(item["direction"].toString())+"    ·    "+date+"    ·    "+eventStatus(item)+"    ›";
            b->setStyleSheet(QString("QPushButton{text-align:left;background:#102639;border:none;border-left:4px solid %1;padding-left:16px;color:%1}").arg(fresh?"#ffcf70":"#b6cede"));
            b->setText(b->fontMetrics().elidedText(txt,Qt::ElideRight,b->width()-50));
        }
        QString hint=inboxView==History?"History includes all inactive alerts, including unread ones.":
            inboxView==Active?"Current openings include fading paths and predictions.":
            !count?"All alerts read.":"Read alerts leave this view and remain in Active or History.";
        put(inboxNote,!inboxError.isEmpty()?inboxError:!settings["alerts"].toBool()?"Opening alerts are off. Tap Alert Setup to enable them.":hint);
    }
    QString displayName(QString key)const{
        auto value=draft[key].toString("K4");
        return value=="WSPR"?"WSPR grid":value=="K4"?"K4 default":value;
    }
    #include "showsetup.h"
    void refreshDisplay(){
        auto monitor=externalScreen();
        put(monitorStatus,monitor?QString("%1   ·   %2 × %3").arg(monitor->name()).arg(monitor->size().width()).arg(monitor->size().height()):
            "No monitor connected. Main K4 display works independently.");
        for(auto it=layoutLabels.begin();it!=layoutLabels.end();++it)
            it.value()->setVisible(draft[it.key()].toString()=="WorldView");
        for(auto it=outputs.begin();it!=outputs.end();++it){
            auto key=it.key().section('_',0,0),value=it.key().section('_',1);
            if(value=="options"){
                it.value()->setVisible(draft[key].toString()=="WorldView");
                it.value()->setText("Maps && rotation  ·  "+draft.value(key+"Show").toObject().value("mode").toString("Fixed")+"  ›");
                continue;
            }
            if(key.endsWith("Full")){
                it.value()->setVisible(draft[key.chopped(4)].toString()=="WorldView");
                it.value()->setChecked(draft[key].toBool()==(value=="full"));
                continue;
            }
            bool delay=key=="idle" || key=="externalIdle";
            it.value()->setEnabled(!delay || draft[key=="idle"?"main":"external"].toString("K4")!="K4");
            it.value()->setChecked(it.value()->isEnabled() && (delay?draft[key].toInt()==value.toInt():draft[key].toString("K4")==value));
        }
    }
    void makeSettings(){
        label(setup,{32,38,191,53},"Setup",23);
        button(setup,{233,39,198,50},"Propagation",[this]{hfDraft=draft["hf"].toObject();refreshHFSetup();});
        button(setup,{443,39,252,50},"Display options",[this]{refreshDisplay();page(displayPage);});
        displayPage=new QWidget(this);displayPage->setGeometry(rect());
        label(displayPage,{32,38,760,53},"SETUP    /    Idle displays",23);
        button(displayPage,{850,39,142,50},"Done",[this]{showSettings();});
        monitorStatus=label(displayPage,{324,316,668,32},"",16,"#ffcf75");
        for(int i=0;i<2;++i){
            int y=94+i*222;
            QString key=i?"external":"main",delay=i?"externalIdle":"idle";
            label(displayPage,{32,y,290,32},i?"External monitor":"Main K4 display",20,"#73ebcf");
            if(!i)label(displayPage,{324,y,668,32},"Select WorldView for maps and rotation on the radio.",16);
            auto choice=[this,key](QString field,QString value,QRect rect,QString title){
                auto b=button(displayPage,rect,title,[this,key,field,value]{
                    if(field==key){
                        draft[key]=value;
                        if(key=="main" && value!="K4" && !draft["idle"].toInt())draft["idle"]=5;
                    }else if(field.endsWith("Full"))draft[field]=(value=="full");
                    else draft[field]=value.toInt();
                    refreshDisplay();
                },true);
                b->setObjectName(field+"_"+value);
                outputs[b->objectName()]=b;
            };
            choice(key,"K4",{32,y+36,312,50},"K4 default");
            choice(key,"WSPR",{356,y+36,312,50},"WSPR grid");
            choice(key,"WorldView",{680,y+36,312,50},"WorldView");
            label(displayPage,{32,y+94,144,48},"Idle minutes",16,"#a8c5d8");
            int x=176;
            if(i){choice(delay,"0",{x,y+94,112,48},"Always");x+=120;}
            int step=(1000-x)/8;
            for(int n:{1,2,5,10,15,30,60,120}){
                choice(delay,QString::number(n),{x,y+94,step-8,48},QString::number(n));
                x+=step;
            }
            layoutLabels[key]=label(displayPage,{32,y+150,144,48},"WorldView",16,"#a8c5d8");
            choice(key+"Full","regular",{176,y+150,248,48},"Regular map");
            choice(key+"Full","full",{432,y+150,232,48},"Full map");
            auto optionsButton=button(displayPage,{672,y+150,320,48},"Maps",[this,key]{showOptions(key);});
            optionsButton->setObjectName(key+"_options");outputs[key+"_options"]=optionsButton;
        }
        label(displayPage,{32,530,960,34},"Tap Done, then Save in Setup. The K4 button on the map returns to the radio.",16,"#a8c5d8");
        button(setup,{707,39,133,50},"Cancel",[this]{page(screen);});
        save=button(setup,{850,39,142,50},"Save",[this]{
            if(fixture){settings=draft;resetDefaults();page(screen);render();return;}
            if(socket.state()!=QLocalSocket::ConnectedState){put(setupNote,"Service offline   ·   Settings not saved");return;}
            send("settings");save->setEnabled(false);
        });
        QStringList names={"Station grid","Default view","Manual live band","Main idle display","Distance","Solar data","Regional WSPR","Opening alerts","Country labels","Borders","Grid squares","Distance rings","Remember map","Dormant mode"};
        QStringList keys={"grid","view","band","idle","units","solar","regional","alerts","labels","borders","lines","rings","remember","dormant"};
        for(int i=0;i<keys.size();++i){
            QString k=keys[i];int x=32+(i>=12?224:322)*(i%3),y=97+80*(i/3),width=i>=12?204:302;
            label(setup,{x,y,width,25},names[i],16,"#a8c5d8");
            auto b=button(setup,{x,y+25,width,47},"",[this,k]{
                if(k=="alerts"){editRules(false);return;}
                if(k=="grid"){input->setText(draft[k].toString());page(keyboard);input->setFocus();return;}
                if(k=="idle"){
                    refreshDisplay();page(displayPage);return;
                }else if(draft[k].isBool())draft[k]=!draft[k].toBool();
                else{
                    QStringList list=k=="view"?tabs:k=="units"?QStringList{"km","mi"}:QStringList{"All","Follow"}+bands;
                    draft[k]=list[(list.indexOf(draft[k].toString())+1)%list.size()];
                }
                showSettings();
            });
            b->setObjectName("setting");options[k]=b;
        }
        label(setup,{480,417,498,25},"WSPR + WorldView",16,"#a8c5d8");
        button(setup,{480,442,258,47},"Upgrade from USB",[this]{page(maintenance);maintenance->open(false);});
        button(setup,{758,442,220,47},"Uninstall",[this]{page(maintenance);maintenance->open(true);});
        setupNote=label(setup,{32,506,960,30},"",16,"#ffcf75");
        label(setup,{32,538,960,29},"Regional WSPR sends nearby grid squares to WSPR Live. Map selections never tune the K4.",15);
        gridNote=label(keyboard,{32,42,960,44},"Station grid   ·   Leave blank to use the WSPR grid",21,"#ffcb52");
        input=new QLineEdit(keyboard);input->setGeometry(32,94,960,54);input->setMaxLength(6);
        input->setStyleSheet("background:#101e2a;color:white;font:22px 'DejaVu Sans';border:1px solid #78dfbc;padding:6px");
        stationKeyboard(keyboard,input);
        auto accept=[this]{
            QString s=input->text().trimmed().toUpper();QPointF pos;
            if(!s.isEmpty() && !location(s,pos)){put(gridNote,"Enter a four or six character Maidenhead grid");return;}
            draft["grid"]=s;showSettings();
        };
        connect(input,&QLineEdit::returnPressed,this,accept);
        button(keyboard,{32,491,193,64},"Save",accept);
        button(keyboard,{237,491,193,64},"Cancel",[this]{showSettings();});
    }
    void showSettings(){
        for(auto i=options.begin();i!=options.end();++i){
            auto v=draft[i.key()];auto s=v.toString();
            if(v.isBool())s=v.toBool()?"On":"Off";
            if(i.key()=="alerts")s+="   ·   Alert Setup";
            if(i.key()=="grid" && s.isEmpty())s="Use WSPR   "+state["stationGrid"].toString();
            if(i.key()=="band" && bands.contains(s))s+=" m";
            if(i.key()=="band" && s=="Follow")s="Follow K4";
            if(i.key()=="band" && s=="All")s="All bands";
            if(i.key()=="idle")s=displayName("main")+(draft["main"].toString("K4")=="K4"?QString():"   "+QString::number(v.toInt())+" min");
            i.value()->setText(s+"    ›");
        }
        QStringList busy;
        if(draft["solar"].toBool())busy<<"Solar data";
        if(draft["regional"].toBool())busy<<"Regional WSPR";
        if(draft["alerts"].toBool())busy<<"Opening alerts";
        if(draft["main"].toString("K4")!="K4")busy<<"Main display";
        if(draft["external"].toString("K4")!="K4")busy<<"External display";
        if(draft["dormant"].toBool())
            put(setupNote,busy.isEmpty()?"Sleeps when closed. Open WorldView to resume.":"Stays awake for "+busy.join(", ")+".");
        else put(setupNote,"Main   ·   "+displayName("main")+"       /       External   ·   "+displayName("external")+"       /       Change in Display options");
        page(setup);
    }

    QString spotBand(QJsonObject s)const{
        int freq=s["freq"].toVariant().toInt();
        auto dials=state["dials"].toObject();
        for(auto &b:bands)if(wsprOffset(freq-dials[b].toInt()))return b;
        return {};
    }
    int dial(QString b)const{return state["dials"].toObject()[b].toInt();}
    QString compass(int bearing)const{
        static const QStringList points={"N","NE","E","SE","S","SW","W","NW"};
        return points[((bearing+22)/45)%8];
    }
    void updateTime(){
        auto t=QDateTime::currentDateTimeUtc();
        put(utc,t.toString("HH:mm"));
        auto offset=state["utcOffset"];
        if(offset.isDouble()){
            auto here=t.addSecs(offset.toInt());
            put(local,here.toString("HH:mm 'local'"));
            put(date,here.toString("dd MMM yyyy"));
        }else{
            put(local,"--:-- local");
            put(date,state["grid"].toString().isEmpty()?"Set grid":"Zone unknown");
        }
        if(state["tx"].toBool())put(date,"WSPR TX");
        else if(state["armed"].toBool())put(date,"TX enabled");
    }
    void solarPage(){
        auto name=solarModes[solarMode];
        for(int i=0;i<solarButtons.size();++i)solarButtons[i]->setChecked(i==solarMode);
        QString kind=solarMode==4?"xray":solarMode==5?"aurora":solarMode==6?"drap":"solar";
        auto data=feed(kind);
        qint64 t=data["epoch"].toDouble();
        bool stale=now()-t>(solarMode<4?28800:solarMode==5?5400:1800);
        if(solarMode>=5){
            if(!stale)map->weatherGrid(data["cells"].toArray(),solarMode==5);
            put(headline,(solarMode==5?"Auroral oval   ·   NOAA OVATION   ·   Forecast "+stamp(data["forecast"].toDouble()):
                "HF absorption   ·   NOAA D-RAP   ·   Yellow to red indicates increasing affected frequency"));
            put(sub,!t?"No current data":(stale?"Expired overlay hidden   ·   ":"Observed   ·   ")+age(t));
            return;
        }
        auto field=QStringList{"sfi","kp","kp","forecast","points"}[solarMode];
        chart->daily=solarMode==1;
        chart->forecast=solarMode==3;
        auto points=chart->daily?dailyAp(data[field].toArray(),now()):data[field].toArray();
        if(chart->forecast){
            while(!points.isEmpty() && points.first().toArray()[0].toDouble()<=now())points.removeFirst();
            name="Kp forecast";
            if(points.isEmpty())t=0;
        }
        if(chart->daily){
            name="Ap";
            t=points.isEmpty()?0:qint64(points.last().toArray()[0].toDouble());
            stale=stale || now()-t>=2*86400;
        }
        chart->series.clear();chart->unit="";
        chart->heading=QStringList{"Solar flux   ·   10.7 cm   ·   7 days","Daily planetary A-index   ·   Last 7 complete UTC days",
            "Planetary Kp   ·   7 days","Forecast Kp   ·   3-hour periods   ·   UTC","GOES X-ray flux   ·   log10 W/m²   ·   6 hours"}[solarMode];
        for(auto v:points){
            auto a=v.toArray();
            double y=a[1].toDouble();
            if(solarMode==4)y=std::log10(qMax(1e-12,y));
            chart->series.append({a[0].toDouble(),y});
        }
        chart->update();
        QString value="Unavailable";
        if(!points.isEmpty()){
            auto point=solarMode==3?points.first().toArray():points.last().toArray();
            t=point[0].toDouble();
            auto y=point[1].toDouble();
            value=QString::number(y,'g',4);
            if(solarMode==4){
                int level=qBound(0,int(std::floor(std::log10(qMax(1e-12,y))))+8,4);
                value=QString("ABCMX"[level])+QString::number(y/std::pow(10.,level-8),'f',1);
            }
        }
        auto when=chart->daily && t?QDateTime::fromSecsSinceEpoch(t,Qt::UTC).toString("dd MMM yyyy 'UTC'"):stamp(t);
        if(chart->forecast && t)when=QDateTime::fromSecsSinceEpoch(t,Qt::UTC).toString("ddd dd MMM  HH:mm 'UTC'");
        put(headline,name+"    "+value+"     ·     "+when+"     ·     NOAA Space Weather Prediction Center");
        put(sub,!t?"No observations available":(stale?"Cached   ·   ":"Updated   ·   ")+age(data["updated"].toDouble())+
            (solarMode==4?"     ·     See Absorption for estimated HF impact":""));
    }
    void activityPage(const QJsonArray &rows){
        qint64 start=qMax(since,now()-86400);
        if(!since)start=now()-1800;
        QSet<QString> received,heard,entities,used;
        int count=0;
        QJsonObject far[2];double lengths[2]={-1,-1};
        for(auto v:rows){
            auto r=v.toObject();if(r["epoch"].toDouble()<start)continue;
            bool tx=r["tx_sign"].toString()==state["call"].toString();
            QString who=r[tx?"rx_sign":"tx_sign"].toString();
            QPointF pos;if(!location(r[tx?"rx_loc":"tx_loc"].toString(),pos))continue;
            (tx?heard:received).insert(who);entities.insert(entity(who));used.insert(spotBand(r));++count;
            double km=6371*angle(map->reports.home,pos);
            if(km>lengths[tx]){lengths[tx]=km;far[tx]=r;}
        }
        entities.remove("");used.remove("");
        eventActions.clear();
        auto row=[this](QString s,Fn action){
            auto b=events[eventActions.size()];
            b->setEnabled(bool(action));b->setText(b->fontMetrics().elidedText(s,Qt::ElideRight,898));eventActions.append(action);
        };
        row(QString("Since %1   ·   %2 reports   ·   %3 RX stations   ·   %4 heard me   ·   %5 entities").arg(stamp(start)).arg(count)
            .arg(received.size()).arg(heard.size()).arg(entities.size()),[this]{summaryOpen=false;render();});
        for(int k=0;k<=1;++k){
            QString title=k?"Farthest TX     ":"Farthest RX     ";auto r=far[k];
            if(r.isEmpty()){row(title+"No report in this interval",{});continue;}
            row(title+r[k?"rx_sign":"tx_sign"].toString()+"     "+distance(lengths[k])+"     "+spotBand(r)+" m     "+stamp(r["epoch"].toDouble())+"    ›",
                [this,r,k]{region=false;dir=k?2:1;period=4;selected=spotBand(r);choose("WSPR");map->zoom(0);map->openRecord(r);});
        }
        QStringList list;for(auto &b:bands)if(used.contains(b))list<<b+"m";
        row("Bands heard     "+(list.isEmpty()?QString("No reports"):list.join("   ")),[this]{region=false;dir=0;period=4;selected="All";choose("WSPR");});
        auto h=feed("solar")["kp"].toArray();QString change="Kp history unavailable";
        if(!h.isEmpty()){
            double first=h.last().toArray()[1].toDouble();
            for(auto v:h)if(v.toArray()[0].toDouble()<=start)first=v.toArray()[1].toDouble();
            change=QString("Kp    %1  →  %2").arg(first).arg(h.last().toArray()[1].toDouble());
        }
        row(change+"     ·     Solar history   ›",[this]{solarMode=2;choose("Solar");});
        put(headline,"While away    ·    "+age(start)+"    ·    Personal WSPR observations");
        put(sub,summaryOpen?"Tap a report for its location and frequency":"Showing observations since your last visit");
        activityMode->setText(summaryOpen?"View activity map":"View summary");
    }
    void render(){
        if(settings.isEmpty() || screen->isHidden())return;
        updateTime();
        bool ws=mode=="WSPR",cond=mode=="Conditions",sol=mode=="Solar",act=mode=="Activity";
        bool running=fixture||socket.state()==QLocalSocket::ConnectedState;
        bool planning=cond && !front.view.isEmpty();
        planMenu->setVisible(cond && !planning && !fullscreen);
        headline->resize(cond?717:960,25);sub->resize(cond?717:960,24);
        hfBar->hide();map->hfLegend.clear();map->hfCompare=false;map->hfWarn.clear();
        actual=planning?manualPrediction:selected=="Follow"?state["radio"].toString():selected;
        if(actual.isEmpty() || (!planning && actual=="60"))actual="All";
        auto solar=feed("solar"),model=feed("model"),sensors=feed("sensors");
        auto kp=solar["kp"].toArray(),sfi=solar["sfi"].toArray();
        if(now()-model["epoch"].toDouble()>=3600)model={};
        if(now()-sensors["epoch"].toDouble()>=3600 && !sensors["sites"].isArray())sensors={};
        auto metric=[](QJsonArray list,int col,int maxAge){
            if(list.isEmpty())return QString("—");
            auto point=list.last().toArray();
            return QDateTime::currentSecsSinceEpoch()-point[0].toDouble()>maxAge?QString("—"):QString::number(point[col].toDouble(),'g',3);
        };
        metrics["SFI"]->setText("SFI\n"+metric(sfi,1,129600));
        metrics["A"]->setText("A\n"+metric(dailyAp(kp,now()),1,2*86400-1));
        metrics["Kp"]->setText("Kp\n"+metric(kp,1,28800));
        auto mhz=model["mufd"].toDouble();
        muf->setText(mhz>0?QString("MUF(3000)\n%1 MHz").arg(mhz,0,'f',1):"MUF map");
        muf->setChecked(cond && !planning);
        for(auto k:tabs)tabButtons[k]->setChecked(mode==k);
        chart->setVisible(sol && solarMode<5 && !fullscreen);
        solarControls->setVisible(sol);controls->setVisible(ws);
        activity->setVisible(act && summaryOpen && !fullscreen);activityMode->setVisible(act);recent->setVisible(act);
        headline->setVisible(!ws && !planning);sub->setVisible(!ws && !planning);
        map->miles=settings["units"].toString()=="mi";
        map->borders=settings["borders"].toBool();map->maiden=settings["lines"].toBool();
        map->rings=settings["rings"].toBool();map->labels=settings["labels"].toBool();
        map->heat=ws && showHeat->isChecked();map->solarOnly=sol;
        map->timeCursor=ws?cursor:0;map->overlay=QImage();
        if(map->showingMuf()!=(cond && !planning))map->setIonosphere(cond && !planning);
        auto grid=state["grid"].toString(),call=state["call"].toString();
        auto stationGrid=state["stationGrid"].toString();
        QJsonArray mine,filtered;QVector<QJsonValue> sorted;
        auto finish=cursor?cursor:now();
        auto start=act?qMax(since,now()-86400):cond?now()-86400:cursor?qMax(now()-periods[period],cursor-qMin(1800,periods[period])):finish-periods[period];
        auto available=state["paths"].toArray();
        if(grid.left(4)==stationGrid.left(4) && !call.isEmpty())mine=available;
        auto all=planning?QJsonArray{}:ws && region?state["public"].toArray():mine;
        QHash<QString,int> here,near;
        QMap<QString,QString> directions;
        for(bool regional:{false,true}){
            auto records=regional?state["public"].toArray():mine;
            for(auto v:records){
                auto s=v.toObject();auto t=s["epoch"].toDouble();
                if(t<now()-1800 || t>now())continue;
                if(regional && (s["tx_sign"].toString()==call||s["rx_sign"].toString()==call))continue;
                QString b=spotBand(s);if(b.isEmpty())continue;
                (regional?near:here)[b]++;
                QPointF a,z;
                bool tx=regional?s["nearTx"].toBool():s["tx_sign"].toString()==call;
                if(!directions.contains(b) && location(grid,a) && location(s[tx?"rx_loc":"tx_loc"].toString(),z))
                    directions[b]=compass(heading(a,z));
            }
        }
        for(auto v:all){
            auto s=v.toObject();auto epoch=s["epoch"].toDouble();
            if(epoch<start || epoch>finish)continue;
            if(!act && actual!="All" && spotBand(s)!=actual)continue;
            bool tx=s["public"].toBool()?s["nearTx"].toBool():s["tx_sign"].toString()==call;
            if(ws && ((dir==1 && tx)||(dir==2 && !tx)))continue;
            sorted.append(v);
        }
        std::stable_sort(sorted.begin(),sorted.end(),[](const QJsonValue &a,const QJsonValue &b){return a.toObject()["epoch"].toDouble()>b.toObject()["epoch"].toDouble();});
        for(auto v:sorted)filtered.append(v);
        map->reports.load(call.isEmpty()?"@":call,grid,filtered);
        map->regional=model;
        map->sites=sensors["sites"].toArray();
        map->setBand(dial(actual));
        auto sectors=model["sectors"].toArray();
        auto maxima=f2Limits(sectors);
        int known=maxima.size();
        int best=-1;QString bestBand;
        QSet<QString> seen;
        for(auto it=bandButtons.begin();it!=bandButtons.end();++it){
            auto b=it.key();auto button=it.value();
            auto order=planning?hfBands()+QStringList{"6"}:QStringList{"All"}+bands;
            button->setVisible(!sol && order.contains(b));
            if(!order.contains(b))continue;
            button->move(32+order.indexOf(b)*87,455);
            button->setEnabled(!planning || (b!="6" && front.view!="Best"));
            if(planning){
                button->setText(b+"m");
                auto style=QString("QPushButton{font:bold 16px 'DejaVu Sans';background:%1;color:%2;border:none;border-bottom:3px solid %2;border-radius:0}")
                    .arg((actual==b && front.view!="Best")?"#245f65":"#0b1b29",b=="6"?"#526778":front.view=="Best"?bandColor(hfBands().indexOf(b)).name():"#cdece8");
                if(button->styleSheet()!=style)button->setStyleSheet(style);
                continue;
            }
            int open=0;for(auto v:maxima)if(v>=(dial(b)+1500)/1e6)++open;
            auto trend=state["trend"].toObject();
            double change=known>=18?trend[b+"coverage"].toDouble():near[b]?trend[b+"spots"].toDouble():0;
            QString arrow=change>0?" ↑":change<0?" ↓":"";
            QString color=known<18 || b=="6"?"#95acc1":open>=12?"#66e2ad":open?"#f7cb5c":"#ff9861";
            if(b=="All")color="#c4d6e4";
            else{

                if(here[b]||near[b]>=2)seen.insert(b);
                if(here[b]+near[b]>best){best=here[b]+near[b];bestBand=b;}
                button->setText(b+"m"+(b=="6"?QString():arrow));
            }
            QString style=QString("QPushButton{color:%1;font:bold 16px 'DejaVu Sans';border:none;border-bottom:3px solid %1;background:%2;border-radius:0}")
                .arg(color,b==actual?"#2a526e":"#0b1b29");
            if(button->styleSheet()!=style)button->setStyleSheet(style);
        }
        refreshInbox();
        fullInfo->setVisible(planning && fullscreen);
        if(planning)paintPlan();
        else if(cond){
            if(actual!="All" && actual!="6")map->coverage((dial(actual)+1500)/1e6);
            auto b=actual=="All"?bestBand:actual;
            QString reference=here[b]?QString("%1 verified here").arg(here[b]):near[b]?QString("%1 regional").arg(near[b]):"No recent reports";
            if(actual=="All"){
                put(headline,grid.isEmpty()?"Set your station grid in Setup for local coverage":"Predicted F2   ·   Green favorable    Yellow marginal    Orange poor    Gray unknown");
                put(sub,best>0?QString("Last 30 min     %1 m   ·   %2    %3    ·    %4 active bands").arg(b,reference,directions[b]).arg(seen.size()):
                    "Band colors    ·    Green favorable     Yellow marginal     Orange poor     Gray insufficient data");
            }else{
                QString predict=map->skip==-1?"Insufficient F2 data":map->skip==-2?"No modeled return within "+distance(3000):
                  "Nearest F2 return ≈ "+distance(map->skip);
                put(headline,actual+" m     "+predict+"    ·    Teal predicted    Amber marginal    ·    "+age(model["epoch"].toDouble()));
                put(sub,reference+"   "+directions[b]+"   ·   30 min     |     "+(map->observed?"Gold   ·   Farthest WSPR in 24 h   "+distance(map->observed):"No WSPR distance in 24 h"));
            }
            if(actual=="6")put(headline,"6 m   ·   WSPR observations only. The F2 model does not predict sporadic E.");
            if(grid.isEmpty())put(headline,"Set your station grid in Setup for local coverage");
            if(!settings["solar"].toBool())put(headline,"Solar data disabled in Setup");

        }else if(ws){
            source->setText(region?"Regional":"My station");source->setEnabled(settings["regional"].toBool() && !grid.isEmpty());
            direction->setText(QStringList{"RX + TX","RX","TX"}[dir]);interval->setText(times[period]);
            play->setText(playing?"Pause":cursor?"Resume":"Replay");
            if(map->heat)map->density();
            put(status,cursor?stamp(cursor):region?QString("%1   ·   %2").arg(filtered.size()).arg(age(feed("regional")["epoch"].toDouble())):
                QString("%1 reports   ·   %2").arg(filtered.size()).arg(state["monitoring"].toBool()?"Live":"History"));
        }else if(sol)solarPage();
        else activityPage(mine);
        if(!running && planning)put(planNote,"WorldView offline   ·   Cached display");
        if(!running)put(headline,"WorldView offline   ·   Cached display");
        map->update();
    }

    void hideEvent(QHideEvent*)override{
        if(fullscreen)toggleFull();
        playing=false;cursor=0;
        if(!external)send(idleSession?"poll":"close");
        if(!external)idleSession=false;
    }
#include "monitoralerts.h"
public:
    void monitorSize(QSize size){
        if(!external)return;
        setFixedSize(size);
        idleAtlas->monitorSize(size);
        layoutMonitorPath();
        layoutMonitorAlerts();
        for(auto p:{screen,hfMenu,hfRules})
            p->move((width()-p->width())/2,(height()-p->height())/2);
    }
    void monitorMotion(){if(external && !idleAtlas->isHidden())idleAtlas->motion();}
    std::function<void()> exitIdle;
    ~WorldPanel() override {
        clock.stop();
        socket.disconnect(this);
        socket.abort();
    }
    void suspendMonitor(){
        if(!external)return;
        clock.stop();
        playing=false;cursor=0;
        hide();
        socket.abort();
        rev=-1;
    }
    void resumeMonitor(){
        if(!external)return;
        page(idleAtlas);idleAtlas->start();idleAtlas->sync(state,now(),true);
        show();
        if(!fixture){
            clock.start(1000);
            if(socket.state()==QLocalSocket::UnconnectedState)
                socket.connectToServer("/run/k4-world/world.sock");
        }
    }
    void ingest(QJsonObject v){
        if(v["dormant"].toBool() && !isVisible())clock.stop();
        if(v.contains("hf")){ingestHF(v["hf"].toObject());return;}
        if(v.contains("opening")){showOpening(v["opening"].toObject());return;}
        if(v.contains("error")){
            if(showPending){endShowSave(v["error"].toString());return;}
            if(!clearPage->isHidden()){
                finishClear(v["error"].toString());
            }else if(!alertPage->isHidden()){
                ruleSave->setEnabled(true);put(ruleNote,v["error"].toString());
            }else if(!inboxPage->isHidden() || !openingPage->isHidden() || !stationPage->isHidden()){
                inboxError=v["error"].toString();put(inboxNote,inboxError);
            }else{save->setEnabled(true);put(setupNote,v["error"].toString());}
            return;
        }
        bool changed=v.contains("settings");
        bool first=settings.isEmpty();
        QString last=state["radio"].toString();
        for(auto i=v.begin();i!=v.end();++i)state[i.key()]=i.value();
        since=state["since"].toDouble();rev=state["rev"].toInt();
        if(changed){
            auto prior=settings;
            settings=v["settings"].toObject();feeds=v["feeds"].toObject();refreshInbox();
            if(showPending && v["settingsSaved"].toBool()){
                endShowSave({});
                resetDefaults();
                send("close");
                present(true);
                return;
            }
            if(external && !first && (prior["band"]!=settings["band"] || prior["view"]!=settings["view"]))
                resetDefaults();
            if(v.contains("historyCleared"))finishClear("History cleared.");
            if(!ruleSave->isEnabled() && v["settingsSaved"].toBool()){
                ruleSave->setEnabled(true);page(inboxPage);refreshInbox();
            }
            if(first || (!save->isEnabled() && v["settingsSaved"].toBool())){
                bool returnToRadio=!save->isEnabled() && (settings["external"].toString("K4")!="K4" || settings["main"].toString("K4")!="K4" || prior["external"]!=settings["external"] || prior["main"]!=settings["main"]);
                resetDefaults();save->setEnabled(true);
                if(!idleSession)page(screen);
                if(!restored && settings["remember"].toBool())map->restoreView(v["position"].toArray());
                restored=true;
                if(returnToRadio)hide();
            }
        }
        if(idleSession && !idleAtlas->isHidden())idleAtlas->sync(state,now(),changed || last!=state["radio"].toString());
        if(isVisible()){
            updateTime();
            if(changed || last!=state["radio"].toString())render();
        }
    }
    void present(bool fromIdle=false){
        if(parentWidget())move(parentWidget()->mapToGlobal(QPoint()));
        idleSession=fromIdle;
        if(!fixture && !clock.isActive()){
            clock.start(1000);
            if(socket.state()==QLocalSocket::UnconnectedState)socket.connectToServer("/run/k4-world/world.sock");
        }
        if(fromIdle){
            page(idleAtlas);idleAtlas->start();show();raise();activateWindow();
            idleAtlas->sync(state,now(),true);send("poll");return;
        }
        page(screen);
        if(fullscreen)toggleFull();
        show();raise();activateWindow();send("open");render();
    }
    explicit WorldPanel(QWidget *parent,bool test=false,bool monitor=false):
        QWidget(parent,monitor?Qt::WindowFlags():Qt::Tool|Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint),fixture(test),external(monitor){
        setFixedSize(1024,600);setObjectName("WorldView");
        setAttribute(Qt::WA_StyledBackground);
        setStyleSheet("#WorldView{background:#07121e} QPushButton{background:#152d40;color:#edf6ff;border:1px solid #44627b;"
            "border-radius:6px;font:bold 17px 'DejaVu Sans'} QPushButton:checked{background:#145553;border-color:#64d8cb}"
            "QPushButton:disabled{color:#7994a7} QPushButton:pressed{background:#29698a}"
            "QPushButton#setting{background:#101f2c;text-align:left;border:none;border-bottom:1px solid #7393a9;padding-left:10px}");
        screen=new QWidget(this);setup=new QWidget(this);keyboard=new QWidget(this);inboxPage=new QWidget(this);openingPage=new QWidget(this);stationPage=new QWidget(this);
        alertPage=new QWidget(this);areasPage=new QWidget(this);
        for(auto p:{screen,setup,keyboard,inboxPage,openingPage,stationPage,alertPage,areasPage})p->setGeometry(rect());
        maintenance=new Maintenance(this,[this]{page(setup);});
        idleSession=external;
        idleAtlas=new IdleAtlas(this,external);
        idleAtlas->leave=[this]{if(external){if(exitIdle)exitIdle();}else hide();};
        idleAtlas->inbox=[this]{inboxButton->click();};
        makeScreen();makeSettings();makeShowSetup();makeRules();makeInbox();makeOpening();makeHFSetup();makeHF();
        if(external){page(idleAtlas);idleAtlas->start();}else page(screen);
        controls->hide();solarControls->hide();activity->hide();chart->hide();activityMode->hide();recent->hide();
        if(test)return;
        connect(&socket,&QLocalSocket::readyRead,this,[this]{
            while(socket.canReadLine())ingest(QJsonDocument::fromJson(socket.readLine()).object());
        });
        connect(&socket,&QLocalSocket::connected,this,[this]{send(!external && !idleSession && isVisible()?"open":"poll");});
        connect(&socket,&QLocalSocket::disconnected,this,[this]{
            rev=-1;save->setEnabled(true);
            if(showPending)endShowSave("Connection lost. Check settings before retrying.");
            if(!clearPage->isHidden())finishClear("Connection lost. Check history before retrying.");
            if(!ruleSave->isEnabled()){ruleSave->setEnabled(true);put(ruleNote,"Connection lost. Check settings before retrying.");}
            if(isVisible())render();
        });
        connect(&clock,&QTimer::timeout,this,[this]{
            if(socket.state()==QLocalSocket::UnconnectedState)socket.connectToServer("/run/k4-world/world.sock");
            else if(socket.state()==QLocalSocket::ConnectedState && socket.bytesToWrite()<1024 && (isVisible() || now()%15==0))send("poll");
            if(!isVisible())return;
            sendFrame();
            if(displayPage->isVisible())refreshDisplay();
            if(playing && !screen->isHidden()){
                cursor+=qMax(60,periods[period]/60);
                if(cursor>=now()){cursor=0;playing=false;}
                render();
            }else if(now()/60!=minute){minute=now()/60;render();}
        });
        clock.start(1000);socket.connectToServer("/run/k4-world/world.sock");
    }
};
}
