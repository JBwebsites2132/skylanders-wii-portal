/* Skylanders Loadout - picture launcher for the Skylanders Portal 1.2 (Wii).
 * Pick up to 16 figures with card art, saved to sd:/skylanders/e11/loadout.bin.
 * The portal module loads them into its slots when a game starts. */
#include <gccore.h>
#include <wiiuse/wpad.h>
#include <fat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "../core/launcher_core.h"

#ifndef DEFAULT_FIFO_SIZE
#define DEFAULT_FIFO_SIZE (256*1024)
#endif
#define DIR_E11   "sd:/skylanders/e11/"
#define DIR_LAUN  "sd:/skylanders/launcher/"
#define THUMB_W 96
#define THUMB_H 96
#define THUMB_BYTES (THUMB_W*THUMB_H*2)
#define CACHE_N 48
#define FONT_ADV_OFF 16
#define FONT_TEX_OFF 256

static void *xfb[2]; static int fbi; static GXRModeObj *rmode; static void *gp_fifo;

/* ---- tiny helpers ------------------------------------------------------------------------- */
static uint8_t *load_file(const char *path, size_t *len, int align32){
    FILE *f=fopen(path,"rb"); long n; uint8_t *b;
    if(!f)return NULL;
    fseek(f,0,SEEK_END); n=ftell(f); fseek(f,0,SEEK_SET);
    b=align32?memalign(32,(n+32)&~31):malloc(n+1);
    if(!b){fclose(f);return NULL;}
    if(fread(b,1,n,f)!=(size_t)n){fclose(f);free(b);return NULL;}
    b[n]=0; fclose(f); if(len)*len=(size_t)n; return b;
}
static int write_file64(const char *path,const uint8_t *buf){
    FILE *f=fopen(path,"wb"); if(!f)return -1;
    if(fwrite(buf,1,LO_FILE_SIZE,f)!=LO_FILE_SIZE){fclose(f);return -2;}
    return fclose(f)==0?0:-3;
}
/* Each game keeps its own picks (loadout-g0.bin = Swap Force, loadout-g1.bin = Trap Team).
 * loadout.bin is what the portal reads at game start, so it always holds the game last edited. */
static int write_loadout(const uint16_t slots[LO_SLOTS],int game){
    uint8_t buf[LO_FILE_SIZE]; char path[64]; int r; lo_pack(buf,slots);
    snprintf(path,sizeof path,DIR_E11 "loadout-g%d.bin",game);
    r=write_file64(path,buf); if(r)return r;
    return write_file64(DIR_E11 "loadout.bin",buf);
}

