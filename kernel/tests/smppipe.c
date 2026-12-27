/*
 * smppipe - pipes between programs on several processors: is every byte there, once and in its
 * place?  Chains of three (one writes, one passes it on, one checks) with pieces of all
 * sizes, some of them reading with Fselect or without waiting.  To the screen and
 * C:\SMPPIPE.LOG.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mint/osbind.h>
#include <mint/mintbind.h>
#define CHAINS 6
static unsigned long rnd;
static unsigned long next(void){ rnd=rnd*1103515245UL+12345UL; return rnd>>8; }
static unsigned char at(unsigned long i){ i*=2654435761UL; return (unsigned char)(i>>13); }
static unsigned char buf[20000];
static long hz(void){ return *(volatile long *)0x4ba; }
static long size(void){ unsigned long r=next(); return (r&7)==0 ? 1+(r>>4)%16000 : (r&7)<4 ? 1+(r>>4)%64 : 1+(r>>4)%2000; }
static int child(int argc,char**argv)
{
	int what=atoi(argv[1]), in=atoi(argv[2]), out=atoi(argv[3]); long total=atol(argv[4]), done=0, n, r, k, w;
	rnd=what*7919+in*31+out+total; (void)argc;
	if(what==0) while(done<total){ n=size(); if(n>total-done)n=total-done; for(k=0;k<n;k++)buf[k]=at(done+k); r=Fwrite(out,n,buf); if(r!=n) return 10; done+=n; }
	else for(;;)
	{
		n=size();
		if((next()&15)==0){ long s=1L<<in; Fselect(0,&s,0,0); }
		else if((next()&15)==0) { r=Finstat(in); if(r<0) return 11; }
		r=Fread(in,n,buf); if(r<0||r>n) return 12; if(!r) break;
		if(what==1){ for(k=0;k<r;k+=w){ w=Fwrite(out,r-k,buf+k); if(w<=0) return 13; } }
		else for(k=0;k<r;k++) if(buf[k]!=at(done+k)) return 14;
		done+=r;
	}
	return done==total?0:15;
}
static long run(const char*me,int what,int in,int out,long total)
{
	char a[128]; sprintf(a+1,"%d %d %d %ld",what,in,out,total); a[0]=(char)strlen(a+1); return Pexec(100,me,a,0);
}
int main(int argc,char**argv)
{
	FILE*l; int rounds,i,k,bad=0; long total,t; short fd[2],gd[2]; long pid[CHAINS*3];
	if(argc>4) return child(argc,argv);
	rounds=argc>1?atoi(argv[1]):5; total=argc>2?atol(argv[2]):1000000;
	l=fopen("C:\\SMPPIPE.LOG","wb");
	for(k=0;k<rounds;k++)
	{
		t=Supexec(hz);
		for(i=0;i<CHAINS;i++)
		{
			Fpipe(fd); Fpipe(gd);
			pid[i*3]=run("C:\\SMPPIPE.TTP",0,fd[0],fd[1],total);  Fclose(fd[1]);
			pid[i*3+1]=run("C:\\SMPPIPE.TTP",1,fd[0],gd[1],total); Fclose(fd[0]); Fclose(gd[1]);
			pid[i*3+2]=run("C:\\SMPPIPE.TTP",2,gd[0],gd[0],total); Fclose(gd[0]);
			if(pid[i*3]<0||pid[i*3+1]<0||pid[i*3+2]<0){ fprintf(l,"cannot start\r\n"); bad++; }
		}
		for(i=0;i<CHAINS*3;i++){ long r=Pwaitpid(-1,0,0); int j; for(j=0;j<CHAINS*3&&pid[j]!=(r>>16);j++); if(r&0xffff){ bad++; fprintf(l,"program %d: %lx\r\n",j<CHAINS*3?j%3:-1,r&0xffff); } }
		t=(Supexec(hz)-t)*5; fprintf(l,"round %d: %ld ms, %ld kB/s, %d wrong\r\n",k+1,t,total*2*CHAINS/(t?t:1),bad); fflush(l);
	}
	fprintf(l,bad?"WRONG\r\n":"all right\r\n"); fclose(l);
	return bad;
}
