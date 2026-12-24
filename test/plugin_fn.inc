static void e12_loadout_read(void){
 const char *s="fat0:/skylanders/e11/loadout.bin";u32 i,k=0,n=0,count=v4_be32(e11_catalog+4);
 e12_lo_n=0;e12_lo_i=0;
 while(*s)e11_path[k++]=*s++;
 e11_path[k]=0;os_sync_after_write(e11_path,96);
 if(e11_read(e12_lo_raw,64)<0)return;
 if(v4_be32(e12_lo_raw)!=0x4531324cu||v4_be32(e12_lo_raw+4)!=1u||
    v4_be32(e12_lo_raw+60)!=e11_hash(e12_lo_raw,60))return;
 for(i=0;i<16;i++){u32 id=((u32)e12_lo_raw[16+i*2]<<8)|e12_lo_raw[17+i*2];
  if(id<count){e12_lo_ui[n]=(u8)i;e12_lo_id[n]=(u16)id;n++;}
 }
 e12_lo_n=n;
}
