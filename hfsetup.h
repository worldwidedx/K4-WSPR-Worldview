// Included in WorldPanel. All edits remain in the regular Setup draft.
    QWidget *hfSetup,*hfChoices,*hfRules;
    QJsonObject hfDraft;
    QMap<QString,QPushButton*> hfFields;
    QMap<QString,QCheckBox*> hfChecks;
    QPushButton *reliabilityRule,*leadRule;
    int relLimit=75,leadHours=1;
    QLabel *hfSetupNote;
    QString hfValue(QString key,QJsonValue val){
        if(key=="watts")return val.toInt()?QString::number(val.toInt())+" W":"Follow K4";
        if(key=="height")return QString::number(val.toInt(35))+" ft   /   "+QString::number(val.toInt(35)*.3048,'f',1)+" m";
        if(key=="sun")return val.toInt()?"R12   "+QString::number(val.toInt()):"Automatic";
        if(key=="weather")return val.toBool()?"On":"Off";
        if(key=="metric" && val=="Margin")return "Signal margin";
        return val.toString();
    }
    void refreshHFSetup(){
        for(auto i=hfFields.begin();i!=hfFields.end();++i)i.value()->setText(hfValue(i.key(),hfDraft[i.key()])+"   ›");
        auto ssn=feed("sunspots"),months=ssn["months"].toObject();
        auto r=months[QDateTime::currentDateTimeUtc().toString("yyyy-MM")].toInt();
        auto text=hfDraft["sun"].toInt()?QString("Manual R12   %1").arg(hfDraft["sun"].toInt()):
            r?QString("NOAA monthly R12   %1   ·   %2").arg(r).arg(age(ssn["epoch"].toDouble())):
            QString("Automatic R12 needs Solar data or a cached monthly forecast.");
        if(!hfDraft["watts"].toInt() && state["hfWatts"].toDouble()>0)text+=QString("   ·   K4 power   %1 W").arg(state["hfWatts"].toDouble());
        put(hfSetupNote,text);
        page(hfSetup);
    }
    void selectHFOption(QString key,QString title){
        for(auto child:hfChoices->findChildren<QWidget*>(QString(),Qt::FindDirectChildrenOnly))child->hide(),child->deleteLater();
        label(hfChoices,{32,38,780,50},title,23);
        button(hfChoices,{836,38,156,50},"Back",[this]{refreshHFSetup();});
        if(key=="sun"){
            auto value=label(hfChoices,{330,190,360,80},"",32,"#78e5ce");
            value->setAlignment(Qt::AlignCenter);
            auto change=[this,value](int delta){
                auto n=hfDraft["sun"].toInt();
                if(!n && delta)n=feed("sunspots")["months"].toObject()[QDateTime::currentDateTimeUtc().toString("yyyy-MM")].toInt(60);
                n=qBound(0,n+delta,311);hfDraft["sun"]=n;
                put(value,hfValue("sun",n));
            };
            change(0);
            int x=32;
            for(int step:{-10,-1,1,10}){
                auto b=button(hfChoices,{x,200,135,58},(step>0?"+":"")+QString::number(step),[change,step]{change(step);});
                b->setAutoRepeat(true);x+=146;if(x==324)x=711;
            }
            button(hfChoices,{32,314,460,59},"Automatic",[this]{hfDraft["sun"]=0;refreshHFSetup();});
            button(hfChoices,{526,314,466,59},"Done",[this]{refreshHFSetup();});
            label(hfChoices,{32,420,960,40},"Use the smoothed R12 on the original ITU scale (1–311). Automatic uses NOAA’s monthly forecast.",16);
            label(hfChoices,{32,470,960,40},"WorldView converts modern sunspot numbers to the ITU map scale automatically.",16,"#a8c5d8");
        }else{
            QJsonArray list;
            if(key=="watts")list={0,5,10,25,50,100,200,500,1000,1500};
            if(key=="height")list={15,20,25,30,35,40,50,60,70,80,100,120,150,200};
            if(key=="mode")list={"SSB","CW","FT8","WSPR"};
            if(key=="noise")list={"Quiet rural","Rural","Residential","City"};
            if(key=="metric")list={"Margin","SNR","dBm"};
            if(key=="arc")list={"Short","Long","Both"};
            int i=0;
            for(auto entry:list){
                QJsonValue val=entry;
                auto b=button(hfChoices,{32+324*(i%3),119+74*(i/3),312,57},hfValue(key,val),[this,key,val]{hfDraft[key]=val;refreshHFSetup();},true);
                b->setChecked(val==hfDraft[key]);++i;
            }
            QString note=key=="arc"?"Both uses the more reliable path to each destination. Tap a destination to compare.":
                key=="noise"?"Select the expected noise environment at the receiving station.":
                key=="height"?"The modeled receiving dipole stays at 35 ft. Height changes the transmit elevation pattern.":
                key=="mode"?"FT8 and WSPR use approximate SNR thresholds in a 2,500 Hz reference bandwidth.":
                key=="metric"?"Margin is the predicted SNR above the selected mode’s minimum. Zero is the threshold.":
                "Follow K4 reads the set power. Choosing a value here never changes transmitter power.";
            label(hfChoices,{32,500,960,53},note,16,"#ffcf75");
        }
        page(hfChoices);
    }
    void hfRuleLabels(){
        reliabilityRule->setText(QString("Reliability   %1%   ›").arg(relLimit));
        leadRule->setText(leadHours?QString("Advance notice   %1 h   ›").arg(leadHours):"At opening   ›");
    }
    void makeHFSetup(){
        hfSetup=new QWidget(this);hfChoices=new QWidget(this);hfRules=new QWidget(this);
        for(auto w:{hfSetup,hfChoices,hfRules})w->setGeometry(rect());
        label(hfSetup,{32,38,610,52},"SETUP    /    Propagation",23);
        button(hfSetup,{690,39,146,50},"Cancel",[this]{showSettings();});
        button(hfSetup,{850,39,142,50},"Done",[this]{draft["hf"]=hfDraft;showSettings();});
        QStringList titles={"TX power","Mode","TX dipole height","Receiver noise","Solar activity","Propagation path","Signal strength map","Live conditions overlay"};
        int i=0;
        for(QString k:{"watts","mode","height","noise","sun","arc","metric","weather"}){
            auto title=titles[i];
            int x=32+324*(i%3),y=110+94*(i/3);++i;
            label(hfSetup,{x,y,310,25},title,16,"#a8c5d8");
            auto b=button(hfSetup,{x,y+28,310,52},"",[this,k,title]{
                if(k=="weather"){hfDraft[k]=!hfDraft[k].toBool();refreshHFSetup();}
                else selectHFOption(k,title);
            });
            b->setObjectName("setting");hfFields[k]=b;
        }
        label(hfSetup,{32,397,960,33},"Reference antennas    ·    Horizontal half-wave dipoles broadside to each path. RX height 35 ft.",16);
        hfSetupNote=label(hfSetup,{32,435,960,34},"",16,"#74ebd2");
        label(hfSetup,{32,475,960,35},"P.533 estimates monthly conditions by UTC hour. Live overlays leave reliability unchanged.",16);
        label(hfSetup,{32,518,960,40},"Tap Done, then Save. These settings never change the radio.",17,"#ffd070");
        label(hfRules,{32,39,731,50},"ALERTS    /    P.533 predictions",22);
        button(hfRules,{844,39,148,50},"Done",[this]{page(alertPage);});
        QStringList labels={"Predicted opening","Confirmed by WSPR","Unexpected WSPR","Best window"};
        QStringList desc={"A regional sample reaches the reliability threshold.",
            "Recent reports support a favorable regional prediction.",
            "Reports reach a region with reliability below 25%.",
            "The best hour in the next day reaches the threshold."};
        i=0;
        for(QString name:{"Predicted","Confirmed","Unexpected","Window"}){
            hfChecks[name]=ruleCheck(hfRules,{32,109+64*i,316,54},labels[i]);
            label(hfRules,{356,109+64*i,630,54},desc[i],16);++i;
        }
        reliabilityRule=button(hfRules,{32,383,460,54},"",[this]{
            QList<int> values={50,60,70,75,80,90};relLimit=values[(values.indexOf(relLimit)+1)%values.size()];hfRuleLabels();});
        leadRule=button(hfRules,{526,383,466,54},"",[this]{
            QList<int> values={0,1,2,3,6};leadHours=values[(values.indexOf(leadHours)+1)%values.size()];hfRuleLabels();});
        label(hfRules,{32,454,960,40},"Uses selected HF bands, regions and station pairs. Each region has one reference grid.",16);
        label(hfRules,{32,503,960,46},"Confirmation requires the selected WSPR sources and distinct pairs within 15 minutes.",16,"#ffcf75");
    }
