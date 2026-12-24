#include "launcher_core.h"
#include <string.h>
#include <stdlib.h>

uint32_t lo_fnv(const uint8_t *p, size_t n){uint32_t h=2166136261u;while(n--){h^=*p++;h*=16777619u;}return h;}
static void put32(uint8_t *p,uint32_t v){p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v;}
static uint32_t get32(const uint8_t *p){return(uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}

void lo_pack(uint8_t out[LO_FILE_SIZE], const uint16_t ids[LO_SLOTS]){
    int i; uint32_t count=0; memset(out,0,LO_FILE_SIZE);
    put32(out,0x4531324cu); put32(out+4,1);
    for(i=0;i<LO_SLOTS;i++){ out[16+i*2]=ids[i]>>8; out[17+i*2]=ids[i]; if(ids[i]!=LO_EMPTY)count++; }
    put32(out+8,count); put32(out+60,lo_fnv(out,60));
}
int lo_unpack(const uint8_t in[LO_FILE_SIZE], uint16_t ids[LO_SLOTS], uint32_t catalog_count){
    int i;
    if(get32(in)!=0x4531324cu||get32(in+4)!=1||get32(in+60)!=lo_fnv(in,60))return -1;
    for(i=0;i<LO_SLOTS;i++){ uint32_t id=(uint32_t)in[16+i*2]<<8|in[17+i*2]; ids[i]=id<catalog_count?(uint16_t)id:LO_EMPTY; }
    return 0;
}

/* ---- index.txt -------------------------------------------------------------------------------
 * SKLI 1 \n N<TAB>figs<TAB>sections \n S<TAB>id<TAB>title ... F<TAB>index<TAB>fnvhex<TAB>section<TAB>label<TAB>full name */
static char *field(char **s){char *r=*s,*t=strchr(*s,'\t');if(t){*t=0;*s=t+1;}else *s=*s+strlen(*s);return r;}
int idx_parse(char *text, index_t *o){
    char *line=text,*next; int first=1; unsigned nfig=0,nsec=0; memset(o,0,sizeof *o);
    while(line&&*line){
        next=strchr(line,'\n'); if(next){*next=0;next++;}
        {size_t l=strlen(line); if(l&&line[l-1]=='\r')line[l-1]=0;}
        if(first){ if(strncmp(line,"SKLI 1",6))return -1; first=0; }
        else if(line[0]=='N'&&line[1]=='\t'){ char *p=line+2; nfig=(unsigned)atoi(field(&p)); nsec=(unsigned)atoi(field(&p));
            if(nfig==0||nfig>MAX_FIGS||nsec==0||nsec>MAX_SECTIONS){return -2;}
            o->n=(uint16_t)nfig; o->nsec=(uint16_t)nsec; }
        else if(line[0]=='S'&&line[1]=='\t'){ char *p=line+2; unsigned id=(unsigned)atoi(field(&p)); if(id>=MAX_SECTIONS)return -3; o->sec_title[id]=p; }
        else if(line[0]=='F'&&line[1]=='\t'){ char *p=line+2; unsigned idx=(unsigned)atoi(field(&p)); char *fn=field(&p); unsigned sec=(unsigned)atoi(field(&p));
            char *label=field(&p); char *name=p; if(idx>=MAX_FIGS||sec>=MAX_SECTIONS)return -4;
            o->fig[idx].fnv=(uint32_t)strtoul(fn,NULL,16); o->fig[idx].section=(uint16_t)sec; o->fig[idx].label=label; o->fig[idx].name=name; }
        line=next;
    }
    if(!o->n)return -5;
    {unsigned i; for(i=0;i<o->nsec;i++)o->sec_first[i]=0xFFFF;
     for(i=0;i<o->n;i++){ if(!o->fig[i].label)return -6; if(o->sec_first[o->fig[i].section]==0xFFFF)o->sec_first[o->fig[i].section]=(uint16_t)i; }
     for(i=0;i<o->nsec;i++) if(!o->sec_title[i])o->sec_title[i]="";}
    return 0;
}
int idx_check_catalog(const index_t *ix, const uint8_t *cat, size_t len){
    uint32_t count,i;
    if(len<32)return -1;
    if(get32(cat)!=0x45313543u)return 1;                       /* only the 24-byte-entry catalogue is checkable */
    count=get32(cat+4); if(count!=ix->n||len<32+(size_t)count*24)return -2;
    for(i=0;i<count;i++) if(get32(cat+32+i*24)!=ix->fig[i].fnv)return -3;
    return 0;
}

/* ---- UI ------------------------------------------------------------------------------------- */
int ui_slot_of(const ui_t *u,uint16_t fig){int i;for(i=0;i<LO_SLOTS;i++)if(u->slots[i]==fig)return i;return -1;}
void ui_init(ui_t *u,const index_t *ix,const uint16_t slots[LO_SLOTS]){
    int i; memset(u,0,sizeof *u); u->ix=ix;
    for(i=0;i<LO_SLOTS;i++)u->slots[i]=(slots&&slots[i]<ix->n)?slots[i]:LO_EMPTY;
    for(i=0;i<LO_SLOTS;i++)if(u->slots[i]==LO_EMPTY){u->active=(uint8_t)i;break;}
    if(u->slots[0]!=LO_EMPTY){u->cursor=u->slots[0];u->top_row=(uint16_t)((u->cursor/GRID_COLS>=GRID_ROWS)?u->cursor/GRID_COLS-GRID_ROWS+1:0);}
}
static void follow(ui_t *u){uint16_t row=u->cursor/GRID_COLS;if(row<u->top_row)u->top_row=row;else if(row>=u->top_row+GRID_ROWS)u->top_row=(uint16_t)(row-GRID_ROWS+1);}
static void next_free(ui_t *u){int i;for(i=1;i<=LO_SLOTS;i++){int s=(u->active+i)%LO_SLOTS;if(u->slots[s]==LO_EMPTY){u->active=(uint8_t)s;return;}}}
int ui_key(ui_t *u,int key){
    const index_t *ix=u->ix; int flags=0,n=ix->n,s;
    switch(key){
    case K_LEFT:  if(u->cursor>0)u->cursor--; break;
    case K_RIGHT: if(u->cursor+1<n)u->cursor++; break;
    case K_UP:    u->cursor=u->cursor>=GRID_COLS?(uint16_t)(u->cursor-GRID_COLS):u->cursor; break;
    case K_DOWN:  u->cursor=u->cursor+GRID_COLS<n?(uint16_t)(u->cursor+GRID_COLS):(uint16_t)((u->cursor/GRID_COLS<(n-1)/GRID_COLS)?n-1:u->cursor); break;
    case K_PLUS:  { uint16_t sec=ix->fig[u->cursor].section; if(sec+1<ix->nsec)u->cursor=ix->sec_first[sec+1]; } break;
    case K_MINUS: { uint16_t sec=ix->fig[u->cursor].section; if(u->cursor!=ix->sec_first[sec])u->cursor=ix->sec_first[sec]; else if(sec>0)u->cursor=ix->sec_first[sec-1]; } break;
    case K_A:
        s=ui_slot_of(u,u->cursor);
        if(s>=0){u->slots[s]=LO_EMPTY;u->active=(uint8_t)s;}                 /* toggle off */
        else{u->slots[u->active]=u->cursor;next_free(u);}                   /* place, then move to next empty slot */
        flags|=UI_CHANGED; break;
    case K_B:
        if(u->slots[u->active]!=LO_EMPTY){u->slots[u->active]=LO_EMPTY;flags|=UI_CHANGED;}
        else u->active=(uint8_t)((u->active+LO_SLOTS-1)%LO_SLOTS);
        break;
    case K_1: u->active=(uint8_t)((u->active+LO_SLOTS-1)%LO_SLOTS); break;
    case K_2: u->active=(uint8_t)((u->active+1)%LO_SLOTS); break;
    case K_HOME: flags|=UI_EXIT; break;
    }
    follow(u); return flags;
}
