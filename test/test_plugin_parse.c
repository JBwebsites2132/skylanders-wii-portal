/* Runs the module's real e12_loadout_read() on a PC, with the IOS file calls replaced by stdio. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32;
static u8 e12_lo_raw[64]; static u16 e12_lo_id[16]; static u8 e12_lo_ui[16]; static u32 e12_lo_n,e12_lo_i;
static u8 e11_catalog[32+512*32]; static char e11_path[96];
static const char *host_file;
static u32 v4_be32(const u8 *p){return (u32)p[0]<<24|p[1]<<16|p[2]<<8|p[3];}
static u32 e11_hash(const u8 *p,u32 n){u32 h=2166136261u;while(n--){h^=*p++;h*=16777619u;}return h;}
static void os_sync_after_write(void *p,u32 n){(void)p;(void)n;}
static s32 e11_read(u8 *p,u32 n){ if(strcmp(e11_path,"fat0:/skylanders/e11/loadout.bin")){printf("WRONG PATH %s\n",e11_path);return -1;}
    FILE *f=fopen(host_file,"rb"); if(!f)return -106; size_t r=fread(p,1,n,f); fclose(f); return r==n?0:-4; }
#include "plugin_fn.inc"
int main(int argc,char **argv){
    host_file=argv[1]; u32 count=atoi(argv[2]); int i;
    memset(e11_catalog,0,sizeof e11_catalog); e11_catalog[4]=count>>24;e11_catalog[5]=count>>16;e11_catalog[6]=count>>8;e11_catalog[7]=count;
    e12_loadout_read();
    printf("plugin parsed %u entries:",e12_lo_n); for(i=0;i<(int)e12_lo_n;i++)printf(" ui%u->id%u",e12_lo_ui[i],e12_lo_id[i]); printf("\n");
    return 0; }
