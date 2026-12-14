#include "optional_input.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    rdg_script s;
    rdg_script_init(&s,1000000);
    FILE *f=tmpfile();
    assert(f);
    fputs("# comment\n16 tap 480 270 # default\n20 key 23 # default\n"
          "24 btn 0x4000 90 # hold\n32 stick 0 255 0\n"
          "40 tap 960 0 10\n48 stick -1 0 10\n"
          "56 key -1 10\n64 btn 1 -1\n72 unknown 1 1\n"
          "18446744073709551616 tap 10 10\n"
          "76 stick 99999999999999999999 0\n"
          "77 tap 10 10 99999999999999999999\n"
          "80 key 24 0\n",f);
    rewind(f);
    assert(rdg_script_load(&s,f)==5);
    assert(s.events[0].kind==RDG_SCRIPT_TAP&&s.events[0].duration==120);
    assert(s.events[1].kind==RDG_SCRIPT_KEY&&s.events[1].x==23&&s.events[1].duration==120);
    assert(s.events[2].kind==RDG_SCRIPT_BUTTON&&s.events[2].x==0x4000&&s.events[2].duration==90);
    assert(s.events[3].kind==RDG_SCRIPT_STICK&&s.events[3].y==255&&s.events[3].duration==120);
    assert(s.events[4].kind==RDG_SCRIPT_KEY&&s.events[4].duration==120);
    fclose(f);
    rdg_script_init(&s,0);
    f=tmpfile();assert(f);
    for(unsigned i=0;i<300;i++)fprintf(f,"%u btn 8\n",i);
    rewind(f);assert(rdg_script_load(&s,f)==256);
    assert(s.events[255].at==255);
    fclose(f);
    puts("optional input parser fixtures passed");
    return 0;
}
