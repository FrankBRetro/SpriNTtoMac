#include <stdio.h>
#include <string.h>
#include <gem.h>
#include <mint/osbind.h>
static long hz(void){return *(volatile long*)0x4ba;}
static FILE *f; static OBJECT o[40]; static TEDINFO ted[10]; static char txt[10][30];
#define T(name,n,call) { long a_=Supexec(hz),b_,i_,m_=n; for(;;){ for(i_=0;i_<m_;i_++){call;} b_=Supexec(hz)-a_; if(b_>=60)break; m_*=4; a_=Supexec(hz);} fprintf(f,"%-30s %8.1f us\n",name,b_*5000.0/m_); fflush(f);}
static void ob(int i,int type,long spec,int fl,int st,int x,int y,int w,int h){o[i].ob_next=-1;o[i].ob_head=o[i].ob_tail=-1;o[i].ob_type=type;o[i].ob_flags=fl;o[i].ob_state=st;o[i].ob_spec.index=spec;o[i].ob_x=x;o[i].ob_y=y;o[i].ob_width=w;o[i].ob_height=h; if(i)objc_add(o,0,i);}
int main(void)
{
    short w,w2,x,d,m[8],r[4],i,cx,cy,cw,ch; f=fopen("C:\\ATIME.TXT","w"); appl_init(); int me=gl_apid;
    w=wind_create(NAME|MOVER|CLOSER|SIZER|UPARROW|DNARROW|VSLIDE,0,20,660,420); wind_open(w,0,20,660,420);
    for(i=0;i<20;i++) evnt_multi(MU_MESAG|MU_TIMER,0,0,0,0,0,0,0,0,0,0,0,0,0,m,20,&x,&x,&x,&x,&x,&x);
    ob(0,G_BOX,0x21100L,0,16,20,70,400,300);
    for(i=1;i<11;i++) ob(i,G_STRING,(long)"A line of text here",0,0,10,10+i*16,160,16);
    for(;i<16;i++) ob(i,G_BUTTON,(long)"Button",i==15?OF_LASTOB-32:OF_SELECTABLE,0,200,(i-10)*30,90,18);
    for(;i<24;i++){ int k=i-16; strcpy(txt[k],"editable"); ted[k].te_ptext=txt[k]; ted[k].te_ptmplt="Name: ____________"; ted[k].te_pvalid="XXXXXXXXXXXX"; ted[k].te_font=3; ted[k].te_color=0x1180; ted[k].te_txtlen=13; ted[k].te_tmplen=19; ob(i,G_FTEXT,(long)&ted[k],0,0,200,180+k*14,180,16);}
    o[23].ob_flags|=OF_LASTOB;
    T("graf_mkstate",500,graf_mkstate(&x,&x,&x,&x)) T("wind_get WORKXYWH",500,wind_get(w,WF_WORKXYWH,r,r+1,r+2,r+3)) T("wind_get TOP",500,wind_get(0,WF_TOP,r,r+1,r+2,r+3))
    T("wind_get FIRSTXYWH",500,wind_get(w,WF_FIRSTXYWH,r,r+1,r+2,r+3)) T("wind_calc",500,wind_calc(1,11,10,10,300,200,r,r+1,r+2,r+3)) T("wind_find",500,wind_find(100,100))
    T("wind_update twice",500,wind_update(BEG_UPDATE);wind_update(END_UPDATE)) T("evnt_timer 0",200,evnt_timer(0)) T("evnt_multi, timer 0",200,evnt_multi(MU_KEYBD|MU_BUTTON|MU_MESAG|MU_TIMER,1,1,1,0,0,0,0,0,0,0,0,0,0,m,0,&x,&x,&x,&x,&x,&x))
    T("appl_write + evnt_mesag",200,m[0]=99;m[1]=me;m[2]=0;appl_write(me,16,m);evnt_mesag(m)) T("rsrc_gaddr",500,({OBJECT*q;rsrc_gaddr(0,0,&q);}))
    T("objc_offset",500,objc_offset(o,23,&x,&x)) T("objc_find",500,objc_find(o,0,8,220,260))
    wind_update(BEG_UPDATE);
    T("objc_draw dialog, 24 objects",50,objc_draw(o,0,8,0,0,1024,768)) T("objc_draw 1 button",200,objc_draw(o,11,0,0,0,1024,768)) T("objc_draw 1 string",200,objc_draw(o,1,0,0,0,1024,768)) T("objc_draw 1 field",200,objc_draw(o,16,0,0,0,1024,768)) T("objc_change button",200,objc_change(o,11,0,0,0,1024,768,i_&1,1))
    wind_update(END_UPDATE);
    T("wind_set NAME",100,wind_set(w,WF_NAME,(int)((long)"Title">>16),(int)(long)"Title",0,0)) T("wind_set VSLIDE",100,wind_set(w,WF_VSLIDE,(i_&1)*500,0,0,0)) T("wind_set CURRXYWH move",50,wind_set(w,WF_CURRXYWH,(i_&1)*16,20,660,420)) T("wind_set CURRXYWH size",50,wind_set(w,WF_CURRXYWH,0,20,660-(i_&1)*16,420))
    T("wind create open close delete",20,w2=wind_create(NAME|MOVER,300,300,200,100);wind_open(w2,300,300,200,100);wind_close(w2);wind_delete(w2)) T("form_center",500,form_center(o,&cx,&cy,&cw,&ch))
    T("form_dial start+finish",20,form_dial(0,0,0,0,0,100,100,200,200);form_dial(3,0,0,0,0,100,100,200,200)) T("graf_mouse",500,graf_mouse(i_&1,0))
    fprintf(f,"done\n"); fclose(f); appl_exit(); return 0;
}
