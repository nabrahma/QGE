#define BCDEC_IMPLEMENTATION
#include "bcdec.h"  // from https://github.com/iOrange/bcdec
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int c,char**v){ int bc1=v[1][0]=='1',off=atoi(v[2]); static unsigned char in[262144+1024],out[512*512*4]; size_t n=fread(in,1,sizeof in,stdin);(void)n; unsigned char*p=in+off;
 for(int y=0;y<512;y+=4)for(int x=0;x<512;x+=4){ unsigned char*d=out+(y*512+x)*4; if(bc1){bcdec_bc1(p,d,2048);p+=8;} else {bcdec_bc7(p,d,2048);p+=16;} } fwrite(out,1,sizeof out,stdout); return 0; }
