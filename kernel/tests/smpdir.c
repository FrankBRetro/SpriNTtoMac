/*
 * smpdir - directories on several processors: the same tree read with Fsfirst/Fsnext, one search
 * within another, and with Dopendir/Dreaddir, by six programs at a time.  Everybody must
 * find the same names.  To C:\SMPDIR.LOG.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <mint/osbind.h>
#include <mint/mintbind.h>
static long files,sum;
static void add(const char*n){ long h=5381; for(;*n;n++) h=h*33+*n; sum+=h; files++; }
static void tree1(const char*path,int deep)
{
	_DTA d; char s[260]; long r; if(deep>7) return;
	sprintf(s,"%s\\*.*",path); Fsetdta(&d); r=Fsfirst(s,0x17);
	while(!r){ if(d.dta_name[0]!='.'){ sprintf(s,"%s\\%s",path,d.dta_name); add(s); if(d.dta_attribute&0x10) tree1(s,deep+1); Fsetdta(&d); } r=Fsnext(); }
}
static void tree2(const char*path,int deep)
{
	char s[260],n[64]; long h,r; int k=0; unsigned short x[40]; if(deep>7) return; h=Dopendir(path,1); if(h<0) return;
	while(!(r=Dreaddir(64,h,n))){ if(n[0]=='.') continue; if(++k==30&&deep==2){ } sprintf(s,"%s\\%s",path,n); add(s); if(!Fxattr(0,s,(void*)x)&&(x[0]&0170000)==0040000) tree2(s,deep+1); }
	Dclosedir(h);
}
int main(int argc,char**argv)
{
	FILE*l; int i,k,bad=0; long pid[6],f0,s0,t; char a[64]; static const char*top="C:\\APPS";
	if(argc>3){ int what=atoi(argv[1]); f0=atol(argv[2]); s0=atol(argv[3]); for(i=0;i<3;i++){ files=sum=0; if((what+i)&1)tree1(top,0); else tree2(top,0); if(files!=f0||sum!=s0) return 1+((what+i)&1); } return 0; }
	l=fopen("C:\\SMPDIR.LOG","wb");
	tree1(top,0); f0=files; s0=sum; files=sum=0; tree2(top,0); fprintf(l,"%ld files %lx, %ld files %lx\r\n",f0,s0,files,sum); if(files!=f0||sum!=s0)bad++;
	for(k=0;k<12;k++){ t=clock();
		for(i=0;i<6;i++){ sprintf(a+1,"%d %ld %ld x",i,f0,s0); a[0]=(char)strlen(a+1); pid[i]=Pexec(100,"C:\\SMPDIR.TTP",a,0); if(pid[i]<0)bad++; }
		for(i=0;i<6;i++){ long r=Pwaitpid(-1,0,0); if(r&0xffff){ bad++; fprintf(l,"wrong: %lx\r\n",r); } }
		fprintf(l,"round %d: %ld ms, %d wrong\r\n",k+1,(clock()-t)*1000/CLOCKS_PER_SEC,bad); fflush(l); }
	fprintf(l,bad?"WRONG\r\n":"all right\r\n"); fclose(l); return bad;
}
