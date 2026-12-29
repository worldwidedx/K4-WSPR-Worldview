#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSet>
#include <QWidget>
#include <QtMath>
#include <QDateTime>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QImageReader>
#include <QCoreApplication>
#include <QVariant>
#include <QFile>
#include <QJsonDocument>
#include "mapinfo.h"
#include <algorithm>
#include <functional>
#include <QElapsedTimer>

namespace wspr {
inline bool wsprOffset(qint64 hz){return hz>=1250 && hz<=1750;}
// Match worldfeeds.coverage_masks. A missing distance is unknown.
inline QVector<double> f2Limits(const QJsonArray &sectors){
    QVector<double> result;
    if(sectors.size()!=24)return result;
    for(auto v:sectors){
        auto row=v.toArray();
        if(row.size()!=13)continue;
        double peak=0;
        for(auto x:row){
            if(x.toDouble()<=0){peak=0;break;}
            peak=qMax(peak,x.toDouble());
        }
        if(peak>0)result.append(peak);
    }
    return result;
}
// Geographic coordinates in degrees, east and north positive.
inline bool location(QString grid, QPointF &p) {
    static const QRegularExpression valid("^[A-R]{2}[0-9]{2}([A-X]{2})?$");
    grid=grid.trimmed().toUpper();
    if(!valid.match(grid).hasMatch()) return false;
    double x=(grid[0].unicode()-65)*20+grid[2].digitValue()*2-180;
    double y=(grid[1].unicode()-65)*10+grid[3].digitValue()-90;
    p=grid.size()==4 ? QPointF(x+1,y+.5) :
       QPointF(x+(grid[4].unicode()-65+.5)/12,y+(grid[5].unicode()-65+.5)/24);
    return true;
}
inline double angle(QPointF a,QPointF b) {
    double t=qSin(qDegreesToRadians(b.y()-a.y())/2);
    double u=qSin(qDegreesToRadians(b.x()-a.x())/2);
    return 2*qAsin(qBound(0.,qSqrt(t*t+qCos(qDegreesToRadians(a.y()))*
                                  qCos(qDegreesToRadians(b.y()))*u*u),1.));
}
struct Path {
    QString call;
    QPointF remote;
    bool tx;
    QJsonArray spots;
    bool regional=false;
    QPointF nearPoint;
};
struct Reports {
    QPointF home;
    bool located=false;
    QVector<Path> paths;
    void load(QString call,QString grid,const QJsonArray &rows) {
        paths.clear();
        located=location(grid,home);
        if(!located || call.isEmpty()) return;
        QHash<QString,int> seen;
        for(auto value:rows) {
            auto r=value.toObject();
            auto field=[&](QString name){return r[name].toString().trimmed().toUpper();};
            bool region=r["public"].toBool();
            bool tx=region?r["nearTx"].toBool():field("tx_sign")==call;
            if(!region && tx==(field("rx_sign")==call)) continue;
            QString local=field(tx?"tx_loc":"rx_loc");
            if(!region && !local.isEmpty() && local.left(4)!=grid.left(4).toUpper()) continue;
            QString remote=field(tx?"rx_sign":"tx_sign");
            QString loc=field(tx?"rx_loc":"tx_loc");
            QPointF p;
            if(remote.isEmpty() || !location(loc,p)) continue;
            QString key=(tx?"T":"R")+remote+"/"+loc+(region?"/"+local:"");
            if(!seen.contains(key)){
                QPointF nearPoint=home;
                if(region && !location(local,nearPoint))continue;
                seen[key]=paths.size();
                paths.append(Path{remote,p,tx,{},region,nearPoint});
            }
            paths[seen.value(key)].spots.append(r);
        }
    }
};

class SpotMap final : public QWidget {
    friend struct IdleTest;
    struct Target { QPoint center; QRect label; QVector<MapItem> records; };
    QVector<Target> targets;
    MapInfo *info;
    bool ionosphere=false,moved=false;
    QPoint pressed;
    void selectAt(QPoint pos){
        QVector<QPair<int,int>> nearby;
        for(int i=0;i<targets.size();i++){
            auto &t=targets[i];
            int d=qRound(QLineF(pos,t.center).length());
            if(t.label.contains(pos))d=-1;
            if(d<=19)nearby.append(qMakePair(d,i));
        }
        std::sort(nearby.begin(),nearby.end());
        QVector<MapItem> hits;
        for(auto hit:nearby){
            if(hit.first>=0 && nearby.first().first<0)break;
            hits+=targets[hit.second].records;
        }
        if(atlas && hits.isEmpty() && info->isHidden()){inspectPoint(pos);return;}
        info->open(hits,pos.x());
    }
    QPainterPath land;
    QImage terrain,lights;
    bool loaded=false;
    static QImage texture(const char *name){
        auto app=QCoreApplication::instance();
        auto cacheName=QByteArray("k4.world.")+name;
        auto cached=app->property(cacheName.constData()).value<QImage>();
        if(!cached.isNull())return cached;
        QImageReader reader(qEnvironmentVariable("K4_WSPR_MAPS","/opt/k4-wspr")+"/"+name);
        if(!reader.canRead())return {};
        reader.setScaledSize(QSize(2880,1440));
        QImage img=reader.read().convertToFormat(QImage::Format_RGB32);
        app->setProperty(cacheName.constData(),img);
        return img;
    }
    void paintEarth(QPainter &p){
        auto projectTexture=[this](QPainter &out,const QImage &image){
            out.setRenderHint(QPainter::SmoothPixmapTransform);
            QRectF dest(origin,QSizeF(width()*scale,height()*scale));
            out.drawImage(dest,image);
            if(dest.right()<width())out.drawImage(dest.translated(dest.width(),0),image);
        };
        projectTexture(p,terrain);
        if(!night || lights.isNull())return;
        // The HDMI graphics view paints directly into a larger native window.
        // Sample night lights and twilight at its device scale as well.
        double density=qBound(1.,p.deviceTransform().m11(),3.);
        int dw=qRound(width()*density),dh=qRound(height()*density);
        QImage dusk(dw,dh,QImage::Format_ARGB32_Premultiplied);
        dusk.fill(Qt::transparent);
        QPainter shade(&dusk);
        shade.scale(double(dw)/width(),double(dh)/height());
        projectTexture(shade,lights);
        shade.end();
        auto now=timeCursor?QDateTime::fromSecsSinceEpoch(timeCursor,Qt::UTC):QDateTime::currentDateTimeUtc();
        double dec=.4091*qSin(2*M_PI*(now.date().dayOfYear()-81)/365.24);
        double noon=180-now.time().msecsSinceStartOfDay()/240000.;
        QVector<double> longitude(dw);
        for(int x=0;x<dw;++x)
            longitude[x]=qCos(qDegreesToRadians(((x+.5)/dw-origin.x()/width())*360/scale-180-noon))*qCos(dec);
        for(int y=0;y<dh;++y){
            double lat=qDegreesToRadians(90.-180.*((y+.5)/dh-origin.y()/height())/scale);
            double a=qSin(dec)*qSin(lat),b=qCos(lat);
            auto line=reinterpret_cast<QRgb*>(dusk.scanLine(y));
            for(int x=0;x<dw;++x){
                double sun=a+b*longitude[x];
                if(sun>=.05)line[x]=0;
                else if(sun>-.16){
                    double t=(.05-sun)/.21;
                    line[x]=qPremultiply((line[x]&0xffffffu)|(quint32(255*t*t*(3-2*t))<<24));
                }
                // Keep the horizon visible even where both textures show dark ocean.
                double delta=qAbs(sun);
                double feather=(greyline?.19:.11)/scale;
                if(delta<feather){
                    double strength=1-delta/feather;
                    int opacity=qRound(94*strength*strength+125*qMax(0.,1-delta*height()*scale/4.5));
                    QRgb prev=line[x];
                    int keep=255-opacity;
                    line[x]=qRgba(opacity+qRed(prev)*keep/255,(201*opacity+qGreen(prev)*keep)/255,
                        (106*opacity+qBlue(prev)*keep)/255,opacity+qAlpha(prev)*keep/255);
                }
            }
        }
        p.drawImage(rect(),dusk);
    }
    double scale=1.;
    QPointF origin,anchor;
    bool dragging=false;
    double wrap(double x)const {
        const double span=width()*scale;
        return x-span*qFloor(x/span);
    }
    void constrain() {
        origin.setX(-wrap(-origin.x()));
        origin.setY(qBound(height()*(1.-scale),origin.y(),0.));
        update();
    }
    void wheelEvent(QWheelEvent *e) override {
        double steps=e->angleDelta().y()/120.;
        if(!steps)steps=e->pixelDelta().y()/100.;
        zoom(qPow(1.5,steps),e->position());
        e->accept();
    }
    void mousePressEvent(QMouseEvent *e) override {
        if(e->button()!=Qt::LeftButton)return;
        gesture.start();
        dragging=true;
        moved=false;
        pressed=e->pos();
        anchor=e->localPos()-origin;
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if(!dragging || !(e->buttons()&Qt::LeftButton))return;
        if(!moved && (e->pos()-pressed).manhattanLength()<7)return;
        moved=true;
        if(advance && scale==1.)return;
        info->hide();
        origin=e->localPos()-anchor;
        constrain();
        e->accept();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        auto delta=e->pos()-pressed;
        if(dragging && e->button()==Qt::LeftButton){
            if(advance && scale==1. && qAbs(delta.x())>50 && qAbs(delta.x())>qAbs(delta.y()))
                advance(delta.x()<0?1:-1);
            else if(!moved && delta.manhattanLength()<7){
                bool blank=advance && info->isHidden();
                if(blank)for(auto &t:targets)if(t.label.contains(e->pos()) || QLineF(t.center,e->pos()).length()<20){blank=false;break;}
                if(advance && gesture.elapsed()>=600)advance(0);
                else if(blank && !predictionMap)advance(1);
                else selectAt(e->pos());
            }
        }
        dragging=false;
    }
    void hideEvent(QHideEvent *) override {dragging=false;info->hide();}
    QPointF project(QPointF p) const {
        return {(p.x()+180)*width()/360.,(90-p.y())*height()/180.};
    }
    QPainterPath routePath(QPointF a,QPointF end,bool longArc)const {
        double d=angle(a,end);
        if(d<1e-7 || qAbs(qSin(d))<1e-7)return {};
        // Use a signed rotation for the long way around. Its sine must keep
        // the same sign as the short arc or the interpolated points are antipodes.
        if(longArc)d-=2*M_PI;
        QPointF last=project(a);
        QPainterPath route(last);
        const int segments=qBound(32,qCeil(60*qAbs(d)*qSqrt(scale)),720);
        for(int i=1;i<=segments;i++) {
            double t=i/double(segments);
            auto component=[&](double u,double v){return u*qSin((1-t)*d)+v*qSin(t*d);};
            double lat=qDegreesToRadians(a.y()),lon=qDegreesToRadians(a.x());
            double lat2=qDegreesToRadians(end.y()),lon2=qDegreesToRadians(end.x());
            double x=component(qCos(lat)*qCos(lon),qCos(lat2)*qCos(lon2));
            double y=component(qCos(lat)*qSin(lon),qCos(lat2)*qSin(lon2));
            double z=component(qSin(lat),qSin(lat2));
            QPointF here=project({qRadiansToDegrees(qAtan2(y,x)),qRadiansToDegrees(qAtan2(z,qSqrt(x*x+y*y)))});
            if(qAbs(here.x()-last.x())>width()/2) {
                double shift=here.x()<last.x()?width():-width();
                route.lineTo(here+QPointF(shift,0));
                last-=QPointF(shift,0);
                route.moveTo(last);
            }
            route.lineTo(here);
            last=here;
        }
        return route;
    }
    void drawRoute(QPainter &p,QPointF a,QPointF end,bool longArc=false) {
        auto route=routePath(a,end,longArc);
        p.drawPath(route);
        if(origin.x()+width()*scale<width()){
            p.save();
            p.translate(width(),0);
            p.drawPath(route);
            p.restore();
        }
    }
#include "geolayers.h"
public:
    QString hfLegend;
    QStringList hfLegendBands;
    bool predictionMap=false,hfCompare=false,planPath=false,planLong=false;
    QPointF planEnd;
    QVector<QPointF> hfWarn;
    void onAnalyze(std::function<void(QPointF,QString)> fn){info->analyze=fn;}
    std::function<void(QPainter&)> drawLegend;
    QElapsedTimer gesture;
    std::function<void(int)> advance;
    bool viewingDetail()const{return !info->isHidden() || dragging;}
    struct Prediction {QPointF end;int hops;QColor color;QString name;QJsonObject data;};
    QVector<Prediction> predictions;
    bool combine=false,idleMap=false,greyline=false;
    QJsonArray sites;
    QJsonObject regional;
    int skip=-1,observed=0;
    QVector<double> firstReturn;
    void setBand(int dial){
        int far=0;
        skip=-1;firstReturn.clear();
        auto now=QDateTime::currentSecsSinceEpoch();
        if(dial && reports.located){
            for(auto &r:reports.paths)for(auto v:r.spots){
                auto s=v.toObject();
                auto offset=s["freq"].toVariant().toLongLong()-dial;
                auto age=now-s["epoch"].toVariant().toLongLong();
                if(wsprOffset(offset) && age>=0 && age<86400){
                    far=qMax(far,qRound(6371*angle(reports.home,r.remote)));break;
                }
            }
        }
        if(far!=observed){observed=far;update();}
    }
    void halo(QPainter &p){
        if(!reports.located)return;
        const double lat=qDegreesToRadians(reports.home.y()),lon=reports.home.x();
        const double c=qCos(lat),s=qSin(lat);
        auto ring=[&](int km,QColor color,bool dashed=false){
            if(!km || (km<0 && firstReturn.size()!=360))return;
            QPainterPath line;
            QPointF last;
            bool start=true;
            for(int i=0;i<=360;++i){
                double distance=km<0?firstReturn[i%360]:km;
                if(distance<=0){start=true;continue;}
                double u=qSin(distance/6371.),v=qCos(distance/6371.);
                double b=qDegreesToRadians(double(i)),y=qAsin(qBound(-1.,s*v+c*u*qCos(b),1.));
                double x=lon+qRadiansToDegrees(qAtan2(qSin(b)*u*c,v-s*qSin(y)));
                QPointF pos=screenPoint({x,qRadiansToDegrees(y)});
                if(start || qAbs(pos.x()-last.x())>width()*scale/2)line.moveTo(pos);
                else line.lineTo(pos);
                last=pos;start=false;
            }
            for(auto w:{12.,6.,1.35}){
                color.setAlpha(hdmiScale?(w==12?14:w==6?28:180):(w==12?23:w==6?52:230));
                p.setPen(QPen(color,hdmiScale?w*.78*hdmiScale:w,dashed && w<2?Qt::DashLine:Qt::SolidLine));
                p.drawPath(line);
            }
        };
        if(rings)for(int i=1;i<=4;++i)ring(qRound(i*(miles?1609.344:1000)),QColor("#97b9dd"),true);
        if(ionosphere && skip>=0){
            ring(3000,QColor("#77f3e5"),true);
            ring(-1,QColor("#77f3e5"));
        }
        if(ionosphere)ring(observed,QColor("#ffbd45"));
    }
    void showRecent(const QJsonObject &dials){
        QVector<MapItem> recent;
        QHash<QString,int> counts;
        auto now=QDateTime::currentSecsSinceEpoch();
        for(auto &r:reports.paths)if(!r.tx)for(auto v:r.spots){
            auto spot=v.toObject();
            auto age=now-spot["epoch"].toVariant().toLongLong();
            if(age<0 || age>=1800)continue;
            QString band;
            for(auto i=dials.begin();i!=dials.end();++i){
                auto offset=spot["freq"].toVariant().toLongLong()-i.value().toInt();
                if(wsprOffset(offset)){band=i.key()+" m";break;}
            }
            counts[band]++;
            recent.append(MapItem{r.remote,r.call,band,spot,false,6371*angle(reports.home,r.remote)});
        }
        std::stable_sort(recent.begin(),recent.end(),[](const MapItem &a,const MapItem &b){
            return a.data["epoch"].toDouble()>b.data["epoch"].toDouble();
        });
        for(auto &s:recent){
            int n=counts[s.source];
            auto minutes=(now-s.data["epoch"].toVariant().toLongLong())/60;
            s.source=QString("%1 · %2 %3 · %4 min ago").arg(s.source).arg(n).arg(n==1?"spot":"spots").arg(minutes);
        }
        if(!recent.isEmpty()){
            zoom(0);
            info->open(recent,screenPoint(recent.first().pos).x());
        }
    }
    void setIonosphere(bool on){ionosphere=on;info->hide();targets.clear();update();}
    bool showingMuf()const{return ionosphere;}
    void zoom(double factor,QPointF focus) {
        info->hide();
        double next=qBound(1.,scale*factor,16.);
        origin=focus-(focus-origin)*(next/scale);
        if(factor==0)origin=QPointF();
        scale=next;
        dragging=false;
        constrain();
    }
    void zoom(double factor){zoom(factor,QPointF(width()/2.,height()/2.));}
    QPointF screenPoint(QPointF pos)const {
        const auto p=origin+scale*project(pos);
        return {wrap(p.x()),p.y()};
    }
    Reports reports;
    bool night=false;
    explicit SpotMap(QWidget *parent,int h=456):QWidget(parent) {
        setFixedSize(960,h);
        info=new MapInfo(this);
        static const short points[]={
#include "land.inc"
        };
        for(auto i=points;i<points+sizeof(points)/sizeof(*points);) {
            int count=*i++;
            QPolygonF polygon;
            for(int j=0;j<count;j++,i+=2) polygon<<project({i[0]/100.,i[1]/100.});
            land.addPolygon(polygon);
        }
    }
    void paintEvent(QPaintEvent *) override {
        if(!loaded){
            terrain=texture("day.jpg");
            if(night)lights=texture("night.jpg");
            loaded=true;
        }
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(),QColor("#081f33"));
        if(!terrain.isNull()){
            paintEarth(p);
        }else{
        p.save();
        p.translate(origin);
        p.scale(scale,scale);
        p.fillPath(land,QColor("#345066"));
        p.setPen(QPen(QColor("#7392a9"),0));
        p.drawPath(land);
        if(origin.x()+width()*scale<width()){
            p.translate(width(),0);
            p.fillPath(land,QColor("#345066"));
            p.drawPath(land);
        }
        p.restore();
        }
        p.save();
        p.translate(origin);
        p.scale(scale,scale);
        p.setPen(QPen(QColor(160,200,225,maiden?0:32),0));
        for(int i=0;i<24;i++) p.drawLine(i*width()/12,0,i*width()/12,height());
        for(int i=1;i<6;i++) p.drawLine(0,i*height()/6,width()*2,i*height()/6);
        const QColor rx("#6fe2c0"),tx("#ffcb52");
        p.restore();
        // Supersample thin routes. Composite each direction once to cap
        // brightness where many bearings converge near the station.
        info->home=reports.home;info->miles=miles;
        if(atlas)ground(p);
        if(focusEvent)paintEventContext(p);
        if(planPath && reports.located){
            p.save();p.translate(origin);p.scale(scale,scale);
            p.setPen(QPen(QColor("#ffd464"),1.7/scale));p.setBrush(Qt::NoBrush);
            drawRoute(p,reports.home,planEnd,planLong);p.restore();
            p.save();p.setPen(QPen(Qt::white,2));p.setBrush(QColor("#ffa643"));p.drawEllipse(screenPoint(planEnd),6,6);p.restore();
        }
        if(reports.located && !predictions.isEmpty()){
            p.save();p.translate(origin);p.scale(scale,scale);
            for(const auto &r:predictions){
                p.setPen(QPen(r.color,1.25/scale,Qt::SolidLine,Qt::RoundCap));
                p.setBrush(Qt::NoBrush);drawRoute(p,reports.home,r.end);
            }
            p.restore();
            p.save();
            for(const auto &r:predictions){
                auto pos=screenPoint(r.end);
                p.setPen(QPen(QColor("#07121e"),1));p.setBrush(r.color);p.drawEllipse(pos,4,4);
            }
            p.restore();
        }
        if((combine || (!ionosphere && !solarOnly)) && !heat && !reports.paths.isEmpty()){
            int samples=hdmiScale && width()>2400?1:2;
            QImage layer(size()*samples,QImage::Format_ARGB32_Premultiplied);
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            for(bool outbound:{false,true}){
                layer.fill(Qt::transparent);
                QPainter lines(&layer);
                lines.setRenderHint(QPainter::Antialiasing);
                lines.scale(samples,samples);lines.translate(origin);lines.scale(scale,scale);
                QPen pen(combine?QColor(Qt::white):outbound?tx:rx,(focusEvent?1.35:outbound?.85:1.)*qMax(1.,hdmiScale)/scale,Qt::SolidLine,Qt::FlatCap,Qt::RoundJoin);
                if(outbound)pen.setDashPattern({6.,4.});
                lines.setPen(pen);
                auto clock=timeCursor?timeCursor:QDateTime::currentSecsSinceEpoch();
                for(auto &r:reports.paths)if(r.tx==outbound){
                    qint64 age=clock-r.spots.first().toObject()["epoch"].toVariant().toLongLong();
                    if(hfCompare){pen.setColor(r.regional?QColor(Qt::white):outbound?tx:rx);lines.setPen(pen);}
                    lines.setOpacity(atlas && !focusEvent?qBound(.24,1.-age/90000.,1.):1.);
                    drawRoute(lines,r.nearPoint,r.remote);
                }
                lines.end();
                p.setOpacity(focusEvent?1.:outbound?.72:.84);
                p.drawImage(rect(),layer);
            }
            p.restore();
        }
        targets.clear();
        for(const auto &r:predictions){
            auto pos=screenPoint(r.end).toPoint();
            if(rect().contains(pos))targets.append(Target{pos,QRect(),{MapItem{r.end,r.name,
                "F2 estimate   ·   Short path",r.data,false,angle(reports.home,r.end)*6371}}});
        }
        if(ionosphere || rings){p.setBrush(Qt::NoBrush);halo(p);}
        QFont f=font(); f.setPixelSize(hdmiScale?qRound(16*hdmiScale):17); f.setBold(true); p.setFont(f);
        QRegion used=reserved;
        QHash<QString,int> markers;
        auto reserve=[&](QPointF pos){
            auto center=screenPoint(pos).toPoint();
            if(rect().contains(center))used+=QRect(center-QPoint(6,6),QSize(13,13));
        };
        if(reports.located)reserve(reports.home);
        const auto now=QDateTime::currentSecsSinceEpoch();
        QVector<MapItem> readings;
        if(ionosphere){
            for(auto v:sites){
                auto s=v.toObject();
                if(now-s["epoch"].toDouble()>3600)continue;
                QPointF pos(s["lon"].toDouble(),s["lat"].toDouble());
                reserve(pos);
                readings.append(MapItem{pos,s["code"].toString(),"Ionosonde   ·   KC2G",s,true,s["km"].toDouble()});
            }
        }
        if(!ionosphere || (hdmiScale && combine))for(auto &r:reports.paths)reserve(r.remote);
        if(hdmiScale)for(auto &r:predictions)reserve(r.end);
        QRect homeBox;
        auto point=[&](QPointF pos,QString text,QColor color,QVector<MapItem> items){
            auto center=screenPoint(pos).toPoint();
            if(!rect().contains(center))return;
            if(atlas && !ionosphere && !items.isEmpty()){
                // Keep distinct paths, but let one callsign hit target page
                // through all receivers reporting that same endpoint.
                auto key=text+"@"+QString::number(center.x())+","+QString::number(center.y());
                if(markers.contains(key)){
                    targets[markers.value(key)].records+=items;
                    return;
                }
                markers.insert(key,targets.size());
            }
            if(!items.isEmpty())targets.append(Target{center,QRect(),items});
            bool home=items.isEmpty();
            if(hdmiScale && !home && reports.located && QLineF(center,screenPoint(reports.home)).length()<7*hdmiScale)return;
            p.setPen(QPen(Qt::black,hdmiScale?.9:1.2));
            p.setBrush(color);
            double radius=hdmiScale?(home?5.:ionosphere?3.:2.5)*hdmiScale:(home?5:ionosphere?4:3);
            if(!hdmiScale)p.drawEllipse(center,int(radius),int(radius));
            else if(homeBox.isEmpty() || !homeBox.adjusted(-3,-3,3,3).contains(center))p.drawEllipse(QPointF(center),radius,radius);
            int w=p.fontMetrics().horizontalAdvance(text)+(hdmiScale?8:12);
            if(w>width()) return;
            int h=hdmiScale?p.fontMetrics().height()+2:24;
            int gap=hdmiScale?qMax(8,qRound(8*hdmiScale)):8;
            QVector<QPoint> offsets{{-w/2,-h-gap},{-w/2,gap},{gap+1,-h/2},{-w-gap-1,-h/2}};
            if(hdmiScale && home)offsets.append(QPoint(-w/2,-h-gap));
            for(int i=0;i<offsets.size();++i){
                auto delta=offsets[i];
                QRect box(qBound(0,center.x()+delta.x(),width()-w),center.y()+delta.y(),w,h);
                if(!rect().contains(box) || (i<4?used:reserved).intersects(box)) continue;
                if(!items.isEmpty())targets.last().label=box;
                if(hdmiScale && home)homeBox=box;
                used+=hdmiScale?box.adjusted(-2,-2,2,2):box;
                p.fillRect(box,hdmiScale?QColor(4,12,22,156):QColor("#07121e"));
                if(hdmiScale){
                    p.setPen(QColor(0,0,0,205));p.drawText(box.translated(1,1),Qt::AlignCenter,text);
                }
                p.setPen(color);
                p.drawText(box,Qt::AlignCenter,text);
                break;
            }
        };
        if(reports.located)point(reports.home,"QTH",Qt::white,{});
        if(ionosphere){
            for(auto &s:readings){
                double mhz=s.data["mhz"].toDouble();
                auto color=mhz<10?QColor("#83c9ff"):mhz<20?rx:mhz<30?tx:QColor("#ff9680");
                point(s.pos,QString::number(mhz,'f',1),color,{s});
            }
        }
        if(combine || (!solarOnly && !ionosphere))for(auto &r:reports.paths){
            if(!rect().contains(screenPoint(r.remote).toPoint()))continue;
            QVector<MapItem> items;
            double km=6371*angle(reports.home,r.remote);
            for(auto v:r.spots){
                auto o=v.toObject();
                QString src=r.regional?QString("Regional   %1 → %2").arg(o["tx_sign"].toString(),o["rx_sign"].toString()):
                    r.tx?"WSPR TX   ·   Heard me":"WSPR RX   ·   Heard here";
                items.append(MapItem{r.remote,r.call,src,o,false,km});
            }
            if(heat){targets.append(Target{screenPoint(r.remote).toPoint(),QRect(),items});continue;}
            if(atlas && !timeCursor && now-items.first().data["epoch"].toDouble()<150){
                p.setBrush(QColor(255,255,255,65));p.setPen(Qt::NoPen);p.drawEllipse(screenPoint(r.remote),7,7);
            }
            point(r.remote,r.call,combine?QColor(Qt::white):r.regional && !focusEvent?QColor("#b1bcff"):r.tx?tx:rx,items);
        }
        if(atlas)geography(p,used);
        if(!hfWarn.isEmpty()){
            p.save();p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor("#ff9777"),1.3));
            for(auto &end:hfWarn)p.drawEllipse(screenPoint(end),8,8);
            p.restore();
        }
        if(!hfLegend.isEmpty() && drawLegend)drawLegend(p);
        if(!info->isHidden()){
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(Qt::white,2));
            p.drawEllipse(screenPoint(info->selected()),9,9);
        }
        if(!idleMap && !hfCompare && !solarOnly && (ionosphere?(readings.isEmpty() && !observed && skip<0 && overlay.isNull()):reports.paths.isEmpty())){
            QRect box(204,height()-76,552,44);
            p.fillRect(box,QColor("#07121e"));
            p.setPen(Qt::white);
            p.drawText(box,Qt::AlignCenter,ionosphere?"No fresh MUF readings available":
                       reports.located?"No mapped WSPR reports":"Enter a valid station grid");
        }
    }
};
}
