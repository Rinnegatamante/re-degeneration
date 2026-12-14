#include "optional_input.h"
#include <string.h>

/* Keep FILE ownership inside the same host C runtime as the parser. */
unsigned rdg_load_text(rdg_script *script,const char *text)
{
    FILE *f=tmpfile();
    if(!f)return 0;
    fwrite(text,1,strlen(text),f);rewind(f);
    rdg_script_init(script,0);
    unsigned n=rdg_script_load(script,f);
    fclose(f);return n;
}
