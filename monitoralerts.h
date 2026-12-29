// Included in WorldPanel. HDMI uses the atlas text scale and native widget
// coordinates. Extra height goes to list rows and the opening map.
    void layoutMonitorAlerts(){
        double factor=monitorMapScale(size());
        auto px=[factor](int n){return qRound(n*factor);};
        const int edge=px(20),gap=px(10),bar=px(42),span=width()-2*edge;
        const int top=edge+bar+gap,bottom=height()-edge-bar;
        const int start=top+bar+gap,end=bottom-gap;
        setInboxRows(qMax(1,(end-start)/px(48)));
        setStationRows(qMax(1,(end-top)/px(48)));
        for(auto page:{inboxPage,stationPage,openingPage,clearPage}){
            page->setGeometry(rect());
            page->setStyleSheet(QString("QPushButton{font:bold %1px 'DejaVu Sans'}").arg(px(16)));
        }
        auto place=[&](QLabel *l,QRect box,int font){
            l->setGeometry(box);
            auto style=l->styleSheet();
            style.replace(QRegularExpression("font:bold [0-9]+px"),QString("font:bold %1px").arg(px(font)));
            l->setStyleSheet(style);
        };
        auto rows=[&](const QVector<QPushButton*> &buttons,int y){
            for(int i=0;i<buttons.size();i++){
                int a=y+(end-y)*i/buttons.size(),b=y+(end-y)*(i+1)/buttons.size();
                buttons[i]->setGeometry(edge,a,span,b-a-px(4));
            }
        };
        auto footer=[&](QLabel *note,QPushButton *prev,QPushButton *next){
            int w=px(138),x=width()-edge-w;
            next->setGeometry(x,bottom,w,bar);
            prev->setGeometry(x-w-gap,bottom,w,bar);
            place(note,{edge,bottom,span-2*(w+gap),bar},16);
        };
        inboxBack->setGeometry(edge,edge,px(112),bar);
        place(inboxHead,{edge+px(132),edge,span-px(352),bar},20);
        for(auto b:{clearHistory,ackAll})b->setGeometry(width()-edge-px(200),edge,px(200),bar);
        for(int i=0;i<3;i++){
            int x=(span+gap)*i/3;
            inboxTabs[i]->setGeometry(edge+x,top,(span+gap)*(i+1)/3-x-gap,bar);
        }
        place(emptyInbox,{edge,(start+end-bar)/2,span,bar},19);
        rows(inboxRows,start);
        footer(inboxNote,newer,older);
        refreshInbox();

        stationBack->setGeometry(edge,edge,px(150),bar);
        place(stationTitle,{edge+px(170),edge,span-px(170),bar},18);
        rows(stationRows,top);
        footer(listPosition,prevReports,nextReports);
        if(!records.isEmpty())fillStations();

        openingBack->setGeometry(edge,edge,px(132),bar);
        place(openingTitle,{edge+px(152),edge,span-px(352),bar},20);
        place(phase,{width()-edge-px(184),edge,px(184),bar},16);
        int line=px(30),info=end-3*line;
        openingMap->hdmiScale=factor;
        openingMap->move(edge,top);
        openingMap->resizeChart(info-gap-top,span);
        openingGraph->setGeometry(openingMap->geometry());
        place(openingSummary,{edge,info,span,line},18);
        place(openingTime,{edge,info+line,span,line},16);
        place(openingHint,{edge,info+2*line,span,line},16);
        stationsButton->setGeometry(edge,bottom,px(150),bar);
        propagationButton->setGeometry(edge+px(160),bottom,px(180),bar);
        allButton->setGeometry(edge+px(350),bottom,px(140),bar);
        openingMinus->setGeometry(width()-edge-px(270),bottom,px(60),bar);
        fitButton->setGeometry(width()-edge-px(200),bottom,px(130),bar);
        openingPlus->setGeometry(width()-edge-px(60),bottom,px(60),bar);

        // Keep the destructive action and its explanation together.
        int w=qMin(span,px(960)),x=(width()-w)/2,y=(height()-px(320))/2;
        place(clearTitle,{x,y,w,bar},20);
        place(clearSummary,{x,y+px(66),w,bar},19);
        place(clearWarning,{x,y+px(110),w,bar},17);
        place(clearDetails,{x,y+px(166),w,bar},16);
        place(clearKeep,{x,y+px(204),w,bar},16);
        cancelClear->setGeometry(x,y+px(278),px(150),bar);
        confirmClear->setGeometry(x+w-px(270),y+px(278),px(270),bar);
    }