/* ---- video / GX --------------------------------------------------------------------------- */
static void video_init(void){
    Mtx44 proj; Mtx mv; f32 yscale; u32 xfbHeight; GXColor bg={16,18,30,255};
    VIDEO_Init(); rmode=VIDEO_GetPreferredMode(NULL);
    xfb[0]=MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode)); xfb[1]=MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));
    VIDEO_Configure(rmode); VIDEO_SetNextFramebuffer(xfb[0]); VIDEO_SetBlack(FALSE); VIDEO_Flush(); VIDEO_WaitVSync();
    if(rmode->viTVMode&VI_NON_INTERLACE)VIDEO_WaitVSync();
    gp_fifo=memalign(32,DEFAULT_FIFO_SIZE); memset(gp_fifo,0,DEFAULT_FIFO_SIZE); GX_Init(gp_fifo,DEFAULT_FIFO_SIZE);
    GX_SetCopyClear(bg,0x00ffffff);
    GX_SetViewport(0,0,rmode->fbWidth,rmode->efbHeight,0,1);
    yscale=GX_GetYScaleFactor(rmode->efbHeight,rmode->xfbHeight); xfbHeight=GX_SetDispCopyYScale(yscale);
    GX_SetScissor(0,0,rmode->fbWidth,rmode->efbHeight);
    GX_SetDispCopySrc(0,0,rmode->fbWidth,rmode->efbHeight); GX_SetDispCopyDst(rmode->fbWidth,xfbHeight);
    GX_SetCopyFilter(rmode->aa,rmode->sample_pattern,GX_TRUE,rmode->vfilter);
    GX_SetFieldMode(rmode->field_rendering,((rmode->viHeight==2*rmode->xfbHeight)?GX_ENABLE:GX_DISABLE));
    GX_SetPixelFmt(GX_PF_RGB8_Z24,GX_ZC_LINEAR);
    GX_SetCullMode(GX_CULL_NONE); GX_SetDispCopyGamma(GX_GM_1_0);
    GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS,GX_DIRECT); GX_SetVtxDesc(GX_VA_CLR0,GX_DIRECT); GX_SetVtxDesc(GX_VA_TEX0,GX_DIRECT);
    GX_SetVtxAttrFmt(GX_VTXFMT0,GX_VA_POS,GX_POS_XY,GX_F32,0);
    GX_SetVtxAttrFmt(GX_VTXFMT0,GX_VA_CLR0,GX_CLR_RGBA,GX_RGBA8,0);
    GX_SetVtxAttrFmt(GX_VTXFMT0,GX_VA_TEX0,GX_TEX_ST,GX_F32,0);
    GX_SetNumChans(1); GX_SetNumTexGens(1);
    GX_SetTexCoordGen(GX_TEXCOORD0,GX_TG_MTX2x4,GX_TG_TEX0,GX_IDENTITY);
    GX_SetBlendMode(GX_BM_BLEND,GX_BL_SRCALPHA,GX_BL_INVSRCALPHA,GX_LO_CLEAR);
    GX_SetZMode(GX_FALSE,GX_ALWAYS,GX_FALSE);
    guOrtho(proj,0,479,0,639,0,10); GX_LoadProjectionMtx(proj,GX_ORTHOGRAPHIC);
    guMtxIdentity(mv); GX_LoadPosMtxImm(mv,GX_PNMTX0);
    GX_InvVtxCache(); GX_InvalidateTexAll();
}
static void frame_begin(void){ GX_InvVtxCache(); GX_InvalidateTexAll(); }
static void frame_end(void){
    GX_DrawDone(); fbi^=1; GX_SetColorUpdate(GX_TRUE); GX_CopyDisp(xfb[fbi],GX_TRUE);
    VIDEO_SetNextFramebuffer(xfb[fbi]); VIDEO_Flush(); VIDEO_WaitVSync();
}
static void quad(float x,float y,float w,float h,float u0,float v0,float u1,float v1,GXColor c){
    GX_Begin(GX_QUADS,GX_VTXFMT0,4);
    GX_Position2f32(x,y);     GX_Color4u8(c.r,c.g,c.b,c.a); GX_TexCoord2f32(u0,v0);
    GX_Position2f32(x+w,y);   GX_Color4u8(c.r,c.g,c.b,c.a); GX_TexCoord2f32(u1,v0);
    GX_Position2f32(x+w,y+h); GX_Color4u8(c.r,c.g,c.b,c.a); GX_TexCoord2f32(u1,v1);
    GX_Position2f32(x,y+h);   GX_Color4u8(c.r,c.g,c.b,c.a); GX_TexCoord2f32(u0,v1);
    GX_End();
}
static void use_solid(void){ GX_SetTevOrder(GX_TEVSTAGE0,GX_TEXCOORDNULL,GX_TEXMAP_NULL,GX_COLOR0A0); GX_SetTevOp(GX_TEVSTAGE0,GX_PASSCLR); }
static void use_texture(void){ GX_SetTevOrder(GX_TEVSTAGE0,GX_TEXCOORD0,GX_TEXMAP0,GX_COLOR0A0); GX_SetTevOp(GX_TEVSTAGE0,GX_MODULATE); }
static void rect(float x,float y,float w,float h,GXColor c){ use_solid(); quad(x,y,w,h,0,0,0,0,c); }
static void frame_rect(float x,float y,float w,float h,float t,GXColor c){
    rect(x,y,w,t,c); rect(x,y+h-t,w,t,c); rect(x,y,t,h,c); rect(x+w-t,y,t,h,c);
}

