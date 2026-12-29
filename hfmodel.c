/* Process-private adapter to ITU-R Study Group 3's P.533 and P.372.
 * One worker owns all paths. No calls into Qt, CAT, or audio. */
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "Common.h"
#include "P533.h"
static struct PathData path;
static int loaded=-1;
static double elevation[2][92], *broadside[2][361], **cuts[2], lastFreq, lastHeight=-1;
static char dir[256];

/* Resonant horizontal half-wave, broadside. Direct and reflected fields
 * over average ground (epsilon_r 13, conductivity 5 mS/m). The azimuth
 * slices alias one another because we aim independently for every path. */
static void dipole(double *g, double feet, double mhz) {
    for(int e=0;e<=90;e++) {
        double s=sin(e*D2R), real=12+s*s, imag=-60*(299.792458/mhz)*.005;
        double a=sqrt((hypot(real,imag)+real)/2), b=imag/(2*a);
        double den=(s+a)*(s+a)+b*b;
        double r=(s*s-a*a-b*b)/den, i=-2*s*b/den;
        double phase=4*PI*feet*.3048*mhz*s/299.792458;
        double power=1+r*r+i*i+2*(r*cos(phase)+i*sin(phase));
        g[e]=feet==0?0:2.15+10*log10(fmax(power,1e-6));
    }
    g[91]=g[90];
}

int start(const char *base) {
    if(strlen(base)>210 || loaded!=-1)return -1;
    strcpy(dir,base);
    if(AllocatePathMemory(&path)!=RTN_ALLOCATEP533OK ||
       ReadP1239(&path,dir)!=RTN_READP1239OK)return -2;
    for(int a=0;a<2;a++){
        struct Antenna *ant=a?&path.A_rx:&path.A_tx;
        for(int i=0;i<=360;i++)broadside[a][i]=elevation[a];
        cuts[a]=broadside[a];
        ant->pattern=&cuts[a]; ant->freqn=1; ant->freqs=&path.frequency;
    }
    loaded=0;
    return 0;
}

int setup(int year,int month,int hour,int ssn,int noise,int arc,double lat,double lon,
          double watts,double feet,double mhz,double bw,double snr) {
    if(loaded<0 || month<1 || month>12 || hour<0 || hour>23 || watts<=0 ||
        mhz<1.6 || mhz>30 || noise<0 || noise>3 || arc<0 || arc>1)return -3;
    if(loaded!=month){
        if(ReadIonParametersBin(month-1,path.foF2,path.M3kF2,dir,TRUE)!=RTN_READIONPARAOK ||
           ReadFamDud(&path.noiseP,dir,month-1)!=RTN_READFAMDUDOK)return -4;
        loaded=month;
    }
    path.year=year; path.month=month-1; path.hour=(hour+23)%24;
    path.SSN=ssn; path.noiseP.ManMadeNoise=noise; path.SorL=arc;
    path.L_tx.lat=lat*D2R; path.L_tx.lng=lon*D2R;
    path.txpower=10*log10(watts/1000); path.frequency=mhz;
    /* SNR-only basic reliability, including weak-signal threshold estimates. */
    path.Modulation=ANALOG; path.BW=bw; path.SNRr=snr; path.SNRXXp=90;
    if(lastFreq!=mhz || lastHeight!=feet) {
        dipole(elevation[0],feet,mhz);
        dipole(elevation[1],feet?35:0,mhz);
        lastFreq=mhz; lastHeight=feet;
    }
    return 0;
}

/* Outputs per destination: BCR %, SNR dB, dBm, basic and operational
 * MUF MHz, reference atmospheric and aggregate noise. */
int predict(int n,const double *points,float *out) {
    if(loaded<=0 || n<1 || n>20000)return -5;
    for(int i=0;i<n;i++,out+=7,points+=2){
        path.L_rx.lat=points[0]*D2R; path.L_rx.lng=points[1]*D2R;
        double c=sin(path.L_tx.lat)*sin(path.L_rx.lat)+cos(path.L_tx.lat)*cos(path.L_rx.lat)*cos(path.L_tx.lng-path.L_rx.lng);
        if(fabs(c)>.99999999 || fabs(points[0])>=90){out[0]=-1;continue;}
        int rc=P533(&path);
        if(rc!=RTN_P533OK)return rc;
        out[0]=path.BCR; out[1]=path.SNR; out[2]=path.Pr+30;
        out[3]=path.BMUF; out[4]=path.OPMUF;
        out[5]=path.noiseP.FaA; out[6]=path.noiseP.FamT;
        if(!isfinite(out[0]) || !isfinite(out[1]) || !isfinite(out[2]) ||
           path.Pr<=-300 || out[0]<0 || out[0]>100)out[0]=-1;
    }
    return 0;
}
