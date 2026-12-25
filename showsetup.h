// Included in WorldPanel. All edits remain in the parent setup draft.
    QWidget *showPage,*bandPage,*triggerPage;
    QString showKey;
    QJsonObject editShow;
    QMap<QString,QPushButton*> showButtons;
    QLabel *showTitle,*showHelp,*eventHelp;
    QPushButton *showNow;
    bool showPending=false;
    void endShowSave(QString message){
        showPending=false;showPage->setEnabled(true);
        if(!message.isEmpty())put(showHelp,message);
    }
    void showOptions(QString key){
        showNow->setVisible(key=="main");
        showKey=key+"Show";editShow=draft[showKey].toObject();
        if(editShow.isEmpty())editShow={{"mode","Fixed"},{"maps",QJsonArray{"WSPR"}},{"band","All"},{"seconds",60},
            {"skip",true},{"overlay",false},{"triggers",QJsonArray{"Opening","Storm","Flare","Improving","Twilight"}}};
        refreshOptions();page(showPage);
    }
    void refreshOptions(){
        bool fixed=editShow["mode"]=="Fixed";
        put(showTitle,showKey=="mainShow"?"MAIN   /   WorldView maps":"EXTERNAL   /   WorldView maps");
        for(auto it=showButtons.begin();it!=showButtons.end();++it){
            auto key=it.key().section('_',0,0),val=it.key().section('_',1);
            auto b=it.value();auto v=editShow.value(key);
            if(key=="events"){b->setEnabled(editShow["mode"]=="Adaptive");continue;}
            if(key=="choose"){
                auto band=editShow["band"].toString();
                if(bands.contains(band))band+=" m";
                b->setText("Band   "+band+"   ›");continue;
            }
            if(key=="seconds")b->setEnabled(!fixed || editShow["band"]=="Rotate");
            if(key=="maps"){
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
        }else put(showHelp,fixed?"Select one map. A rotating band changes at the selected interval.":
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
                if(key=="choose"){page(bandPage);return;}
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
                refreshOptions();if(key=="band")page(showPage);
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
        label(showPage,{32,360,135,48},"Interval",17,"#a8c5d8");
        i=0;
        for(int n:{15,30,60,120,300,600}){
            field(showPage,{174+i*138,360,128,48},n<60?QString::number(n)+" s":QString::number(n/60)+" min","seconds",QString::number(n));++i;
        }
        field(showPage,{32,417,240,49},"Band","choose","");
        field(showPage,{282,417,235,49},"Overlay WSPR","overlay","");
        field(showPage,{528,417,241,49},"Skip missing data","skip","");
        field(showPage,{780,417,212,49},"Events   ›","events","");
        label(showPage,{32,483,960,34},"Overlay WSPR adds white observation paths to compatible maps.",16,"#a8c5d8");
        label(showPage,{32,524,960,35},"Tap empty map space to advance. Hold to pause or resume. Swipe to change maps.",16);
        label(bandPage,{32,38,764,54},"MAP BAND    /    Does not tune the K4",21);
        button(bandPage,{844,38,148,50},"Back",[this]{page(showPage);});
        i=0;
        for(auto band:QStringList{"All","Follow","Rotate"}+bands){
            QString text=band=="Follow"?"Follow K4":band=="Rotate"?"Rotate HF bands":band=="All"?"All bands":band+" m";
            field(bandPage,{32+i%3*324,113+i/3*75,312,60},text,"band",band);++i;
        }
        label(bandPage,{32,495,960,36},"All bands shows all reports. Predicted paths use the highest supported HF band per route.",16);
        label(bandPage,{32,533,960,33},"6 m shows observations only. F2 predictions do not model sporadic E.",16,"#a8c5d8");
        label(triggerPage,{32,38,768,50},"ADAPTIVE    /    Temporary maps",22);
        button(triggerPage,{844,38,148,50},"Done",[this]{page(showPage);});
        QStringList triggers={"Band opening","Geomagnetic storm","Solar flare","Improving F2","Local greyline"};
        QStringList detail={"Show the new opening and its observed paths.","Show the auroral oval at Kp 5 or above.","Show absorption during an M or X class flare.","Show expanding MUF coverage for the selected band.","Show the sunrise or sunset zone near your grid."};
        i=0;
        for(QString name:{"Opening","Storm","Flare","Improving","Twilight"}){
            field(triggerPage,{32,112+73*i,306,57},triggers[i],"triggers",name);
            label(triggerPage,{356,112+73*i,636,57},detail[i],17);++i;
        }
        label(triggerPage,{32,492,960,34},"Each event lasts one interval. Rotation then resumes. Opening filters apply.",17);
        label(triggerPage,{32,531,960,34},"These selections do not change your alert subscriptions.",16,"#a8c5d8");
    }
