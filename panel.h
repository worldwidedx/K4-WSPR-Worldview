#pragma once
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QTimer>
#include <functional>
#include <QFile>
#include "spotmap.h"

namespace wspr {
class Panel final : public QWidget {
    QWidget *mainPage, *keys;
    QLabel *clock, *status, *entry;
    QPushButton *call, *grid, *field = nullptr, *band, *power, *tone, *run;
    QLabel *cells[8][9];
    QWidget *mapPage;
    SpotMap *map;
    QProcess worker;
    QTimer timer;
    QStringList bands{"160","80","40","30","20","17","15","12","10","6"};
    int index = 4, dbm = 37, hz = 1500;

    QLabel *label(QWidget *page, QRect rect, QString text, int size, QString color="#e6eef5") {
        auto l = new QLabel(text,page);
        l->setGeometry(rect);
        l->setAlignment(Qt::AlignVCenter|Qt::AlignLeft);
        l->setTextFormat(Qt::PlainText);
        l->setStyleSheet(QString("color:%1;font-size:%2px;font-weight:bold").arg(color).arg(size));
        return l;
    }
    QPushButton *button(QWidget *page, QRect rect, QString text, std::function<void()> action) {
        auto b = new QPushButton(text,page);
        b->setGeometry(rect);
        connect(b,&QPushButton::clicked,this,action);
        return b;
    }
    void edit(QPushButton *b) {
        field = b;
        entry->setText("");
        mainPage->hide();
        keys->show();
    }
    void finish(bool save) {
        if (save && !entry->text().isEmpty()) field->setText(entry->text());
        keys->hide();
        mainPage->show();
    }
    void message(QString s) {
        status->setText(status->fontMetrics().elidedText(s,Qt::ElideRight,status->width()));
        run->setEnabled(worker.state()==QProcess::NotRunning);
    }
    void testSignal() {
        if (worker.state()!=QProcess::NotRunning) return;
        auto root = qEnvironmentVariable("K4_WSPR_HOME","/opt/k4-wspr");
        message("Encoding beacon and decoding WAV...");
        run->setEnabled(false);
        worker.start("python3", {root+"/wspr.py",call->text(),grid->text(),QString::number(dbm),
                     QString::number(hz),bands[index],"--directory",QDir::homePath()+"/.k4-wspr/bench",
                     "--decoder",qEnvironmentVariable("K4_WSPRD",root+"/wsprd")});
    }
public:
    void display(const QJsonArray &rows) {
        const int cols[] = {1,2,3,4,5,6,7,8};
        for (int r=0;r<8;r++) {
            auto row = rows.at(r).toArray();
            for (int c=0;c<9;c++) {
                auto v = row.at(c==8 ? 7 : cols[c]);
                QString s = v.isUndefined() ? "" : c==3 ? QString::number(v.toDouble(),'f',6)
                                                        : c==2 ? QString::number(v.toDouble(),'f',1)
                                                        : v.toVariant().toString();
                if(c==8) {
                    QPointF home,remote;
                    s=location(grid->text(),home) && location(s,remote) ?
                        QString::number(qRound(angle(home,remote)*6371)) : QString();
                }
                if (c==0 && s.size()==4) s.insert(2,":");
                auto l = cells[r][c];
                l->setText(l->fontMetrics().elidedText(s,Qt::ElideRight,l->width()));
            }
        }
    }
    explicit Panel(QWidget *parent) : QWidget(parent) {
        setFixedSize(1024,600);
        setObjectName("WsprPanel");
        setAttribute(Qt::WA_StyledBackground);
        setStyleSheet("#WsprPanel {background:#07121e} QPushButton {background:#172f43;"
                      "color:white;border:1px solid #45647a;border-radius:6px;font:bold 21px 'DejaVu Sans'}"
                      "QPushButton#run {background:#ffcb52;color:#0a1823} QPushButton:pressed {background:#34759b}");
        mainPage=new QWidget(this);
        keys=new QWidget(this);
        mapPage=new QWidget(this);
        for (auto p:{mainPage,keys,mapPage}) p->setGeometry(rect());
        keys->hide();
        mapPage->hide();
        map=new SpotMap(mapPage);
        map->setObjectName("spotMap");
        map->move(32,110);
        button(mapPage,{32,42,108,52},"Back",[this]{mapPage->hide();mainPage->show();});
        label(mapPage,{159,42,178,52},"WSPR MAP",24);
        label(mapPage,{351,42,300,52},"RX   Stations I heard",21,"#6fe2c0");
        label(mapPage,{654,42,338,52},"TX   Stations that heard me",21,"#ffcb52");
        button(mainPage,{602,42,122,52},"Map",[this]{
            QFile file(qEnvironmentVariable("K4_WSPR_REPORTS",QDir::homePath()+"/.k4-wspr/reports.json"));
            QJsonArray rows;
            if(file.open(QIODevice::ReadOnly)) rows=QJsonDocument::fromJson(file.readAll()).array();
            map->reports.load(call->text(),grid->text(),rows);
            mainPage->hide();
            mapPage->show();
            map->update();
        });
        button(mainPage,{32,42,108,52},"Back",[this]{hide();});
        label(mainPage,{164,42,220,52},"K4 WSPR",32);
        label(mainPage,{354,42,238,52},"BENCH   /   RF OFF",21,"#ffcb52");
        clock=label(mainPage,{753,42,239,52},"",26,"#77dffb");
        auto tick=[this]{clock->setText(QDateTime::currentDateTimeUtc().toString("HH:mm:ss 'UTC'"));};
        connect(&timer,&QTimer::timeout,this,tick);
        tick();
        timer.start(1000);

        const char *titles[]={"CALLSIGN","GRID","BAND","TX POWER (dBm)","TX FREQ (Hz)"};
        int x[]={32,222,370,500,764,1004};
        for (int i=0;i<5;i++) label(mainPage,{x[i],111,x[i+1]-x[i]-12,28},titles[i],17,"#94b1c9");
        call=button(mainPage,{32,144,178,54},"K1ABC",[this]{edit(call);});
        grid=button(mainPage,{222,144,136,54},"FN42",[this]{edit(grid);});
        band=button(mainPage,{370,144,118,54},"20 m",[this]{
            index=(index+1)%bands.size();
            band->setText(bands[index]+" m");
        });
        power=button(mainPage,{500,144,252,54},"37 dBm",[this]{
            dbm = dbm==50 ? 0 : dbm+(dbm%10==3 ? 4 : 3);
            power->setText(QString::number(dbm)+" dBm");
        });
        tone=button(mainPage,{764,144,228,54},"1500 Hz",[this]{
            hz=hz==1590 ? 1400 : hz+10;
            tone->setText(QString::number(hz)+" Hz");
        });
        int column[]={36,131,207,285,444,530,711,826,906,996};
        const char *headers[]={"UTC","dB","DT","Freq","Drift","Call","Grid","dBm","km"};
        for (int c=0;c<9;c++) {
            int w=column[c+1]-6-column[c];
            label(mainPage,{column[c],218,w,30},headers[c],17,"#94b1c9");
            for (int r=0;r<8;r++)
                cells[r][c]=label(mainPage,{column[c],249+31*r,w,31},"",20,c==5?"#6fe2c0":"#e6eef5");
        }
        status=label(mainPage,{34,510,660,56},"Local audio test only. No transmission or uploads.",19);
        run=button(mainPage,{710,510,282,56},"Test TX / RX",[this]{testSignal();});
        run->setObjectName("run");
        connect(&worker,&QProcess::errorOccurred,this,[this]{message("Could not run Python worker");});
        connect(&worker,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,
                [this](int code,QProcess::ExitStatus exit){
            auto data=QJsonDocument::fromJson(worker.readAllStandardOutput());
            auto err=QString::fromUtf8(worker.readAllStandardError()).trimmed().section('\n',-1);
            if (code || exit!=QProcess::NormalExit || !data.isObject()) {
                message(err.isEmpty() ? "Bench worker failed" : err);
                return;
            }
            display(data["history"].toArray());
            message(data["matched"].toBool() ? "Beacon decoded correctly. Bench history only." :
                                              "No matching decode for this beacon.");
        });

        label(keys,{36,48,316,64},"Station entry",28);
        entry=label(keys,{376,48,396,64},"",32,"#ffcb52");
        button(keys,{802,48,188,64},"Delete",[this]{entry->setText(entry->text().chopped(1));});
        QString chars="1234567890QWERTYUIOPASDFGHJKL ZXCVBNM";
        for(int i=0;i<chars.size();i++) {
            QString ch=chars.mid(i,1);
            if (ch==" ") continue;
            button(keys,{36+96*(i%10),140+86*(i/10),86,74},ch,[this,ch]{
                if(entry->text().size()<(field==grid?4:6)) entry->setText(entry->text()+ch);
            });
        }
        button(keys,{36,502,220,62},"Cancel",[this]{finish(false);});
        button(keys,{770,502,216,62},"Apply",[this]{finish(true);});
    }
};
}
