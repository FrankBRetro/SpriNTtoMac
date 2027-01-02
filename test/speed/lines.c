/* same.c: lines, curves and shapes of all kinds, for comparing two VDIs by picture */
#include <stdlib.h>
#include <gem.h>
#include <mint/osbind.h>
int main(void)
{
    short i,d,h,w,in[11],out[57],c[4]={60,90,560,390},p[128],m[8],x,k,t; static const short md[4]={1,2,3,4};
    appl_init(); h=graf_handle(&d,&d,&d,&d); w=wind_create(NAME|MOVER,0,20,660,420); wind_set(w,WF_NAME,0,0,0,0); wind_open(w,0,20,660,420);
    for(i=0;i<20;i++) evnt_multi(MU_MESAG|MU_TIMER,0,0,0,0,0,0,0,0,0,0,0,0,0,m,20,&x,&x,&x,&x,&x,&x);
    for(i=0;i<10;i++)in[i]=1; in[10]=2; v_opnvwk(in,&h,out); v_hide_c(h); wind_update(BEG_UPDATE); srand(7);
    { short b[4]={4,44,650,430}; vsf_color(h,0); vr_recfl(h,b); } vs_clip(h,1,c); vsl_udsty(h,0x5a3c);
    for(k=0;k<400;k++) if(1)
    {
        t=rand()%9; { short c2[4]={60,90,560,390}; if(k%3==0) vs_clip(h,0,c2); else if(k%3==1) vs_clip(h,1,c); else {short c3[4]; c3[0]=100;c3[1]=120;c3[2]=300;c3[3]=300; vs_clip(h,1,c3);} } vswr_mode(h,md[rand()&3]); vsl_color(h,rand()%16); vsf_color(h,rand()%16); vsl_type(h,1+rand()%7); vsl_width(h,rand()%5?1:3+(rand()&2));
        vsf_interior(h,rand()%4); vsf_style(h,1+rand()%12); vsf_perimeter(h,rand()&1); vsl_ends(h,rand()%3,rand()%3); if(rand()%3==0)vsl_ends(h,0,0);
        for(i=0;i<40;i++){p[2*i]=k%3?rand()%700-20:10+rand()%600;p[2*i+1]=k%3?rand()%440:50+rand()%360;} if(rand()&1)for(i=2;i<78;i+=4){p[i]=p[i-2];} else if(rand()&1)for(i=3;i<78;i+=4)p[i]=p[i-2];
        if(k%7==0&&k%3){p[0]=-3000+rand()%9000;p[3]=rand()%6000-2000;}
        switch(t){case 0:case 1:case 2:v_pline(h,2+rand()%30,p);break;case 3:v_fillarea(h,3+rand()%6,p);break;case 4:v_circle(h,p[0]%600,p[1],rand()%60);break;
        case 5:v_ellarc(h,p[2]%600,p[1],rand()%90,rand()%50,rand()%3600,rand()%3600);break;case 6:v_ellpie(h,p[2]%600,p[1],rand()%90,rand()%50,rand()%3600,rand()%3600);break;
        case 7:v_rbox(h,p);break;case 8:v_pmarker(h,5,p);break;}
    }
    wind_update(END_UPDATE); evnt_timer(60000); return 0;
}
