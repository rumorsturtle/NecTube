/* проверка версии и безопасная замена yt-dlp/qjs */
#define UPD_DIR "/anefzaoui/mdm-win7-helpers/releases"
static const char *UPD[2]={"yt-dlp_x86.exe","qjs_x86.exe"};
typedef int (*Get)(const char *path,const char *dest);
typedef int (*Hash)(const char *file,char *hex65);
static int has(const char *f){ FILE *h=fopen(f,"rb"); if(h) fclose(h); return h!=0; }
static int tagFrom(const char *atom,char *tag){ const char *p=strstr(atom,"releases/tag/yt-dlp-"); if(!p) return 0; p+=13;
  size_t n=strspn(p,"abcdefghijklmnopqrstuvwxyz0123456789.-"); if(n<8||n>40) return 0; memcpy(tag,p,n); tag[n]=0; return 1; }
static int sumFor(const char *s,const char *name,char *hex){ char k[64]; snprintf(k,64,"  %s",name); size_t len=strlen(k);
  for(const char *p=s;(p=strstr(p,k));p+=len){ if(p[len]&&p[len]!='\r'&&p[len]!='\n') continue; if(p-s<64) continue;
    if(strspn(p-64,"0123456789abcdef")<64) continue; memcpy(hex,p-64,64); hex[64]=0; return 1; } return 0; }
/* 0 успех, 1 не скачалось, 2 не та контрольная сумма, 3 не удалось заменить */
static int install(const char *tag,const char *sums,Get get,Hash hash){
  char tmp[2][64], old[2][64], url[200], want[65], got[65]; int err=0, had[2]={0};
  for(int i=0;i<2;i++){ snprintf(tmp[i],64,"%s.new",UPD[i]); snprintf(old[i],64,"%s.old",UPD[i]); remove(tmp[i]); }
  for(int i=0;i<2&&!err;i++){ snprintf(url,200,UPD_DIR "/download/%s/%s",tag,UPD[i]);
    if(!sumFor(sums,UPD[i],want)) err=2; else if(!get(url,tmp[i])) err=1; else if(!hash(tmp[i],got)||strcmp(got,want)) err=2; }
  for(int i=0;i<2&&!err;i++){ had[i]=has(UPD[i]);
    if(had[i]&&!mv(UPD[i],old[i])) err=3;
    else if(!mv(tmp[i],UPD[i])) err=3;
    if(err) for(int k=i;k>=0;k--){ if(had[k]&&has(old[k])) mv(old[k],UPD[k]); } }
  for(int i=0;i<2;i++) remove(tmp[i]);
  return err; }
static int rollback(void){ char old[2][64]; for(int i=0;i<2;i++){ snprintf(old[i],64,"%s.old",UPD[i]); if(!has(old[i])) return 0; }
  int ok=1; for(int i=0;i<2;i++){ if(has(UPD[i])) ok&=mv(UPD[i],"swap.tmp"); ok&=mv(old[i],UPD[i]); if(has("swap.tmp")) ok&=mv("swap.tmp",old[i]); } return ok; }
