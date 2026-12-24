#include "../core/launcher_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fails;
#define CHECK(c) do{if(!(c)){printf("FAIL line %d: %s\n",__LINE__,#c);fails++;}}while(0)
static char *slurp(const char *p,size_t *n){FILE *f=fopen(p,"rb");if(!f){perror(p);exit(2);}fseek(f,0,SEEK_END);long l=ftell(f);fseek(f,0,SEEK_SET);char *b=malloc(l+1);fread(b,1,l,f);b[l]=0;fclose(f);if(n)*n=l;return b;}
int main(int argc,char **argv){
    size_t n,cn; char *txt=slurp(argv[1],&n); uint8_t *cat=(uint8_t*)slurp(argv[2],&cn);
    static index_t ix; CHECK(idx_parse(txt,&ix)==0);
    CHECK(ix.n==510&&ix.nsec==32); CHECK(strcmp(ix.fig[0].label,"BASH")==0);
    CHECK(idx_check_catalog(&ix,cat,cn)==0);
    cat[32+5*24]^=1; CHECK(idx_check_catalog(&ix,cat,cn)==-3);          /* detects a mismatched library */
    /* loadout pack/unpack round trip */
    uint16_t ids[16],back[16]; int i; for(i=0;i<16;i++)ids[i]=LO_EMPTY; ids[0]=300;ids[3]=7;ids[15]=509;
    uint8_t f[64]; lo_pack(f,ids); CHECK(lo_unpack(f,back,ix.n)==0); CHECK(memcmp(ids,back,sizeof ids)==0);
    f[20]^=1; CHECK(lo_unpack(f,back,ix.n)==-1);                         /* corrupted -> rejected */
    lo_pack(f,ids); ids[1]=700; lo_pack(f,ids); lo_unpack(f,back,ix.n); CHECK(back[1]==LO_EMPTY); /* out of range dropped */
    /* UI: pick two figures, toggle, clear, navigate */
    ui_t u; ui_init(&u,&ix,NULL);
    CHECK(u.active==0&&u.slots[0]==LO_EMPTY);
    for(i=0;i<7;i++)ui_key(&u,K_RIGHT); CHECK(u.cursor==7);
    CHECK(ui_key(&u,K_A)==UI_CHANGED); CHECK(u.slots[0]==7&&u.active==1);
    ui_key(&u,K_DOWN); CHECK(u.cursor==12);
    ui_key(&u,K_A); CHECK(u.slots[1]==12&&u.active==2);
    ui_key(&u,K_A); CHECK(u.slots[2]==LO_EMPTY||u.slots[2]==12);          /* A on a figure already placed removes it */
    CHECK(ui_slot_of(&u,12)==-1&&u.active==1);
    ui_key(&u,K_B); CHECK(u.slots[1]==LO_EMPTY);                           /* B on empty active slot moves back */
    ui_key(&u,K_B); CHECK(u.active==0);
    ui_key(&u,K_B); CHECK(u.slots[0]==LO_EMPTY);
    /* scrolling keeps the cursor on screen; sections jump */
    for(i=0;i<30;i++)ui_key(&u,K_DOWN); CHECK(u.cursor/GRID_COLS>=u.top_row&&u.cursor/GRID_COLS<u.top_row+GRID_ROWS);
    ui_key(&u,K_PLUS); CHECK(u.cursor==ix.sec_first[ix.fig[u.cursor].section]);
    uint16_t before=u.cursor; ui_key(&u,K_MINUS); CHECK(u.cursor<before);
    /* cannot run off either end */
    for(i=0;i<2000;i++)ui_key(&u,K_LEFT); CHECK(u.cursor==0); for(i=0;i<2000;i++)ui_key(&u,K_RIGHT); CHECK(u.cursor==509);
    for(i=0;i<500;i++)ui_key(&u,K_DOWN); CHECK(u.cursor<510);
    CHECK(ui_key(&u,K_HOME)==UI_EXIT);
    /* produce a loadout.bin for the independent checks */
    ui_init(&u,&ix,NULL); u.cursor=ix.sec_first[16]; ui_key(&u,K_A); ui_key(&u,K_RIGHT); ui_key(&u,K_A);
    uint16_t out[16]; memcpy(out,u.slots,sizeof out); lo_pack(f,out);
    FILE *o=fopen(argv[3],"wb"); fwrite(f,1,64,o); fclose(o);
    printf("slots: %u %u  (%s | %s)\n",u.slots[0],u.slots[1],ix.fig[u.slots[0]].name,ix.fig[u.slots[1]].name);
    printf(fails?"%d FAILED\n":"core tests: all passed\n",fails); return fails!=0;
}
