/* vtime.c: how long do single VDI calls take? */
#include <stdio.h>
#include <string.h>
#include <gem.h>
#include <mint/osbind.h>
static long hz(void){return *(volatile long*)0x4ba;}
static FILE *f; static short h, in[11], out[57], clip[4]={10,50,640,430}, pts[260]; static short buf[40000]; static MFDB scr, mem;
#define T(name,n,call) { long a_=Supexec(hz),b_,i_,m_=n; for(;;){ for(i_=0;i_<m_;i_++){call;} vq_color(h,1,0,pts+200); b_=Supexec(hz)-a_; if(b_>=60)break; m_*=4; a_=Supexec(hz);} fprintf(f,"%-26s %7.2f us\n",name,b_*5000.0/m_); fflush(f);}
static short udf=0;
int main(void)
{
    short i,d; f=fopen("C:\\VTIME.TXT","w"); appl_init(); h=graf_handle(&d,&d,&d,&d);
    for(i=0;i<10;i++)in[i]=1; in[10]=2; {short w=wind_create(NAME|MOVER,0,20,660,420); wind_set(w,WF_NAME,0,0,0,0); wind_open(w,0,20,660,420); {short m[8],x; for(i=0;i<20;i++) evnt_multi(MU_MESAG|MU_TIMER,0,0,0,0,0,0,0,0,0,0,0,0,0,m,20,&x,&x,&x,&x,&x,&x);} } v_opnvwk(in,&h,out); vs_clip(h,1,clip); v_hide_c(h); wind_update(BEG_UPDATE);
    mem.fd_addr=buf; mem.fd_w=64; mem.fd_h=64; mem.fd_wdwidth=4; mem.fd_nplanes=32; mem.fd_stand=0;
    for(i=0;i<128;i++){pts[2*i]=30+(i*37)%500;pts[2*i+1]=50+(i*71)%300;}
    T("vq_color (an empty call)",2000,vq_color(h,1,0,pts+200))
    T("vswr_mode",2000,vswr_mode(h,1))
    T("vsf_color",2000,vsf_color(h,2))
    T("vsf_interior",2000,vsf_interior(h,1))
    T("vst_color",2000,vst_color(h,1))
    T("vst_effects",2000,vst_effects(h,0))
    T("vst_alignment",2000,vst_alignment(h,0,5,&d,&d))
    T("vst_height",1000,vst_height(h,13,&d,&d,&d,&d))
    T("vst_point",1000,vst_point(h,10,&d,&d,&d,&d))
    T("vsl_color",2000,vsl_color(h,1))
    T("vs_clip",2000,vs_clip(h,1,clip))
    T("vqt_extent 20",1000,vqt_extent(h,"Twenty letters, okay",pts+200))
    T("vqt_width",1000,vqt_width(h,'A',&d,&d,&d))
    T("vqt_attributes",1000,vqt_attributes(h,in))
    T("vsf_udpat",1000,vsf_udpat(h,buf,1))
    { short r[4]={100,100,109,109}, b[4]={50,60,449,359}; vsf_interior(h,1); T("vr_recfl 10x10 solid",1000,vr_recfl(h,r)) T("vr_recfl 400x300 solid",100,vr_recfl(h,b)) T("v_bar 10x10",1000,v_bar(h,r))
      vsf_interior(h,2); vsf_style(h,4); T("vr_recfl 10x10 pattern",1000,vr_recfl(h,r)) T("v_rbox 10x10",500,v_rbox(h,r)) T("v_rfbox 60x40",500,({short q[4]={100,100,160,140};v_rfbox(h,q);})) vsf_interior(h,1);}
    { short l[4]={100,100,140,100}, k[4]={100,100,140,130}; T("v_pline horizontal 40",1000,v_pline(h,2,l)) T("v_pline sloping 40",1000,v_pline(h,2,k)) T("v_pline 128 points",100,v_pline(h,128,pts)) vsl_width(h,5); T("v_pline wide",100,v_pline(h,2,k)) vsl_width(h,1);}
    T("v_gtext 1",1000,v_gtext(h,100,100,"A")) T("v_gtext 20",500,v_gtext(h,100,100,"Twenty letters, okay"))
    T("v_gtext 20, at x+3",500,v_gtext(h,103,100,"Twenty letters, okay"))
    vst_effects(h,1); T("v_gtext 20 bold",200,v_gtext(h,100,100,"Twenty letters, okay")) vst_effects(h,0);
    vst_height(h,26,&d,&d,&d,&d); T("v_gtext 20 large",200,v_gtext(h,100,100,"Twenty letters, okay")) vst_height(h,13,&d,&d,&d,&d);
    T("v_circle 30",100,v_circle(h,200,200,30)) T("v_ellarc",100,v_ellarc(h,200,200,30,20,0,900)) T("v_pieslice",100,v_pieslice(h,200,200,30,0,900))
    T("v_fillarea 4",200,v_fillarea(h,4,pts)) T("v_fillarea 50",50,v_fillarea(h,50,pts)) T("v_pmarker 10",200,v_pmarker(h,10,pts))
    { short c[8]={0,0,15,15,100,100,115,115}, g[8]={100,100,163,163,0,0,63,63}, s[8]={100,100,163,163,200,100,263,163}, t[2]={1,0}, pel,ix; MFDB m1=mem; m1.fd_nplanes=1;
      T("vro_cpyfm 16x16 screen",1000,({short q[8]={100,100,115,115,200,100,215,115};vro_cpyfm(h,3,q,&scr,&scr);})) T("vro_cpyfm 64x64 screen",500,vro_cpyfm(h,3,s,&scr,&scr)) T("vro_cpyfm 64x64 to mem",500,vro_cpyfm(h,3,g,&scr,&mem))
      T("vrt_cpyfm 16x16",1000,vrt_cpyfm(h,2,c,&m1,&scr,t)) T("v_get_pixel",1000,v_get_pixel(h,100,100,&pel,&ix)) }
    wind_update(END_UPDATE); v_show_c(h,1); v_clsvwk(h); appl_exit(); fprintf(f,"done\n"); fclose(f); return 0;
}
