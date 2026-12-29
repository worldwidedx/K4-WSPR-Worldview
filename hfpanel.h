// Included in WorldPanel. Point analysis leaves the originating map intact.
    HFFrame front;
    QString manualPrediction;
    HFChart *matrix;
    QWidget *hfMenu,*hfDetail,*hfBar;
    SpotMap *pathMap;
    QPushButton *planMenu,*hfPlay,*pathToggle,*pathBand,*pathBack,*pathPrev,*pathNext;
    QString pathTitle;
    QLabel *fullInfo,*planNote,*destTitle,*summaryHF,*pathInfo,*pathNumbers,*pathFreq,*bestHF,*windowHF,*evidenceHF,*pathTime;
    QJsonObject pointData;
    bool cameFromIdle=false;
    int detailID=0;
    QString sourceBand()const{return cameFromIdle?idleAtlas->frame.band:actual;}
    void hfSend(QJsonObject req){
        if(!fixture && !req.isEmpty() && socket.state()==QLocalSocket::ConnectedState && socket.bytesToWrite()<4096)
            socket.write(QJsonDocument(req).toJson(QJsonDocument::Compact)+"\n");
    }
    QJsonObject pointRequest(){
        return {{"op","hf"},{"token","D"+QString::number(detailID)},{"view","Reliability"},
                {"hour",matrix->selected},{"band",hfBands()[matrix->band]},{"lat",pathMap->planEnd.y()},
                {"lon",pathMap->planEnd.x()},{"arc",pathMap->planLong?"Long":"Short"}};
    }
    void showPoint(QJsonObject data){
        pointData=data;
        auto home=pathMap->reports.home,dest=pathMap->planEnd;
        double km=6371*angle(home,dest);
        int az=heading(home,dest);
        put(pathInfo,QString("Short   %1°  %2      Long   %3°  %4").arg(az).arg(distance(km)).arg((az+180)%360).arg(distance(40030-km)));
        pathToggle->setText(pathMap->planLong?"Long path  ›":"Short path  ›");
        pathBand->setText(hfBands()[matrix->band]+" m  ›");
        pathMap->update();
        auto hours=data["hours"].toArray();
        matrix->setData(data);
        for(auto l:{pathNumbers,pathFreq,bestHF,windowHF,evidenceHF,pathTime})put(l,"");
        if(hours.size()!=24){
            put(summaryHF,data["error"].toString(data["waiting"].toString("Calculating path…")));return;
        }
        auto rows=hours.at(matrix->selected).toArray();
        auto band=hfBands()[matrix->band];
        auto row=rows.at(matrix->band).toArray();
        auto fmt=[](QJsonValue n){return n.toDouble()>0?QString::number(n.toDouble(),'f',1):QString("—");};
        put(summaryHF,QString("%1 W   %2   ·   %3 m   ·   %4").arg(data["watts"].toDouble()).arg(data["mode"].toString(),band,
            row.isEmpty()?QString("Unavailable"):QString("%1% reliability").arg(qRound(row.at(0).toDouble()))));
        auto offset=data["offsets"].toArray().at(matrix->selected);
        data["localOffset"]=offset;
        auto utcTime=QDateTime::fromSecsSinceEpoch(qint64(data["epoch"].toDouble()),Qt::UTC);
        auto stationTime=utcTime.addSecs(offset.toInt());
        put(pathTime,utcTime.toString("dd MMM HH:mm 'UTC'")+(offset.isDouble()?
            stationTime.toString(utcTime.date()==stationTime.date()?"    HH:mm 'local'":"    dd MMM HH:mm 'local'"):""));
        if(!row.isEmpty()){
            put(pathNumbers,QString("SNR %1 dB    ·    %2 dBm    ·    Margin %3 dB").arg(row.at(1).toDouble()).arg(row.at(2).toDouble()).arg(row.at(5).toDouble()));
            put(pathFreq,QString("MHz    Basic MUF %1    Op. MUF %2    LUF %3").arg(fmt(row.at(3)),fmt(row.at(4)),fmt(data["luf"])));
        }
        QList<int> order;
        for(int i:matrix->indices)if(!rows.at(i).toArray().isEmpty())order<<i;
        std::stable_sort(order.begin(),order.end(),[&](int a,int b){
            auto x=rows.at(a).toArray(),y=rows.at(b).toArray();
            return x[0]==y[0]?x[5].toDouble()>y[5].toDouble():x[0].toDouble()>y[0].toDouble();
        });
        QStringList top;
        for(auto i:order.mid(0,3))top<<hfBands()[i]+"m "+QString::number(qRound(rows.at(i).toArray().at(0).toDouble()))+"%";
        put(bestHF,"Top bands     "+top.join("     "));
        int peak=0,at=0;
        auto score=[&](int i){return qRound(hours.at(i).toArray().at(matrix->band).toArray().at(0).toDouble());};
        for(int i=0;i<24;i++)if(score(i)>peak){peak=score(i);at=i;}
        int end=at+1;while(end<24 && score(end)>=qMax(1,peak-5))++end;
        put(windowHF,peak?QString("Peak   %1 m    %2–%3 %4    ·    %5%").arg(band,matrix->hour(at).toString("HH:mm"),
            matrix->hour(end).toString("HH:mm"),matrix->local()?"local":"UTC").arg(peak):
            "No usable hour predicted on this band");
        int count=0;
        for(auto r:matchingSpots(state,band,true)){
            auto ob=r.toObject();QPointF pos;
            bool tx=ob["public"].toBool()?ob["nearTx"].toBool():ob["tx_sign"]==state["call"];
            if(location(ob[tx?"rx_loc":"tx_loc"].toString(),pos) && 6371*angle(pos,dest)<=300)count++;
        }
        put(evidenceHF,QString("WSPR now    %1 reports within %2   ·   30 min").arg(count).arg(distance(300)));
    }
    void recalcPoint(){
        ++detailID;showPoint({});hfSend(pointRequest());
    }
    void inspectHF(QPointF pos,QString name){
        cameFromIdle=!idleAtlas->isHidden();
        auto frame=cameFromIdle?idleAtlas->frame:front;
        auto cfg=settings.value(external?"externalShow":"mainShow").toObject();
        matrix->useBands(cameFromIdle?comparisonBands(cfg):hfBands(),sourceBand());
        matrix->selected=frame.view=="Forecast"?frame.hour:0;
        pathMap->reports.load("@",state["grid"].toString(),{});
        pathMap->planPath=true;pathMap->planEnd=pos;
        pathMap->planLong=settings["hf"].toObject()["arc"]=="Long";
        pathMap->timeCursor=now()+matrix->selected*3600;
        pathMap->zoom(0);pathMap->dismiss();
        pathTitle=state["grid"].toString()+"   →   "+name+"   ·   P.533";
        put(destTitle,pathTitle);
        page(hfDetail);recalcPoint();
    }
    void sendFrame(){
        if(!hfDetail->isHidden()){
            if(pointData["hours"].toArray().isEmpty() || pointData["epoch"].toDouble()<now()/3600*3600+matrix->selected*3600)hfSend(pointRequest());
            return;
        }
        bool idle=!idleAtlas->isHidden();
        if(!idle && (screen->isHidden() || mode!="Conditions"))return;
        auto &frame=idle?idleAtlas->frame:front;
        if(frame.view.isEmpty())return;
        if(!idle && frame.playing && frame.view=="Forecast" && frame.data.contains("step") && now()>=frame.due){
            frame.due=now()+4;frame.select(frame.view,frame.band,(frame.hour+1)%24);render();
        }
        hfSend(frame.request(idle?"I":"M"));
    }
    void ingestHF(QJsonObject v){
        auto token=v["token"].toString();
        if(token=="D"+QString::number(detailID) && !hfDetail->isHidden()){showPoint(v);return;}
        if(!idleAtlas->isHidden() && idleAtlas->frame.receive(v,"I"))idleAtlas->refreshHF();
        if(!screen->isHidden() && front.receive(v,"M"))render();
    }
    void layoutMonitorPath(){
        // Lay out the actual widgets at the HDMI pixel dimensions. The front
        // panel keeps the geometry created in makeHF().
        hfDetail->setGeometry(rect());
        double scale=qBound(.88,qMin(width()/1920.,height()/1080.),1.75);
        auto px=[scale](int n){return qRound(n*scale);};
        int edge=px(22),gap=px(16),top=px(18),bar=px(50),span=width()-2*edge;
        int y=top+bar+gap,available=height()-y-top-gap;
        int mapHeight=qRound(available*.56);
        int mapWidth=qMin(span-qMax(px(648),465)-gap,qRound(mapHeight*2.));
        auto style=[](QLabel *l,int n){
            QString sheet=l->styleSheet();
            sheet.replace(QRegularExpression("[0-9]+px"),QString::number(n)+"px");
            l->setStyleSheet(sheet);
        };
        auto place=[&](QPushButton *b,int x,int w){
            b->setGeometry(x,top,w,bar);
            b->setStyleSheet(QString("font:bold %1px 'DejaVu Sans'").arg(px(18)));
        };
        int x=width()-edge;
        auto right=[&](QPushButton *b,int w){x-=px(w);place(b,x,px(w));x-=px(10);};
        right(pathNext,96);right(pathPrev,96);right(pathBand,116);right(pathToggle,176);
        place(pathBack,edge,px(122));
        int left=pathBack->geometry().right()+gap;
        destTitle->setGeometry(left,top,x-left,bar);
        style(destTitle,px(23));put(destTitle,pathTitle);
        pathMap->hdmiScale=scale;
        pathMap->resizeChart(mapHeight,mapWidth);pathMap->move(edge,y);
        int i=0;
        for(auto label:{summaryHF,pathTime,pathInfo,pathNumbers,pathFreq,bestHF,windowHF,evidenceHF}){
            int line=i*mapHeight/8;
            label->setGeometry(edge+mapWidth+gap,y+line,span-mapWidth-gap,(i+1)*mapHeight/8-line);
            style(label,px(i==0?23:21));++i;
        }
        matrix->setGeometry(edge,y+mapHeight+gap,span,available-mapHeight);
        if(!hfDetail->isHidden())showPoint(pointData);
    }
    void makeHF(){
        hfMenu=new QWidget(this);hfMenu->setGeometry(rect());
        hfDetail=new QWidget(this);hfDetail->setGeometry(rect());
        hfBar=new QWidget(screen);hfBar->setGeometry(32,403,960,48);
        hfBar->hide();
        label(hfMenu,{32,38,766,52},"CONDITIONS    /    Choose a map",22);
        button(hfMenu,{846,39,146,50},"Back",[this]{page(screen);render();});
        auto names=QStringList{"Live"}+hfMaps();
        QStringList desc={"Current ionosphere and estimated F2 returns","Monthly probability of meeting the mode’s SNR target",
            "Margin, SNR or received power, as selected in Setup","Highest reliability with sufficient signal margin",
            "Step or play through the next 24 hourly predictions","Reliability with the last 30 minutes of WSPR reports"};
        for(int i=0;i<names.size();i++){
            auto v=names[i];
            auto b=button(hfMenu,{32,106+i*68,294,54},hfName(v),[this,v]{
                front.playing=false;
                if(v!="Live" && manualPrediction.isEmpty()){
                    auto initial=predictionBand(settings.value("mainShow").toObject());
                    manualPrediction=hfBands().contains(initial)?initial:hfBands().contains(actual)?actual:"20";
                }
                front.select(v,v=="Live"?selected:manualPrediction,0);
                page(screen);render();sendFrame();
            });
            b->setObjectName("plan_"+v);
            label(hfMenu,{343,106+i*68,649,54},desc[i],16);
        }
        label(hfMenu,{32,520,960,50},"Tap a location or callsign, then Predict for a 24-hour path comparison.",17,"#74e6cb");
        fullInfo=label(screen,{157,48,699,45},"",16,"#eafffa");
        fullInfo->setStyleSheet("background:rgba(5,17,30,196);color:#dceffe;font:bold 16px 'DejaVu Sans';border-radius:5px");
        fullInfo->setAlignment(Qt::AlignCenter);fullInfo->hide();
        planMenu=button(screen,{761,404,231,46},"Prediction maps  ›",[this]{page(hfMenu);});
        planMenu->setObjectName("planMenu");
        button(hfBar,{0,1,181,46},"Choose map  ›",[this]{page(hfMenu);});
        planNote=label(hfBar,{192,0,762,48},"",16,"#75ead0");
        button(hfBar,{568,1,92,46},"−1 h",[this]{stepHour(-1);});
        button(hfBar,{668,1,92,46},"Now",[this]{stepHour(0);});
        button(hfBar,{768,1,92,46},"+1 h",[this]{stepHour(1);});
        hfPlay=button(hfBar,{868,1,92,46},"Play",[this]{front.playing=!front.playing;front.due=now()+2;render();});
        pathBack=button(hfDetail,{32,39,112,50},"‹ Map",[this]{page(cameFromIdle?static_cast<QWidget*>(idleAtlas):screen);render();});
        destTitle=label(hfDetail,{156,39,365,50},"",18,"#ffcf75");
        pathToggle=button(hfDetail,{525,39,158,50},"Short path",[this]{pathMap->planLong=!pathMap->planLong;recalcPoint();});
        pathBand=button(hfDetail,{691,39,113,50},"20 m",[this]{
            auto &list=matrix->indices;
            matrix->band=list[(list.indexOf(matrix->band)+1)%list.size()];showPoint(pointData);
        });
        for(int d:{-1,1})(d<0?pathPrev:pathNext)=button(hfDetail,{d<0?812:906,39,86,50},d<0?"−1 h":"+1 h",[this,d]{
            matrix->selected=(matrix->selected+d+24)%24;pathMap->timeCursor=now()+matrix->selected*3600;recalcPoint();});
        pathMap=new SpotMap(hfDetail,243);pathMap->resizeChart(243,427);pathMap->move(32,100);
        pathMap->night=pathMap->atlas=pathMap->solarOnly=pathMap->borders=true;
        pathMap->labels=false;pathMap->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto line=[this](int i,QString color="#dceafb"){return label(hfDetail,{478,100+30*i,514,30},"",16,color);};
        summaryHF=line(0,"#77efd6");pathTime=line(1);pathInfo=line(2);pathNumbers=line(3);pathFreq=line(4);
        bestHF=line(5,"#77efd6");windowHF=line(6,"#ffce63");evidenceHF=line(7);
        matrix=new HFChart(hfDetail);matrix->setGeometry(32,351,960,219);
        connect(matrix->zone,&QPushButton::clicked,this,[this]{showPoint(pointData);});
        auto inspect=[this](QPointF p,QString name){inspectHF(p,name);};
        map->onAnalyze(inspect);idleAtlas->chart()->onAnalyze(inspect);attachLegend(map);
    }
    void stepHour(int d){
        front.playing=false;front.select(front.view,front.band,d?(front.hour+24+d)%24:0);
        render();sendFrame();
    }
    void paintPlan(){
        front.select(front.view,actual,front.hour);
        bool forecast=front.view=="Forecast";
        hfBar->setVisible(!fullscreen);
        for(auto b:hfBar->findChildren<QPushButton*>())if(b->x()>0)b->setVisible(forecast);
        planNote->resize(forecast?370:760,48);hfPlay->setText(front.playing?"Pause":"Play");
        map->reports.load(state["call"].toString("@"),state["grid"].toString(),
            front.view=="Compare"?matchingSpots(state,front.band,true):QJsonArray{});
        auto note=front.paint(map,state);
        QString header=hfName(front.view)+"   ·   ";
        if(front.view!="Best")header+=front.band+" m   ·   ";
        put(planNote,forecast?note:header+note);
        if(fullscreen){put(fullInfo,header+note);fullInfo->raise();}
        map->update();
    }