/* ---- font --------------------------------------------------------------------------------- */
static uint8_t *font; static uint16_t f_cw,f_ch,f_cols,f_first,f_count,f_aw; static GXTexObj font_tex;
static int font_load(void){
    size_t n; font=load_file(DIR_LAUN "font.bin",&n,1);
    if(!font||n<FONT_TEX_OFF||memcmp(font,"SKFN",4))return -1;
    f_cw=(font[4]<<8)|font[5]; f_ch=(font[6]<<8)|font[7]; f_cols=(font[8]<<8)|font[9];
    f_first=(font[10]<<8)|font[11]; f_count=(font[12]<<8)|font[13]; f_aw=(font[14]<<8)|font[15];
    DCFlushRange(font,(n+31)&~31);
    GX_InitTexObj(&font_tex,font+FONT_TEX_OFF,f_aw,f_ch*((f_count+f_cols-1)/f_cols),GX_TF_I8,GX_CLAMP,GX_CLAMP,GX_FALSE);
    GX_InitTexObjFilterMode(&font_tex,GX_LINEAR,GX_LINEAR);
    return 0;
}
static float text_width(const char *s,float scale){
    float w=0; for(;*s;s++){ int c=(unsigned char)*s-f_first; if(c<0||c>=f_count)c=0; w+=font[FONT_ADV_OFF+c]*scale; } return w;
}
static void text(float x,float y,float scale,GXColor col,const char *s){
    float atlas_w=f_aw, atlas_h=f_ch*((f_count+f_cols-1)/f_cols);
    GX_LoadTexObj(&font_tex,GX_TEXMAP0); use_texture();
    for(;*s;s++){
        int c=(unsigned char)*s-f_first,cx,cy; float u0,v0;
        if(c<0||c>=f_count)c=0;
        cx=(c%f_cols)*f_cw; cy=(c/f_cols)*f_ch; u0=cx/atlas_w; v0=cy/atlas_h;
        if(c)quad(x,y,f_cw*scale,f_ch*scale,u0,v0,(cx+f_cw)/atlas_w,(cy+f_ch)/atlas_h,col);
        x+=font[FONT_ADV_OFF+c]*scale;
    }
}
static void text_fit(float x,float y,float scale,float maxw,GXColor col,const char *s){
    float w=text_width(s,scale); if(w>maxw)scale*=maxw/w; text(x,y,scale,col,s);
}
static void text_center(float cx,float y,float scale,float maxw,GXColor col,const char *s){
    float w=text_width(s,scale); if(w>maxw){scale*=maxw/w;w=maxw;} text(cx-w/2,y,scale,col,s);
}

