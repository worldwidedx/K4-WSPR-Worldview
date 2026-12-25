#pragma once
#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QProcess>
#include <QJsonDocument>
#include <QJsonObject>
#include <functional>

namespace wspr {
class Maintenance final:public QWidget {
    QLabel *title,*summary,*detail,*status,*versions;
    QPushButton *cancel,*scan,*confirm;
    bool removal=false;
    QString ticket;
    QProcess *job=nullptr;

    void result(QJsonObject reply){
        ticket=reply["ticket"].toString();
        auto current=reply["current"].toString(),next=reply["version"].toString();
        versions->setText(current.isEmpty()?QString():"Installed   "+current+
                          (next.isEmpty()?QString():"        →        Available   "+next));
        confirm->setEnabled(!ticket.isEmpty());
        scan->setVisible(!removal || ticket.isEmpty());
        status->setText(reply.contains("error")?reply["error"].toString():
                        ticket.isEmpty()?"Check failed. Try again.":
                        removal?"Remove both apps from this K4?":"Signed update verified. Leave the drive connected.");
    }
    void run(bool apply){
        if(job || (apply && ticket.isEmpty()))return;
        QString op=removal?(apply?"remove":"check"):(apply?"upgrade":"scan");
        confirm->setEnabled(false);
        status->setText(apply?(removal?"Removing both apps…":"Installing update…"):
                        removal?"Checking installed files…":"Checking front USB…");
        if(qApp->platformName()=="offscreen"){
            if(!apply)result({{"current","v0.1.0"},{"ticket","fixture"},{"version",removal?"":"v0.1.1"}});
            else result({{"error","Changes disabled in the simulator."}});
            return;
        }
        auto process=job=new QProcess(this);
        cancel->setEnabled(false);scan->setEnabled(false);
        auto done=[this,process,apply](bool ok){
            if(job!=process)return;
            auto reply=QJsonDocument::fromJson(process->readAllStandardOutput()).object();
            job=nullptr;process->deleteLater();
            cancel->setEnabled(true);scan->setEnabled(true);
            if(ok && apply && reply["done"].toBool()){
                status->setText("Complete. Restarting the front display…");
                return;
            }
            result(reply);
        };
        connect(job,&QProcess::errorOccurred,this,[done](QProcess::ProcessError e){
            if(e==QProcess::FailedToStart)done(false);
        });
        connect(job,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,
                [done](int n,QProcess::ExitStatus s){done(n==0 && s==QProcess::NormalExit);});
        QStringList args={"--wait","--quiet","--pipe","--collect","--unit=k4-wspr-maintenance"};
        if(!removal)args<<"--property=PrivateMounts=yes";
        args<<"/usr/bin/python3"<<"-I"<<"-B"<<"/opt/k4-wspr/wspr_admin.py"<<op
            <<QString::number(QCoreApplication::applicationPid());
        if(apply)args<<ticket;
        job->start("/usr/bin/systemd-run",args);
    }
public:
    Maintenance(QWidget *host,std::function<void()> back):QWidget(host){
        setGeometry(host->rect());
        auto label=[this](QRect r,int size,QString color){
            auto w=new QLabel(this);w->setGeometry(r);w->setWordWrap(true);w->setTextFormat(Qt::PlainText);
            w->setStyleSheet(QString("color:%1;font:bold %2px 'DejaVu Sans';background:transparent").arg(color).arg(size));
            return w;
        };
        auto action=[this](QString name,QRect r,std::function<void()> fn){
            auto w=new QPushButton(name,this);w->setGeometry(r);connect(w,&QPushButton::clicked,this,fn);return w;
        };
        title=label({36,40,776,52},24,"#ffce5e");
        cancel=action("Cancel",{850,40,142,50},back);
        label({36,114,950,45},26,"white")->setText("WSPR  +  WorldView");
        versions=label({36,163,950,42},20,"#72e1d9");
        summary=label({36,213,950,75},19,"#e1f0ff");
        detail=label({36,290,950,82},18,"#b0cadb");
        status=label({36,385,950,85},19,"#ffcf75");
        scan=action("Check Again",{36,497,220,60},[this]{run(false);});
        confirm=action("",{628,497,360,60},[this]{run(true);});
    }
    void open(bool uninstall){
        if(job)return;
        removal=uninstall;ticket.clear();versions->clear();
        title->setText(removal?"Setup   /   Uninstall":"Setup   /   Upgrade from front USB");
        summary->setText(removal?"The WSPR / WorldView button and both background services will be removed. Other apps and the shared Fn row will stay in place.":
            "Place K4-WSPR-Install.zip at the top level of a FAT32 drive. Leave it zipped and insert the drive in the front USB port.");
        detail->setText("Saved settings, logins, calibration and history will stay on the K4. Stop WSPR monitoring and stay in receive. The front display will restart.");
        confirm->setText(removal?"Uninstall Both Apps":"Install Upgrade");
        confirm->setStyleSheet(QString("QPushButton:enabled{background:%1;color:white}").arg(removal?"#a32d36":"#12655e"));
        run(false);
    }
};
}
