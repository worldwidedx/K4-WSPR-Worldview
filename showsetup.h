// Included in WorldPanel. All edits remain in the parent setup draft.
    QWidget *showPage,*bandPage,*triggerPage;
    QString showKey;
    QJsonObject editShow;
    QMap<QString,QPushButton*> showButtons;
    QLabel *showTitle,*showHelp,*eventHelp,*mapAction,*mapResult,*mapHold,*mapDrag,*predictionBandHelp;
    QPushButton *showNow;
    bool showPending=false,extraMaps=false;
    QPushButton *moreMaps;
    QString pendingBand;
    QMap<QString,QPushButton*> bandModes;
    QVector<QCheckBox*> rotationChecks;
    QCheckBox *limitComparison;
    QLabel *bandTitle,*bandCount,*bandHint,*bandScope,*bandNote,*bandExtra;
    QPushButton *allRotation,*clearRotation,*bandDone;
    QString bandKey()const{return extraMaps?"hfBand":"band";}
    QString cycleKey()const{return extraMaps?"hfBands":"liveBands";}
    bool rotatingOneMap()const{
        const auto maps=editShow.value("maps").toArray();
        if(maps.size()!=1 || maps.first()=="Best")return false;
        return editShow.value(hfMaps().contains(maps.first().toString())?"hfBand":"band")=="Rotate";
    }
    void refreshBands(){
        bool rotating=pendingBand=="Rotate";
        auto list=extraMaps?hfBands():bands;
        bool single=list.contains(pendingBand);
        for(auto it=bandModes.begin();it!=bandModes.end();++it){
            auto key=it.key();
            it.value()->setChecked(key==pendingBand || (key=="Single" && single));
            if(bands.contains(key) || key=="60")it.value()->setVisible(!rotating && list.contains(key));
        }
        int n=chosen(rotationChecks).size();
        put(bandCount,rotating?QString("Bands to rotate     ·     %1 selected").arg(n):"Tap a band to hold it on the map");
        for(auto box:rotationChecks)box->setVisible(rotating);
        clearRotation->setVisible(rotating);allRotation->setVisible(rotating);
        clearRotation->setEnabled(rotating && n>0);allRotation->setEnabled(rotating && n<rotationChecks.size());
        limitComparison->setVisible(extraMaps && rotating);
        bandDone->setEnabled(pendingBand!="Single" && (!rotating || n>=2));
        QString hint;
        if(rotating)hint=n<2?"Check at least two bands, or tap Single band to choose just one.":
            "WorldView finishes the maps for each band before moving to the next higher frequency.";
        else if(pendingBand=="Follow")hint="Follow K4 reads the current band on VFO A.";
        else if(pendingBand=="Single")hint="Tap a band above, then tap Done.";
        else if(pendingBand=="All")hint="All bands combines WSPR reports. Live paths use the highest supported HF band per route.";
        else hint="This display will stay on "+pendingBand+" m even when you change bands on the K4.";
        put(bandHint,hint);
        put(bandScope,extraMaps?"For Reliability, Signal strength, 24 h forecast and Predicted vs observed.":
            "For live maps and WSPR overlays on live maps. 6 m supports observations only.");
        put(bandNote,extraMaps?"Predicted vs observed uses reports on the prediction band. 60 m has predictions only.":
            "Set a separate band under Prediction maps. These choices leave WSPR band hopping unchanged.");
        bandExtra->setVisible(!extraMaps || !rotating);
        put(bandExtra,extraMaps?"Best band and the path chart compare all 10 HF bands unless you limit them in Rotate bands.":rotating?
            "Live and prediction maps share one sequence. Each uses only the bands checked on its page.":
            "Choose Rotate bands to check the bands you want to see.");
    }
    void openBands(){
        pendingBand=editShow.value(bandKey()).toString();
        put(bandTitle,extraMaps?"PREDICTION BAND    /    Does not tune the K4":"LIVE BAND    /    Does not tune the K4");
        bandModes["All"]->setVisible(!extraMaps);
        int pos=extraMaps?0:1,span=extraMaps?324:243;
        for(QString key:{"Single","Follow","Rotate"})
            bandModes[key]->setGeometry(32+span*pos++,102,span-12,50);
        const auto list=extraMaps?hfBands():bands;
        auto checked=editShow.value(cycleKey()).toArray();
        for(int i=0;i<list.size();++i){
            auto b=list[i];
            bandModes[b]->setGeometry(32+(i%5)*194,224+(i/5)*73,184,61);
            auto box=rotationChecks[i];
            box->setText(b+" m");box->setProperty("choice",b);
            box->setObjectName("rotateBand"+b);box->setChecked(checked.contains(b));
        }
        limitComparison->setChecked(editShow.value("limitHF").toBool());
        refreshBands();page(bandPage);
    }
    void makeBands(){
        bandTitle=label(bandPage,{32,38,658,50},"",21);
        button(bandPage,{700,38,136,50},"Cancel",[this]{page(showPage);});
        bandDone=button(bandPage,{848,38,144,50},"Done",[this]{
            editShow[bandKey()]=pendingBand;
            if(pendingBand=="Rotate"){
                editShow[cycleKey()]=chosen(rotationChecks);
                if(extraMaps)editShow["limitHF"]=limitComparison->isChecked();
            }
            refreshOptions();page(showPage);
        });
        for(auto b:QStringList{"All","Single","Follow","Rotate","60"}+bands){
            QString text=b=="All"?"All bands":b=="Single"?"Single band":b=="Follow"?"Follow K4":b=="Rotate"?"Rotate bands":b+" m";
            auto btn=button(bandPage,{32,102,231,50},text,[this,b]{
                if(b!="Single" || !(extraMaps?hfBands():bands).contains(pendingBand))pendingBand=b;
                refreshBands();
            },true);
            btn->setObjectName("show_band_"+b);bandModes[b]=btn;
        }
        bandCount=label(bandPage,{32,164,590,46},"",19,"#73ebcf");
        auto bulk=[this](bool on){for(auto b:rotationChecks)b->setChecked(on);refreshBands();};
        allRotation=button(bandPage,{639,164,172,46},"Select all",[bulk]{bulk(true);});
        clearRotation=button(bandPage,{822,164,170,46},"Clear",[bulk]{bulk(false);});
        for(int i=0;i<10;++i){
            auto box=ruleCheck(bandPage,{32+194*(i%5),224+(i/5)*73,184,61},"");
            box->setStyleSheet(box->styleSheet()+"QCheckBox{font:bold 19px 'DejaVu Sans';padding-left:12px;spacing:16px}");
            connect(box,&QCheckBox::clicked,this,[this]{refreshBands();});
            rotationChecks<<box;
        }
        limitComparison=ruleCheck(bandPage,{32,378,960,52},"Limit Best band and the 24-hour path chart to these bands");
        limitComparison->setObjectName("limitHF");
        bandExtra=label(bandPage,{32,378,960,52},"",16,"#a8c5d8");
        bandHint=label(bandPage,{32,440,960,38},"",16,"#ffcf75");
        bandScope=label(bandPage,{32,483,960,38},"",16);
        bandNote=label(bandPage,{32,527,960,38},"",16,"#a8c5d8");
    }
    void endShowSave(QString message){
        showPending=false;showPage->setEnabled(true);
        if(!message.isEmpty())put(showHelp,message);
    }
    void showOptions(QString key){
        extraMaps=hfMaps().contains(draft[key+"Show"].toObject()["maps"].toArray().first().toString());
        showNow->setVisible(key=="main");
        showKey=key+"Show";editShow=draft[showKey].toObject();
        if(editShow.isEmpty())editShow={{"mode","Fixed"},{"maps",QJsonArray{"WSPR"}},{"band","All"},{"seconds",60},
            {"skip",true},{"overlay",false},{"triggers",QJsonArray{"Opening","Storm","Flare","Improving","Twilight"}}};
        editShow["hfBand"]=predictionBand(editShow);
        editShow["liveBands"]=QJsonArray::fromStringList(rotationBands(editShow,false));
        editShow["hfBands"]=QJsonArray::fromStringList(rotationBands(editShow,true));
        editShow["limitHF"]=editShow.value("limitHF").toBool();
        refreshOptions();page(showPage);
    }
    void mapInstructions(){
        const bool mouse=showKey=="externalShow";
        const auto maps=editShow.value("maps").toArray();
        const bool bandsOnly=rotatingOneMap();
        const bool hours=maps.size()==1 && maps.first()=="Forecast" && !bandsOnly;
        const QString step=hours?"hour":bandsOnly?"band":"map";
        const QString click=mouse?"Left-click":"Tap";
        predictionBandHelp->setVisible(extraMaps);
        if(extraMaps){
            auto count=comparisonBands(editShow).size();
            put(predictionBandHelp,count==10?"Best band and the 24-hour path chart compare all 10 HF bands.":
                QString("Best band and the 24-hour path chart use only your %1 checked bands.").arg(count));
            put(mapAction,"Prediction maps    "+click+" a callsign or an empty spot.");
            put(mapResult,"Choose Predict for the 24-hour chart. Use Next during rotation.");
        }else{
            put(mapAction,"Live maps    "+click+" a marker or callsign for details.");
            put(mapResult,QString("During rotation, %1 empty space for the next %2.").arg(click.toLower(),bandsOnly?"band":"map"));
        }
        put(mapHold,mouse?"Move the mouse to show controls. Hold the left button for 0.6 s and release to pause or resume.":
                          "To pause or resume, hold one finger still on the map for 0.6 s, then lift it.");
        if(mouse)
            put(mapDrag,QString("Drag left for the next %1, right to go back. Use the wheel to zoom. When zoomed in, drag to pan.").arg(step));
        else
            put(mapDrag,QString("Swipe left for the next %1 or right for the previous one. When zoomed in, drag to pan.").arg(step));
    }
    void refreshOptions(){
        mapInstructions();
        moreMaps->setText(extraMaps?"‹ Live maps":"Prediction maps  ›");
        bool fixed=editShow["mode"]=="Fixed";
        put(showTitle,showKey=="mainShow"?"MAIN   /   WorldView maps":"EXTERNAL   /   WorldView maps");
        for(auto it=showButtons.begin();it!=showButtons.end();++it){
            auto key=it.key().section('_',0,0),val=it.key().section('_',1);
            auto b=it.value();auto v=editShow.value(key);
            if(key=="events"){b->setEnabled(editShow["mode"]=="Adaptive");continue;}
            if(key=="choose"){
                auto band=editShow.value(bandKey()).toString();
                auto value=band=="All"?QString("All bands"):band=="Follow"?QString("Follow K4"):
                    band=="Rotate"?QString("Rotate %1 bands").arg(editShow.value(cycleKey()).toArray().size()):band+" m";
                b->setText((extraMaps?QString("Prediction band   "):QString("Live band   "))+value+"   ›");continue;
            }
            if(key=="seconds")b->setEnabled(!fixed || rotatingOneMap() || editShow.value("maps").toArray().contains("Forecast"));
            if(key=="maps"){
                b->setVisible(hfMaps().contains(val)==extraMaps);
                auto base=b->property("mapName").toString();int n=0;
                for(auto item:v.toArray()){++n;if(item==val)break;}
                b->setText(!fixed && v.toArray().contains(val)?QString("%1   %2").arg(n).arg(base):base);
            }
            b->setChecked(v.isArray()?v.toArray().contains(val):v.isBool()?v.toBool():v.toVariant().toString()==val);
        }
        bool adaptive=editShow["mode"]=="Adaptive";
        eventHelp->setVisible(adaptive);
        if(adaptive){
            put(showHelp,"Keep one map or rotate several. Tap Events to choose what can interrupt them.");
            auto enabled=editShow["triggers"].toArray();
            QString example;
            if(enabled.contains("Storm"))example="A geomagnetic storm shows the Aurora map";
            else if(enabled.contains("Opening"))example="A new band opening shows its paths";
            else if(enabled.contains("Flare"))example="A solar flare shows the Absorption map";
            else if(enabled.contains("Improving"))example="Improving F2 conditions show MUF coverage";
            else if(enabled.contains("Twilight"))example="Local sunrise or sunset shows the Greyline map";
            int seconds=editShow["seconds"].toInt(60);
            auto duration=seconds<60?QString::number(seconds)+" s":QString::number(seconds/60)+" min";
            put(eventHelp,example.isEmpty()?"No events selected. Your maps will run without interruptions.":
                example+" for "+duration+", then your previous map returns.");
        }else if(fixed && editShow.value("maps").toArray().contains("Forecast"))
            put(showHelp,rotatingOneMap()?"One band per interval. The forecast advances an hour after all checked bands.":
                "The forecast advances one hour per interval. Pause to study a particular hour.");
        else put(showHelp,fixed?"Select one map. A rotating band changes at the selected interval.":
            "Select maps to cycle through in the order you tap them.");
    }
    void makeShowSetup(){
        showPage=new QWidget(this);bandPage=new QWidget(this);triggerPage=new QWidget(this);
        for(auto p:{showPage,bandPage,triggerPage})p->setGeometry(rect());
        showTitle=label(showPage,{32,38,416,50},"",22);
        showNow=button(showPage,{468,38,220,50},"Save and show",[this]{
            if(showKey!="mainShow" || showPending)return;
            auto updated=draft;updated["mainShow"]=editShow;
            showPending=true;showPage->setEnabled(false);
            if(fixture){ingest({{"settings",updated},{"settingsSaved",true}});return;}
            QJsonObject cmd{{"op","settings"},{"settings",updated}};
            if(socket.state()!=QLocalSocket::ConnectedState ||
               socket.write(QJsonDocument(cmd).toJson(QJsonDocument::Compact)+"\n")<0)
                endShowSave("Service offline. Settings not saved.");
        });
        showNow->setObjectName("showOnK4");
        button(showPage,{700,38,136,50},"Cancel",[this]{page(displayPage);refreshDisplay();});
        button(showPage,{848,38,144,50},"Done",[this]{
            draft[showKey]=editShow;page(displayPage);refreshDisplay();
        });
        auto field=[this](QWidget *p,QRect box,QString text,QString key,QString value){
            auto b=button(p,box,text,[this,key,value]{
                if(key=="choose"){openBands();return;}
                if(key=="events"){page(triggerPage);return;}
                auto v=editShow.value(key);
                if(v.isArray()){
                    auto items=v.toArray();
                    if(key=="maps" && editShow["mode"]=="Fixed")items=QJsonArray{value};
                    else if(!items.contains(value))items.append(value);
                    else if(items.size()>1 || key=="triggers"){
                        for(int i=0;i<items.size();i++)if(items[i]==value){items.removeAt(i);break;}
                    }
                    editShow[key]=items;
                }else if(v.isBool())editShow[key]=!v.toBool();
                else if(key=="seconds")editShow[key]=value.toInt();
                else editShow[key]=value;
                if(key=="mode" && value=="Fixed")editShow["maps"]=QJsonArray{editShow["maps"].toArray().first()};
                refreshOptions();
            },key!="choose" && key!="events");
            if(key=="maps")b->setProperty("mapName",text);
            auto id=key+"_"+value;b->setObjectName("show_"+id);showButtons[id]=b;
        };
        int i=0;
        for(QString m:{"Fixed","Rotate","Adaptive"}){
            field(showPage,{32+i*324,98,312,48},m,"mode",m);++i;
        }
        showHelp=label(showPage,{32,151,960,23},"",16,"#a8c5d8");
        eventHelp=label(showPage,{32,174,960,23},"",16,"#ffcf75");
        eventHelp->setObjectName("adaptiveExample");
        QStringList names={"WSPR RX + TX","WSPR RX","WSPR TX","MUF coverage","Propagation paths","Band openings","Aurora","Absorption","Greyline"};
        i=0;
        for(QString m:{"WSPR","RX","TX","MUF","Paths","Openings","Aurora","Absorption","Greyline"}){
            field(showPage,{32+324*(i%3),201+52*(i/3),312,47},names[i],"maps",m);++i;
        }
        i=0;
        for(auto m:hfMaps()){
            field(showPage,{32+324*(i%3),201+52*(i/3),312,47},hfName(m),"maps",m);++i;
        }
        moreMaps=button(showPage,{32,475,251,45},"Prediction maps  ›",[this]{extraMaps=!extraMaps;refreshOptions();});
        moreMaps->setObjectName("moreMaps");
        label(showPage,{32,360,135,48},"Interval",17,"#a8c5d8");
        i=0;
        for(int n:{15,30,60,120,300,600}){
            field(showPage,{174+i*138,360,128,48},n<60?QString::number(n)+" s":QString::number(n/60)+" min","seconds",QString::number(n));++i;
        }
        field(showPage,{32,417,380,49},"Band","choose","");
        field(showPage,{423,417,178,49},"Overlay WSPR","overlay","");
        field(showPage,{612,417,211,49},"Skip missing data","skip","");
        field(showPage,{834,417,158,49},"Events   ›","events","");
        predictionBandHelp=label(showPage,{32,308,960,43},"",16,"#a8c5d8");
        mapAction=label(showPage,{298,474,694,23},"",16,"#73ebcf");
        mapResult=label(showPage,{298,497,694,23},"",16);
        mapHold=label(showPage,{32,524,960,23},"",16);
        mapDrag=label(showPage,{32,547,960,23},"",16);
        makeBands();
        label(triggerPage,{32,38,768,50},"ADAPTIVE    /    Temporary maps",22);
        button(triggerPage,{844,38,148,50},"Done",[this]{page(showPage);});
        QStringList triggers={"Band opening","Geomagnetic storm","Solar flare","Improving F2","Local greyline"};
        QStringList detail={"Show the new opening and its observed paths.","Show the auroral oval at Kp 5 or above.","Show absorption during an M or X class flare.","Show expanding MUF coverage for the selected band.","Show the sunrise or sunset zone near your grid."};
        triggers<<"Unexpected WSPR"<<"Rising reliability"<<"Best band change";
        detail<<"Show reports in regions with low predicted reliability."<<"Show a 15-point rise in average regional reliability."<<"Show a change in the leading band across selected regions.";
        i=0;
        for(QString name:{"Opening","Storm","Flare","Improving","Twilight","Surprise","Coverage","Better"}){
            field(triggerPage,{32,95+49*i,306,45},triggers[i],"triggers",name);
            label(triggerPage,{356,95+49*i,636,45},detail[i],16);++i;
        }
        label(triggerPage,{32,492,960,34},"Each event lasts one interval. Rotation then resumes. Opening filters apply.",17);
        label(triggerPage,{32,531,960,34},"These selections do not change your alert subscriptions.",16,"#a8c5d8");
    }