/* ---- thumbnail cache ------------------------------------------------------------------------ */
static FILE *thumbs; static uint32_t thumb_count;
static struct { int fig; uint32_t used; uint8_t *buf; GXTexObj obj; } cache[CACHE_N];
static uint32_t tick;
static int thumbs_open(void){
    uint8_t h[16]; int i; thumbs=fopen(DIR_LAUN "thumbs.bin","rb"); if(!thumbs)return -1;
    if(fread(h,1,16,thumbs)!=16||memcmp(h,"SKTH",4)||(h[8]<<8|h[9])!=THUMB_W||(h[10]<<8|h[11])!=THUMB_H)return -2;
    thumb_count=(uint32_t)h[4]<<24|h[5]<<16|h[6]<<8|h[7];
    for(i=0;i<CACHE_N;i++){cache[i].fig=-1;cache[i].buf=memalign(32,THUMB_BYTES);if(!cache[i].buf)return -3;}
    return 0;
}
static GXTexObj *thumb_get(int fig){
    int i,victim=0; uint32_t oldest=0xffffffffu;
    if(fig<0||(uint32_t)fig>=thumb_count)return NULL;
    for(i=0;i<CACHE_N;i++) if(cache[i].fig==fig){cache[i].used=++tick;return &cache[i].obj;}
    for(i=0;i<CACHE_N;i++) if(cache[i].used<oldest){oldest=cache[i].used;victim=i;}
    if(fseek(thumbs,16+(long)fig*THUMB_BYTES,SEEK_SET)||fread(cache[victim].buf,1,THUMB_BYTES,thumbs)!=THUMB_BYTES){cache[victim].fig=-1;return NULL;}
    DCFlushRange(cache[victim].buf,THUMB_BYTES);
    GX_InitTexObj(&cache[victim].obj,cache[victim].buf,THUMB_W,THUMB_H,GX_TF_RGB565,GX_CLAMP,GX_CLAMP,GX_FALSE);
    GX_InitTexObjFilterMode(&cache[victim].obj,GX_LINEAR,GX_LINEAR);
    cache[victim].fig=fig; cache[victim].used=++tick; return &cache[victim].obj;
}
static void draw_thumb(int fig,float x,float y,float w,float h,GXColor tint){
    GXTexObj *t=thumb_get(fig);
    if(!t){rect(x,y,w,h,(GXColor){60,60,70,255});return;}
    GX_LoadTexObj(t,GX_TEXMAP0); use_texture(); quad(x,y,w,h,0,0,1,1,tint);
}

/* ---- screens -------------------------------------------------------------------------------- */
static const GXColor WHITE={255,255,255,255}, DIM={150,155,175,255}, GOLD={255,205,70,255}, PANEL={30,34,56,255}, RED={255,110,110,255}, GREEN={120,230,140,255};

static void error_screen(const char *l1,const char *l2,const char *l3){
    for(;;){
        WPAD_ScanPads(); if(WPAD_ButtonsDown(0)&WPAD_BUTTON_HOME)exit(0);
        frame_begin(); if(font){
            text(40,120,1.1f,RED,"Skylanders Loadout"); text(40,180,0.8f,WHITE,l1);
            if(l2){text(40,215,0.8f,WHITE,l2);}
            if(l3){text(40,250,0.8f,DIM,l3);}
            text(40,420,0.7f,DIM,"Press HOME to exit");
        }
        frame_end();
    }
}

#define GX0 20
#define GY0 50
#define CELL_W 120
#define CELL_H 112

