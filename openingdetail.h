// WorldPanel owns a separate chart and map so the live view stays untouched.
    QWidget *openingPage,*stationPage;
    SpotMap *openingMap;
    TrendPlot *openingGraph;
    QLabel *openingTitle,*phase,*openingSummary,*openingTime,*openingHint,*listPosition,*stationTitle;
    QPushButton *openingBack,*stationBack,*openingMinus,*openingPlus;
    QPushButton *stationsButton,*propagationButton,*allButton,*fitButton,*prevReports,*nextReports;
    QVector<QPushButton*> stationRows;
    QJsonObject opening;
    QJsonArray records;
    QJsonArray displayedInbox;
    QVector<int> inboxOrder;
    int requestId=-1,reportOffset=0;
    bool solarEvent=false;
    QString when(double secs)const{
        return secs?QDateTime::fromSecsSinceEpoch(secs,Qt::UTC).toString("dd MMM  HH:mm"):"—";
    }
    QString eventStatus(QJsonObject item)const{
        return item["status"].toString(item["current"].toBool()?"Active":"Historical");
    }
    void viewAlert(int index){
        auto list=displayedInbox;
        if(index>=list.size())return;
        auto item=list[index].toObject();
        requestId=item["id"].toInt();
        if(fixture){showOpening(item);return;}
        if(socket.state()!=QLocalSocket::ConnectedState){
            put(inboxNote,"WorldView is reconnecting. Tap the opening again.");return;
        }
        QJsonObject req{{"op","detail"},{"id",requestId}};
        socket.write(QJsonDocument(req).toJson(QJsonDocument::Compact)+"\n");
    }
    void makeOpening(){
        openingBack=button(openingPage,{32,40,132,50},"‹ Alerts",[this]{requestId=-1;page(inboxPage);refreshInbox();});
        openingTitle=label(openingPage,{179,36,628,56},"",23);
        phase=label(openingPage,{810,39,182,51},"",18);
        phase->setAlignment(Qt::AlignCenter);
        openingMap=new SpotMap(openingPage,302);
        openingMap->move(32,98);openingMap->night=openingMap->atlas=true;
        openingMap->setObjectName("openingMap");
        openingGraph=new TrendPlot(openingPage);openingGraph->setGeometry(32,98,960,302);
        openingSummary=label(openingPage,{33,404,959,31},"",19,"#7be8d0");
        openingTime=label(openingPage,{33,436,959,30},"",17);
        openingHint=label(openingPage,{33,468,959,29},"",16,"#ffc968");
        stationsButton=button(openingPage,{32,510,177,55},"Stations",[this]{
            if(!records.isEmpty()){reportOffset=0;fillStations();page(stationPage);}
        });
        propagationButton=button(openingPage,{219,510,202,55},"Propagation",[this]{drawOpening();},true);
        allButton=button(openingPage,{431,510,159,55},"Show all",[this]{
            openingMap->showContext=allButton->isChecked();
            allButton->setText(openingMap->showContext?"Focus":"Show all");
            openingMap->fitEvent(openingMap->showContext);drawOpening();
        },true);
        openingMinus=button(openingPage,{691,510,76,55},"−",[this]{openingMap->zoom(1/1.5);});
        fitButton=button(openingPage,{777,510,129,55},"Fit paths",[this]{
            openingMap->dismiss();
            if(solarEvent || openingMap->planPath)openingMap->zoom(0);else openingMap->fitEvent(openingMap->showContext);
        });
        openingPlus=button(openingPage,{916,510,76,55},"+",[this]{openingMap->zoom(1.5);});
        stationBack=button(stationPage,{32,40,160,50},"‹ Opening",[this]{page(openingPage);});
        stationTitle=label(stationPage,{211,39,760,52},"Supporting reports    ·    Tap a report to locate the station",18);
        setStationRows(7);
        listPosition=label(stationPage,{32,511,592,55},"",17,"#91dbd8");
        prevReports=button(stationPage,{643,511,168,55},"Previous",[this]{reportOffset=qMax(0,reportOffset-stationRows.size());fillStations();});
        nextReports=button(stationPage,{821,511,171,55},"Next",[this]{reportOffset+=stationRows.size();fillStations();});
    }
    void setStationRows(int count){
        while(stationRows.size()>count)delete stationRows.takeLast();
        for(int i=stationRows.size();i<count;i++){
            auto b=button(stationPage,{32,102+i*56,960,52},"",[this,i]{
                auto row=records.at(reportOffset+i).toObject();
                page(openingPage);openingMap->fitEvent();openingMap->openRecord(row);
            });
            QString style="QPushButton{background:#102537;color:#ecf5fa;border:none;border-left:3px solid #6fd4bc;text-align:left;padding-left:14px;";
            if(!external)style+="font:bold 16px 'DejaVu Sans'";
            b->setStyleSheet(style+"}");
            b->setObjectName("evidence"+QString::number(i));stationRows.append(b);
        }
        reportOffset=reportOffset/count*count;
    }
    void fillStations(){
        for(int i=0;i<stationRows.size();i++){
            auto button=stationRows[i];int n=reportOffset+i;
            button->setVisible(n<records.size());
            if(n>=records.size())continue;
            auto r=records[n].toObject();
            auto text=QString("%1 UTC    %2  →  %3     %4 MHz     %5 dB     %6")
                .arg(when(r["epoch"].toDouble()),r["tx_sign"].toString(),r["rx_sign"].toString(),
                     QString::number(r["freq"].toVariant().toLongLong()/1e6,'f',6)).arg(r["snr"].toInt())
                .arg(r["tx_loc"].toString()+" → "+r["rx_loc"].toString());
            button->setText(button->fontMetrics().elidedText(text,Qt::ElideRight,button->width()-44));
        }
        int end=reportOffset+stationRows.size();
        prevReports->setEnabled(reportOffset>0);nextReports->setEnabled(end<records.size());
        put(listPosition,QString("%1 – %2 of %3   ·   Transmitter → Receiver").arg(reportOffset+1).arg(qMin(records.size(),end)).arg(records.size()));
    }
    void showOpening(QJsonObject item){
        if(item["id"].toInt()!=requestId || inboxPage->isHidden())return;
        if(item["missing"].toBool()){put(inboxNote,"Opening unavailable. Refresh the alert list.");return;}
        opening=item;requestId=-1;
        if(item["unread"].toBool())acknowledge({item["id"]});
        auto band=item["band"].toString(),regionName=item["region"].toString(item["direction"].toString());
        solarEvent=band.isEmpty();
        put(openingTitle,solarEvent?"Solar activity   ·   Elevated X-rays":band+" m    ·    "+(regionName.isEmpty()?item["source"].toString():regionName));
        auto status=eventStatus(item);
        auto color=status=="Active"?"#77e6be":status=="Fading"?"#ffce70":status=="Predicted"?"#81caff":"#b7c7da";
        phase->setStyleSheet(QString("background:#12283b;border-radius:5px;color:%1;font:bold %2px 'DejaVu Sans'").arg(color).arg(external?qRound(16*monitorMapScale(size())):17));
        put(phase,status.toUpper());
        put(openingTime,(item["recovered"].toBool()?QString("First retained   "):QString("First detected   "))+when(item["first"].toDouble())+" UTC      ·      Last observed   "+when(item["last"].toDouble())+" UTC");
        auto m=openingMap;
        m->dismiss();m->zoom(0);m->miles=map->miles;m->borders=map->borders;m->labels=map->labels;
        m->planPath=false;
        m->timeCursor=item["last"].toDouble();m->showContext=false;
        records=item["reports"].toArray();
        QString call=item["call"].toString();if(call.isEmpty())call="@";
        QString grid=item["grid"].toString(state["grid"].toString());
        m->reports.load(call,grid,records);
        m->context.load(call,grid,item["context"].toArray());
        m->regional=item["model"].toObject();
        bool prediction=item["source"].toString()=="Predicted F2";
        m->focusEvent=!m->reports.paths.isEmpty();m->solarOnly=!m->focusEvent;
        if(!solarEvent)m->fitEvent();
        stationsButton->setEnabled(!records.isEmpty());
        allButton->setChecked(false);allButton->setText("Show all");allButton->setEnabled(!m->context.paths.isEmpty());
        propagationButton->setText(solarEvent?"Absorption":"Propagation");
        propagationButton->setEnabled(solarEvent?item["drap"].toObject().contains("cells"):m->regional.contains("sectors") && band!="6");
        propagationButton->setChecked(prediction && propagationButton->isEnabled());
        fitButton->setText(solarEvent || prediction?"Reset":"Fit paths");
        if(m->focusEvent){
            double lo=50000,hi=0;QSet<QString> calls;
            for(auto &r:m->reports.paths){
                calls.insert(r.call);double d=6371*angle(r.nearPoint,r.remote);lo=qMin(lo,d);hi=qMax(hi,d);
            }
            auto range=distance(lo);if(qRound(lo)!=qRound(hi))range+=" – "+distance(hi);
            put(openingSummary,QString("%1    ·    %2 %3    ·    %4 %5    ·    %6").arg(item["source"].toString()).arg(calls.size())
                .arg(calls.size()==1?"station":"stations").arg(records.size()).arg(records.size()==1?"report":"reports").arg(range));
        }else if(prediction && !m->regional.isEmpty()){
            auto limits=f2Limits(m->regional["sectors"].toArray());
            int count=0,known=limits.size();
            for(auto best:limits)if(best>=(dial(band)+1500)/1e6)++count;
            put(openingSummary,QString("F2 prediction   ·   %1 of %2 modeled bearings support a return within %3").arg(count).arg(known).arg(distance(3000)));
        }else if(solarEvent && item.contains("xray")){
            openingGraph->series.clear();
            double peak=0;
            for(auto v:item["xray"].toObject()["points"].toArray()){
                auto a=v.toArray();double flux=a[1].toDouble();
                if(flux>0){openingGraph->series.append({a[0].toDouble(),std::log10(flux)});peak=qMax(peak,flux);}
            }
            openingGraph->heading="Saved GOES X-ray flux   ·   log10 W/m²";openingGraph->update();
            put(openingSummary,QString("X-ray threshold crossed    ·    Peak in saved window %1 W/m²").arg(peak,0,'g',3));
        }else put(openingSummary,"Earlier alert   ·   No supporting snapshot was saved by the previous version.");
        if(item.contains("reference")){
            auto loc=item["reference"].toString();
            m->planPath=location(loc,m->planEnd);m->planLong=item["arc"].toInt()==1;
            m->zoom(0);
            put(openingSummary,QString("%1    ·    %2% reliability to %3    ·    %4 UTC").arg(item["source"].toString()).arg(qRound(item["rel"].toDouble())).arg(loc,when(item["forecast"].toDouble())));
            put(openingTime,QString("Gold reference path    ·    %1    ·    %2 supporting WSPR reports").arg(m->planLong?"Long path":"Short path").arg(records.size()));
            fitButton->setText("Reset");
        }
        page(openingPage);drawOpening();
    }
    void drawOpening(){
        auto m=openingMap;m->dismiss();m->overlay=QImage();
        bool layer=propagationButton->isChecked(),graph=solarEvent && !layer && opening.contains("xray");
        openingGraph->setVisible(graph);
        for(auto b:openingPage->findChildren<QPushButton*>(QString(),Qt::FindDirectChildrenOnly))
            if(b==fitButton || b->text()=="+" || b->text()=="−")b->setEnabled(!graph);
        if(layer && solarEvent){
            auto data=opening["drap"].toObject();m->weatherGrid(data["cells"].toArray(),false);
            put(openingHint,"Saved NOAA D-RAP   ·   "+when(data["epoch"].toDouble())+" UTC   ·   Red marks higher affected frequencies");
        }else if(layer){
            m->coverage((dial(opening["band"].toString())+1500)/1e6);
            put(openingHint,"Saved F2 model   ·   "+when(m->regional["epoch"].toDouble())+" UTC   ·   Teal predicted    Amber marginal");
        }else if(m->planPath)put(openingHint,"The prediction samples one grid in this region. Reports may be elsewhere in the region.");
        else if(m->focusEvent){
            put(openingHint,m->showContext?"All sampled paths at detection   ·   Gray paths provide context     Teal RX     Gold TX":
                "Shading follows reported grids    ·    Teal RX     Gold TX    ·    Tap a station for signal details");
        }else put(openingHint,graph?"NOAA GOES    ·    X-ray flux at detection":"");
        m->update();
    }
