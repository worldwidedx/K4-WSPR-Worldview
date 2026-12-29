// Included in WorldPanel. Edits are local until Done (Setup) or Save (inbox).
    QWidget *alertPage,*areasPage;
    QLabel *ruleNote;
    QMap<QString,QCheckBox*> ruleChecks;
    QVector<QCheckBox*> bandChecks,areaChecks;
    QPushButton *ruleSave,*pickAreas,*pairsButton,*repeatButton;
    bool fromInbox=false;
    int pairCount=3,repeatHours=2;

    QCheckBox *ruleCheck(QWidget *parent,QRect rect,QString title){
        auto box=new QCheckBox(title,parent);
        box->setGeometry(rect);
        box->setStyleSheet("QCheckBox{font:bold 16px 'DejaVu Sans';color:#e5eff7;spacing:9px}"
            "QCheckBox::indicator{width:22px;height:22px;border:1px solid #7992a7;border-radius:3px;background:#0b1d2a}"
            "QCheckBox::indicator:checked{background:#5de1cf;border:5px solid #205a58;width:14px;height:14px}");
        return box;
    }
    QJsonArray chosen(const QVector<QCheckBox*> &boxes)const{
        QJsonArray out;
        for(auto b:boxes)if(b->isChecked())out.append(b->property("choice").toString());
        return out;
    }
    void ruleLabels(){
        int n=chosen(areaChecks).size();
        pickAreas->setText(n==areaChecks.size()?"All regions    ›":QString("%1 of %2 regions    ›").arg(n).arg(areaChecks.size()));
        pairsButton->setText(QString("%1 station pairs    ›").arg(pairCount));
        repeatButton->setText(repeatHours?QString("%1 h of silence    ›").arg(repeatHours):"No extra delay    ›");
        QString note=fromInbox?"Applies to new alerts. Saved history stays available.":"Tap Done, then Save in WorldView Setup.";
        if(!ruleChecks["alerts"]->isChecked())note="Alerts are off. Your choices will be saved.";
        else if(ruleChecks["alertRegional"]->isChecked() && !draft["regional"].toBool())
            note="Regional alerts need Regional WSPR enabled in WorldView Setup.";
        else if((ruleChecks["alertF2"]->isChecked() || ruleChecks["alertXray"]->isChecked()) && !draft["solar"].toBool())
            note="F2 and X-ray alerts need Solar data enabled in WorldView Setup.";
        put(ruleNote,note);
    }
    void editRules(bool direct){
        fromInbox=direct;
        if(direct)draft=settings;
        for(auto it=ruleChecks.begin();it!=ruleChecks.end();++it)it.value()->setChecked(draft[it.key()].toBool());
        for(auto b:bandChecks)b->setChecked(draft["alertBands"].toArray().contains(b->property("choice").toString()));
        qDeleteAll(areaChecks);areaChecks.clear();
        for(auto v:state["alertAreas"].toArray()){
            int i=areaChecks.size();
            auto b=ruleCheck(areasPage,{32+242*(i%4),115+50*(i/4),236,48},v.toString().replace("&","&&"));
            b->setProperty("choice",v.toString());
            b->setChecked(draft["alertRegions"].toArray().contains(v));
            areaChecks.append(b);
        }
        pairCount=draft["alertPairs"].toInt(3);repeatHours=draft["alertRepeat"].toInt(2);
        auto hp=draft["hf"].toObject();
        for(auto it=hfChecks.begin();it!=hfChecks.end();++it)it.value()->setChecked(hp["types"].toArray().contains(it.key()));
        relLimit=hp["threshold"].toInt(75);leadHours=hp["lead"].toInt(1);hfRuleLabels();
        ruleSave->setText(direct?"Save":"Done");
        ruleSave->setEnabled(true);
        ruleLabels();page(alertPage);
    }
    void commitRules(){
        auto selectedBands=chosen(bandChecks),areas=chosen(areaChecks);
        bool wspr=ruleChecks["alertRx"]->isChecked() || ruleChecks["alertTx"]->isChecked() || ruleChecks["alertRegional"]->isChecked();
        QJsonArray chosenHF;
        for(auto it=hfChecks.begin();it!=hfChecks.end();++it)if(it.value()->isChecked())chosenHF.append(it.key());
        bool hf=!chosenHF.isEmpty();
        bool f2=ruleChecks["alertF2"]->isChecked();
        if(ruleChecks["alerts"]->isChecked()){
            if(hf && (areas.isEmpty() || selectedBands.isEmpty() || (selectedBands.size()==1 && selectedBands.contains("6")))){
                put(ruleNote,"Select at least one HF band and a region for P.533 alerts.");return;
            }
            if(!wspr && !hf && !f2 && !ruleChecks["alertXray"]->isChecked()){put(ruleNote,"Choose an alert type or turn alerts off.");return;}
            if(wspr && areas.isEmpty()){put(ruleNote,"Choose at least one WSPR region.");return;}
            if((wspr || f2) && selectedBands.isEmpty()){put(ruleNote,"Choose at least one band.");return;}
            if(f2 && selectedBands.size()==1 && selectedBands.contains("6")){put(ruleNote,"F2 predictions need at least one HF band.");return;}
        }
        for(auto it=ruleChecks.begin();it!=ruleChecks.end();++it)draft[it.key()]=it.value()->isChecked();
        auto hp=draft["hf"].toObject();
        if(!hp.isEmpty()){hp["types"]=chosenHF;hp["threshold"]=relLimit;hp["lead"]=leadHours;draft["hf"]=hp;}
        draft["alertBands"]=selectedBands;draft["alertRegions"]=areas;
        draft["alertPairs"]=pairCount;draft["alertRepeat"]=repeatHours;
        if(!fromInbox){showSettings();return;}
        if(fixture){settings=draft;page(inboxPage);refreshInbox();return;}
        if(socket.state()!=QLocalSocket::ConnectedState){put(ruleNote,"Service offline. Try Save again.");return;}
        ruleSave->setEnabled(false);send("settings");
    }
    void makeRules(){
        label(alertPage,{32,38,268,52},"Alert Setup",23);
        auto add=[this](QString key,QString title,QRect r){
            auto b=ruleChecks[key]=ruleCheck(alertPage,r,title);
            b->setObjectName(key);
            connect(b,&QCheckBox::clicked,this,[this]{ruleLabels();});
        };
        add("alerts","Enable alerts",{270,39,199,50});
        button(alertPage,{471,39,222,50},"P.533 alerts   ›",[this]{page(hfRules);});
        button(alertPage,{707,39,133,50},"Cancel",[this]{if(fromInbox)page(inboxPage);else showSettings();});
        ruleSave=button(alertPage,{850,39,142,50},"Done",[this]{commitRules();});
        label(alertPage,{32,104,450,30},"WSPR REPORTS",15,"#ffce5e");
        label(alertPage,{526,104,450,30},"PROPAGATION AND SOLAR",15,"#ffce5e");
        add("alertRx","Stations I hear (RX)",{32,136,460,50});
        add("alertTx","Stations hearing me (TX)",{32,190,460,50});
        add("alertRegional","Regional WSPR openings",{32,244,460,50});
        add("alertF2","Predicted F2 openings",{526,136,460,50});
        add("alertXray","Solar X-rays (M1 or higher)",{526,190,460,50});
        pickAreas=button(alertPage,{526,244,466,49},"",[this]{page(areasPage);});
        pickAreas->setObjectName("pickAreas");
        label(alertPage,{32,306,960,30},"BANDS   ·   WSPR, F2 and P.533",15,"#ffce5e");
        for(int i=0;i<bands.size();++i){
            auto b=ruleCheck(alertPage,{32+i*96,338,94,52},bands[i]+" m");
            b->setProperty("choice",bands[i]);bandChecks.append(b);
        }
        label(alertPage,{32,400,460,32},"Minimum station pairs",16,"#b0c8da");
        label(alertPage,{526,400,465,32},"Repeat a regional alert after",16,"#b0c8da");
        pairsButton=button(alertPage,{32,438,460,51},"",[this]{
            QList<int> values={2,3,5,10};pairCount=values[(values.indexOf(pairCount)+1)%values.size()];ruleLabels();
        });
        repeatButton=button(alertPage,{526,438,466,51},"",[this]{
            QList<int> values={0,1,2,4,8,24};repeatHours=values[(values.indexOf(repeatHours)+1)%values.size()];ruleLabels();
        });
        pairsButton->setObjectName("setting");repeatButton->setObjectName("setting");
        ruleNote=label(alertPage,{32,510,960,48},"",16,"#ffcf75");
        label(areasPage,{32,38,395,52},"Alert regions",23);
        button(areasPage,{456,39,165,50},"Select all",[this]{for(auto b:areaChecks)b->setChecked(true);});
        button(areasPage,{632,39,166,50},"Clear all",[this]{for(auto b:areaChecks)b->setChecked(false);});
        button(areasPage,{810,39,182,50},"Done",[this]{ruleLabels();page(alertPage);});
    }