static void draw_ui(const ui_t *u,const char *game,const char *status,GXColor status_col){
    const index_t *ix=u->ix; int r,c,i; char buf[96];
    rect(0,0,640,42,PANEL); text(16,8,0.95f,GOLD,"SKYLANDERS LOADOUT");
    snprintf(buf,sizeof buf,"%s: %s",game,ix->sec_title[ix->fig[ui_cursor_id(u)].section]);
    text_fit(300,12,0.7f,324,WHITE,buf);
    for(r=0;r<GRID_ROWS;r++)for(c=0;c<GRID_COLS;c++){
        int pos=(u->top_row+r)*GRID_COLS+c; float x=GX0+c*CELL_W,y=GY0+r*CELL_H; int s,fid;
        if(pos>=ix->nview)continue;
        fid=ix->view[pos]; s=ui_slot_of(u,(uint16_t)fid);
        draw_thumb(fid,x+12,y,THUMB_W,THUMB_H,(GXColor){255,255,255,s>=0?255:215});
        if(s>=0){ frame_rect(x+12,y,THUMB_W,THUMB_H,3,GREEN); rect(x+12,y,22,20,GREEN); snprintf(buf,sizeof buf,"%d",s+1); text(x+17,y-1,0.75f,(GXColor){10,30,10,255},buf); }
        if(pos==u->cursor)frame_rect(x+8,y-4,THUMB_W+8,THUMB_H+8+15,3,GOLD);
        text_center(x+CELL_W/2,y+THUMB_H+1,0.55f,CELL_W-6,pos==u->cursor?WHITE:DIM,ix->fig[fid].label);
    }
    /* scroll position */
    { int rows=(ix->nview+GRID_COLS-1)/GRID_COLS; float th=GRID_ROWS*CELL_H; rect(626,GY0,6,th,(GXColor){40,44,70,255});
      rect(626,GY0+th*u->top_row/rows,6,th*GRID_ROWS/rows,DIM); }
    /* name of the highlighted figure */
    text_fit(20,GY0+GRID_ROWS*CELL_H+2,0.75f,410,WHITE,ix->fig[ui_cursor_id(u)].name);
    /* loadout bar */
    for(i=0;i<LO_SLOTS;i++){
        float x=16+i*38,y=406;
        rect(x,y,34,34,(GXColor){38,42,66,255});
        if(u->slots[i]!=LO_EMPTY)draw_thumb(u->slots[i],x,y,34,34,WHITE);
        if(i==u->active)frame_rect(x-2,y-2,38,38,2,GOLD);
        snprintf(buf,sizeof buf,"%d",i+1); text(x+2,y+34,0.42f,i==u->active?GOLD:DIM,buf);
    }
    text(16,452,0.5f,DIM,"A add/remove   B clear slot   1/2 pick slot   +/- section   HOME save + exit");
    if(status&&*status)text_fit(440,GY0+GRID_ROWS*CELL_H+6,0.6f,190,status_col,status);
}

static int choose_game(const index_t *ix){
    int sel=0,p,i;
    for(;;){
        u32 down; WPAD_ScanPads(); down=WPAD_ButtonsDown(0)|WPAD_ButtonsDown(1)|WPAD_ButtonsDown(2)|WPAD_ButtonsDown(3);
        if(down&WPAD_BUTTON_UP)  sel=(sel+ix->nprof-1)%ix->nprof;
        if(down&WPAD_BUTTON_DOWN)sel=(sel+1)%ix->nprof;
        if(down&WPAD_BUTTON_A)   return sel;
        if(down&WPAD_BUTTON_HOME)exit(0);
        frame_begin();
        rect(0,0,640,42,PANEL); text(16,8,0.95f,GOLD,"SKYLANDERS LOADOUT");
        text(60,110,0.9f,WHITE,"Which game are you playing?");
        for(p=0;p<ix->nprof;p++){
            char buf[96]; int count=0; float y=170+p*70;
            for(i=0;i<ix->n;i++) if(ix->fig[i].profiles&(1u<<p))count++;
            rect(60,y,520,56,p==sel?(GXColor){60,66,110,255}:PANEL);
            if(p==sel)frame_rect(60,y,520,56,3,GOLD);
            text(80,y+12,0.9f,p==sel?GOLD:WHITE,ix->prof_name[p]);
            snprintf(buf,sizeof buf,"%d figures",count); text(420,y+18,0.65f,DIM,buf);
        }
        text(60,420,0.6f,DIM,"D-pad up/down   A choose   HOME exit");
        frame_end();
    }
}

