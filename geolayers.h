// Included in SpotMap so all geographic layers share projection and wrapping.
public:
    bool focusEvent=false,showContext=false;
    Reports context;
    // Keep the short way across the date line and include route vertices
    // at high latitudes so both the endpoints and arcs fit the display.
    void fitEvent(bool all=false){
        if(!reports.located){zoom(0);return;}
        auto home=project(reports.home);
        QRectF bounds(home,QSizeF(.01,.01));
        auto include=[&](QPointF pos){
            auto p=project(pos);
            p.rx()-=width()*qRound((p.x()-home.x())/width());
            bounds|=QRectF(p,QSizeF(.01,.01));
        };
        auto collect=[&](const Reports &set){
            for(auto &r:set.paths){
                include(r.nearPoint);include(r.remote);
                double arc=angle(r.nearPoint,r.remote);
                if(arc<.01 || qAbs(qSin(arc))<1e-7)continue;
                for(int i=1;i<16;i++){
                    double x=0,y=0,z=0;
                    auto add=[&](QPointF pos,double weight){
                        double lat=qDegreesToRadians(pos.y()),lon=qDegreesToRadians(pos.x());
                        x+=weight*qCos(lat)*qCos(lon);y+=weight*qCos(lat)*qSin(lon);z+=weight*qSin(lat);
                    };
                    add(r.nearPoint,qSin((16-i)*arc/16));add(r.remote,qSin(i*arc/16));
                    include({qRadiansToDegrees(qAtan2(y,x)),qRadiansToDegrees(qAtan2(z,qSqrt(x*x+y*y)))});
                }
            }
        };
        collect(reports);
        if(all)collect(context);
        scale=qBound(1.,qMin((width()-155.)/bounds.width(),(height()-89.)/bounds.height()),12.);
        if(reports.paths.isEmpty())scale=2.;
        origin=QPointF(width()/2.,height()/2.)-scale*bounds.center();
        constrain();
    }
    void paintEventContext(QPainter &p){
        p.save();
        QRegion shaded;
        for(auto &r:reports.paths){
            auto pos=screenPoint(r.remote).toPoint();
            if(shaded.contains(pos))continue;
            shaded+=QRect(pos-QPoint(14,14),QSize(29,29));
            QRadialGradient glow(pos,49);
            glow.setColorAt(0,QColor(36,235,189,123));
            glow.setColorAt(.5,QColor(25,208,182,71));
            glow.setColorAt(1,QColor(8,176,161,0));
            p.setBrush(glow);p.setPen(Qt::NoPen);p.drawEllipse(pos,49,49);
        }
        p.translate(origin);p.scale(scale,scale);
        p.setPen(QPen(QColor(178,201,230,showContext?130:38),.85/scale));
        for(auto &r:context.paths)drawRoute(p,r.nearPoint,r.remote);
        p.restore();
        p.save();p.setBrush(QColor(189,209,228,showContext?200:65));p.setPen(Qt::NoPen);
        for(auto &r:context.paths)p.drawEllipse(screenPoint(r.remote),2,2);
        p.restore();
    }
    bool atlas=false,miles=false,borders=false,labels=true,maiden=false,rings=false,heat=false,solarOnly=false;
    qint64 timeCursor=0;
    QImage overlay,hfGrid;
    QJsonArray nations;
    QVector<QPainterPath> countries;
    double hdmiScale=0;
    QRegion reserved;
    QPainterPath outlines;
    QString note;
    QJsonArray view()const{return {scale,origin.x()/width(),origin.y()/height()};}
    void restoreView(QJsonArray a){
        if(a.size()!=3)return;
        scale=qBound(1.,a[0].toDouble(),16.);
        origin={a[1].toDouble()*width(),a[2].toDouble()*height()};
        constrain();
    }
    void centerHome(){
        if(!reports.located)return;
        origin=QPointF(width()/2.,height()/2.)-scale*project(reports.home);
        constrain();
    }
    void resizeChart(int h,int w=960){
        auto old=view();setFixedSize(w,h);outlines=QPainterPath();restoreView(old);
        if(!info->isHidden())info->move(info->x()<w/2?12:w-info->width()-12,(h-info->height())/2);
    }
    void dismiss(){info->hide();targets.clear();update();}
    void openRecord(QJsonObject r){
        for(auto &path:reports.paths)if(path.spots.contains(r)){
            info->open({MapItem{path.remote,path.call,path.regional?"Regional WSPR":path.tx?"WSPR TX   ·   Heard me":"WSPR RX   ·   Heard here",
                     r,false,6371*angle(reports.home,path.remote)}},screenPoint(path.remote).x());
            return;
        }
    }
    static QString locator(QPointF p){
        double lon=qBound(0.,p.x()+180,359.99999),lat=qBound(0.,p.y()+90,179.99999);
        return QString("%1%2%3%4%5%6").arg(QChar('A'+int(lon/20))).arg(QChar('A'+int(lat/10)))
          .arg(int(lon/2)%10).arg(int(lat)%10).arg(QChar('a'+int(lon*12)%24)).arg(QChar('a'+int(lat*24)%24));
    }
    void inspectPoint(QPoint click){
        QPointF pos(wrap(click.x()-origin.x())*360/(width()*scale)-180,90-(click.y()-origin.y())*180/(height()*scale));
        info->open({MapItem{pos,locator(pos),"Maidenhead grid",QJsonObject{{"point",true}},false,
              reports.located?6371*angle(reports.home,pos):-1}},click.x());
    }
    void loadCountries(){
        if(!nations.isEmpty())return;
        QFile f(qEnvironmentVariable("K4_WSPR_MAPS","/opt/k4-world")+"/countries.json");
        if(f.open(QIODevice::ReadOnly))nations=QJsonDocument::fromJson(f.readAll()).array();
        if(hdmiScale)for(auto country:nations){
            QPainterPath area;
            for(auto polygon:country.toArray()[4].toArray()){
                QPolygonF points;
                for(auto pt:polygon.toArray()){
                    auto v=pt.toArray();points<<QPointF(v[0].toDouble(),v[1].toDouble());
                }
                area.addPolygon(points);area.closeSubpath();
            }
            countries.append(area);
        }
    }
    void ground(QPainter &p){
        if(!hfGrid.isNull()){
            // Paint the padded cell grid directly into the HDMI viewport. The
            // extra column at each end blends across the date line at any zoom.
            p.save();p.setRenderHint(QPainter::SmoothPixmapTransform);
            QRectF area(origin,QSizeF(width()*scale,height()*scale));
            double pad=area.width()/(hfGrid.width()-2);
            auto draw=[&](QRectF r){
                p.save();p.setClipRect(r,Qt::IntersectClip);
                p.drawImage(r.adjusted(-pad,0,pad,0),hfGrid);p.restore();
            };
            draw(area);
            if(area.right()<width())draw(area.translated(area.width(),0));
            p.restore();
        }
        if(!overlay.isNull()){
            p.save();p.setRenderHint(QPainter::SmoothPixmapTransform);
            QRectF area(origin,QSizeF(width()*scale,height()*scale));
            p.drawImage(area,overlay);
            if(area.right()<width())p.drawImage(area.translated(area.width(),0),overlay);
            p.restore();
        }
        if(borders || labels)loadCountries();
        if(borders && outlines.isEmpty()){
            for(auto country:nations)for(auto polygon:country.toArray()[4].toArray()){
                bool start=true;
                for(auto pt:polygon.toArray()){
                    auto pair=pt.toArray();
                    auto pos=project({pair[0].toDouble(),pair[1].toDouble()});
                    if(start)outlines.moveTo(pos);else outlines.lineTo(pos);
                    start=false;
                }
            }
        }
        p.save();p.translate(origin);p.scale(scale,scale);
        for(int n=0;n<2;++n){
            if(borders){
                p.setPen(QPen(QColor(240,245,255,96),.75/scale));p.drawPath(outlines);
            }
            if(maiden){
                p.setPen(QPen(QColor(185,223,245,72),.8/scale));
                int count=scale>=5?180:18;
                for(int j=0;j<count;j++){
                    auto x=j*width()/double(count),y=j*height()/double(count);
                    p.drawLine(QPointF(x,0),QPointF(x,height()));p.drawLine(QPointF(0,y),QPointF(width(),y));
                }
            }
            if(origin.x()+width()*scale>=width())break;
            p.translate(width(),0);
        }
        p.restore();
    }
    void geography(QPainter &p,QRegion &used){
        p.save();QFont f=p.font();f.setPixelSize(hdmiScale?qRound(14*hdmiScale):14);
        if(hdmiScale)f.setWeight(QFont::Medium);
        p.setFont(f);
        auto caption=[&](QPoint pos,QString s,QColor color,int country=-1){
            if(!rect().contains(pos))return;
            QRect box(0,0,p.fontMetrics().horizontalAdvance(s)+6,hdmiScale?p.fontMetrics().height()+2:20);box.moveCenter(pos);
            if(!rect().contains(box)||used.intersects(box))return;
            if(country>=0){
                auto a=nations[country].toArray();
                double dx=360.*box.width()/(width()*scale),dy=180.*box.height()/(height()*scale);
                if(country>=countries.size() || !countries[country].contains(
                    QRectF(a[1].toDouble()-dx/2,a[2].toDouble()-dy/2,dx,dy)))return;
            }
            used+=box;
            p.setPen(QColor(0,0,0,220));p.drawText(box.translated(1,1),Qt::AlignCenter,s);
            p.setPen(color);p.drawText(box,Qt::AlignCenter,s);
        };
        if(maiden){
            int count=scale>=5?180:18;
            for(int i=0;i<count;i++){
                double x=(i+.5)*360/count-180;
                if(screenPoint({x,0}).x()>width())continue;
                for(int j=0;j<count;j++){
                    QPointF a(x,(j+.5)*180/count-90);
                    caption(screenPoint(a).toPoint(),locator(a).left(count==18?2:4),QColor("#99cee8"));
                }
            }
        }
        if(labels && (hdmiScale || scale>=1.45))for(int i=0;i<nations.size();++i){
            auto a=nations[i].toArray();
            if(!hdmiScale && a[3].toInt()>scale+1)continue;
            caption(screenPoint({a[1].toDouble(),a[2].toDouble()}).toPoint(),a[0].toString(),QColor("#e7dfcb"),hdmiScale?i:-1);
        }
        p.restore();
    }
    int weatherGrid(QJsonArray cells,bool aurora){
        int w=aurora?180:90;
        int peak=0;
        overlay=QImage(w,90,QImage::Format_ARGB32_Premultiplied);
        overlay.fill(Qt::transparent);
        for(int y=0;y<qMin(cells.size(),90);++y){
            auto row=cells[y].toArray();
            for(int x=0;x<qMin(w,row.size());++x){
                int n=row[x].toInt();
                peak=qMax(peak,n);
                if(idleMap && aurora){
                    // Continuous opacity avoids a bright contour at the lowest values.
                    double t=qBound(0.,n/100.,1.);
                    overlay.setPixelColor(x,y,QColor(qMin(255,3*qMax(0,n)),255,106,qRound(195*t*t*(3-2*t))));
                    continue;
                }
                if(n<(aurora?4:1))continue;
                QColor color=aurora?QColor(qMin(255,3*n),255,106,qMin(212,40+3*n)):
                    QColor(255,qMax(32,211-n),50,qMin(210,40+n));
                overlay.setPixelColor(x,y,color);
            }
        }
        return peak;
    }
    bool sampledF2=false,marginalF2=false;
    void coverage(double freq){
        sampledF2=marginalF2=false;
        skip=-1;firstReturn.clear();
        auto sectors=regional["sectors"].toArray();
        if(!reports.located||sectors.size()!=24 || freq<=0)return;
        // Interpolate one radial profile per degree. Both the shaded pixels
        // and first-return contour use the same path-midpoint estimates.
        QVector<QJsonArray> bins;for(auto v:sectors)bins.append(v.toArray());
        QVector<double> profiles(360*13,0.);
        firstReturn.fill(-1.,360);
        double nearest=3001;
        for(int az=0;az<360;++az){
            int lo=az/15,hi=(lo+1)%24;
            double mix=(az%15)/15.;
            auto row=profiles.data()+13*az;
            bool valid=true;
            for(int j=0;j<13;++j){
                double a=bins[lo].at(j).toDouble(),b=bins[hi].at(j).toDouble();
                if(a<=0 || (mix>0 && b<=0)){valid=false;break;}
                row[j]=a+mix*(b-a);
            }
            if(!valid)continue;
            sampledF2=true;
            for(int j=0;j<13;++j)if(row[j]>=freq){
                double km=j?250.*(j-1+(freq-row[j-1])/(row[j]-row[j-1])):0.;
                firstReturn[az]=km;
                nearest=qMin(nearest,km);
                break;
            }
        }
        if(nearest<=3000)skip=qRound(nearest/50)*50;
        else if(f2Limits(sectors).size()>=18)skip=-2;
        overlay=QImage(720,360,QImage::Format_ARGB32_Premultiplied);overlay.fill(Qt::transparent);
        for(int y=0;y<360;++y){
            double lat=89.75-y*.5;
            if(qAbs(lat-reports.home.y())>28)continue;
            for(int x=0;x<720;++x){
                QPointF a(x*.5-179.75,lat);
                double d=angle(a,reports.home)*6371;
                if(d>3000)continue;
                int az=heading(reports.home,a);
                double z=d/250;
                int idx=qMin(11,int(z));
                auto row=profiles.constData()+13*az;
                if(row[12]<=0)continue;
                double m=row[idx]+(z-idx)*(row[idx+1]-row[idx]);
                if(m>=freq)overlay.setPixelColor(x,y,QColor(30,225,180,qMin(108,55+int(230*(m/freq-1)))));
                else if(m>freq*.9){
                    marginalF2=true;
                    overlay.setPixelColor(x,y,QColor(255,185,52,int(650*(m/freq-.9))));
                }
            }
        }
    }
    void density(){
        overlay=QImage(720,360,QImage::Format_ARGB32_Premultiplied);overlay.fill(Qt::transparent);
        QVector<double> count(720*360);
        for(auto &r:reports.paths){
            int u=qRound((r.remote.x()+180)*2),v=qRound((90-r.remote.y())*2);
            for(int i=-10;i<=10;i++)for(int j=-10;j<=10;j++){
                if(v+j>=0 && v+j<360)count[(v+j)*720+(720+u+i)%720]+=qExp(-(i*i+j*j)/32.)*r.spots.size();
            }
        }
        double peak=*std::max_element(count.begin(),count.end());
        if(!peak)return;
        for(int i=0;i<count.size();i++)if(count[i]>.02){
            double a=qLn(1+count[i])/qLn(1+peak);
            overlay.setPixelColor(i%720,i/720,QColor::fromHsv(qRound((1-a)*180),220,255,qRound(220*qSqrt(a))));
        }
    }