int main(int argc,char **argv){
    static index_t ix; static ui_t ui; static uint16_t saved[LO_SLOTS];
    uint8_t *itxt,*cat=NULL,*lo; size_t n,cn,ln; int i,rc,game; char status[96]=""; GXColor scol=DIM; int status_frames=0;
    video_init(); WPAD_Init(); WPAD_SetDataFormat(WPAD_CHAN_ALL,WPAD_FMT_BTNS);
    if(!fatInitDefault()){ error_screen("Could not read the SD card.",NULL,NULL); }
    if(font_load()!=0){ for(;;){ WPAD_ScanPads(); if(WPAD_ButtonsDown(0)&WPAD_BUTTON_HOME)exit(0); VIDEO_WaitVSync(); } } /* no font: cannot show text at all */
    itxt=load_file(DIR_LAUN "index.txt",&n,0);
    if(!itxt)error_screen("Missing sd:/skylanders/launcher/index.txt","Run make_assets.py on your PC and copy the","launcher folder to the SD card (see README).");
    if(idx_parse((char*)itxt,&ix)!=0)error_screen("index.txt is damaged.","Run make_assets.py again.",NULL);
    cat=load_file(DIR_E11 "catalog.bin",&cn,0);
    if(!cat)error_screen("Missing sd:/skylanders/e11/catalog.bin","Set up your figure library first.",NULL);
    rc=idx_check_catalog(&ix,cat,cn);
    if(rc<0)error_screen("Your figure library changed since the","launcher pictures were made.","Run make_assets.py again so they match.");
    if(thumbs_open()!=0)error_screen("Missing or damaged thumbs.bin.","Run make_assets.py again.",NULL);
    game=-1;                                            /* the Homebrew Channel icon says which game: "swap" or "trap" */
    if(argc>1){ if(!strcmp(argv[1],"swap"))game=0; else if(!strcmp(argv[1],"trap"))game=1; }
    if(game<0||game>=ix.nprof)game=ix.nprof>1?choose_game(&ix):0;
    if(idx_build_view(&ix,game)==0)error_screen("No figures are listed for this game.","Run make_assets.py again.",NULL);
    for(i=0;i<LO_SLOTS;i++)saved[i]=LO_EMPTY;
    { char path[64]; snprintf(path,sizeof path,DIR_E11 "loadout-g%d.bin",game);
      lo=load_file(path,&ln,0); if(lo&&ln>=LO_FILE_SIZE)lo_unpack(lo,saved,ix.n); }
    ui_init(&ui,&ix,saved);
    for(;;){
        u32 down; int flags=0;
        WPAD_ScanPads(); down=WPAD_ButtonsDown(0)|WPAD_ButtonsDown(1)|WPAD_ButtonsDown(2)|WPAD_ButtonsDown(3);
        if(down&WPAD_BUTTON_UP)   flags|=ui_key(&ui,K_UP);
        if(down&WPAD_BUTTON_DOWN) flags|=ui_key(&ui,K_DOWN);
        if(down&WPAD_BUTTON_LEFT) flags|=ui_key(&ui,K_LEFT);
        if(down&WPAD_BUTTON_RIGHT)flags|=ui_key(&ui,K_RIGHT);
        if(down&WPAD_BUTTON_A)    flags|=ui_key(&ui,K_A);
        if(down&WPAD_BUTTON_B)    flags|=ui_key(&ui,K_B);
        if(down&WPAD_BUTTON_PLUS) flags|=ui_key(&ui,K_PLUS);
        if(down&WPAD_BUTTON_MINUS)flags|=ui_key(&ui,K_MINUS);
        if(down&WPAD_BUTTON_1)    flags|=ui_key(&ui,K_1);
        if(down&WPAD_BUTTON_2)    flags|=ui_key(&ui,K_2);
        if(down&WPAD_BUTTON_HOME) flags|=ui_key(&ui,K_HOME);
        if(flags&UI_CHANGED){
            if(write_loadout(ui.slots,game)==0){ snprintf(status,sizeof status,"Saved"); scol=GREEN; }
            else { snprintf(status,sizeof status,"Could not write loadout.bin - is the SD card locked?"); scol=RED; }
            status_frames=120;
        }
        if(flags&UI_EXIT){ write_loadout(ui.slots,game); exit(0); }
        if(status_frames>0&&--status_frames==0)status[0]=0;
        frame_begin(); draw_ui(&ui,ix.prof_name[game],status,scol); frame_end();
    }
    return 0;
}
