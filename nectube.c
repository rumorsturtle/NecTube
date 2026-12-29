#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <commctrl.h>
#include <time.h>
#include <winhttp.h>
#define INI L".\\nectube.ini"
static wchar_t seen[200000]; static int flt; static char *feed; static HFONT bold;
#define WM_HOME (WM_APP+2)
static int home, refreshing, sortCol=-1, sortDir;
static COLORREF CC[11]={0,RGB(255,150,150),RGB(255,190,110),RGB(255,240,90),RGB(150,225,130),RGB(130,220,235),RGB(150,180,255),RGB(215,165,245),RGB(255,165,210),RGB(195,195,195),RGB(205,175,135)};
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#define WM_DONE (WM_APP+1)
#define MAXI 1000
typedef struct { wchar_t id[64], cid[64], chan[128], title[300], dur[16], date[16]; int color, cnt; } Item;
static Item it[MAXI]; static volatile int cancel, playing; static int n, mode /*0 video,1 subs*/, busy, job, fastOk=1;
static HWND w, ed, lb, st, btn[5];
static wchar_t cmd[4096], cmd2[4096], vurl[512], curCid[64], base[500], lastQ[500]; static int tab, from=1; static HWND bMore, bTab;
static Item cur; static DWORD t0;

static wchar_t *run(const wchar_t *c){
  SECURITY_ATTRIBUTES sa={sizeof sa,0,TRUE}; HANDLE r,wr; CreatePipe(&r,&wr,&sa,0);
  SetHandleInformation(r,HANDLE_FLAG_INHERIT,0);
  STARTUPINFOW si={sizeof si}; PROCESS_INFORMATION pi; si.dwFlags=STARTF_USESTDHANDLES; si.hStdOutput=wr; si.hStdError=wr;
  wchar_t b[4096]; wcscpy(b,c);
  if(!CreateProcessW(0,b,0,0,TRUE,CREATE_NO_WINDOW,0,0,&si,&pi)){CloseHandle(r);CloseHandle(wr);return _wcsdup(L"ERROR: не найден yt-dlp_x86.exe рядом с программой");}
  CloseHandle(wr);
  size_t len=0,cap=65536; char *a=malloc(cap); DWORD g;
  while(ReadFile(r,a+len,cap-len-1,&g,0)&&g){len+=g; if(cap-len<4096) a=realloc(a,cap*=2);}
  a[len]=0; CloseHandle(r); CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
  int k=MultiByteToWideChar(CP_UTF8,0,a,-1,0,0); wchar_t *o=malloc(k*2);
  MultiByteToWideChar(CP_UTF8,0,a,-1,o,k); free(a); return o;
}
static wchar_t ppath[MAX_PATH], res[400]; static const wchar_t *phase=L"Работаю, подождите..."; static HANDLE jobObj;
#define VID L"tmp\\video.mp4"
#define DV L"tmp\\dash.mp4"
#define DA L"tmp\\dash.m4a"
static int quality=2, forceAudio; static HWND combo; /* 144,240,360,480,audio */
static ULONGLONG sizeOf(const wchar_t *n){ WIN32_FILE_ATTRIBUTE_DATA d; if(!GetFileAttributesExW(n,GetFileExInfoStandard,&d))return 0; return ((ULONGLONG)d.nFileSizeHigh<<32)|d.nFileSizeLow; }
static void clean(void){ DeleteFileW(VID); DeleteFileW(VID L".ytdl"); DeleteFileW(DV); DeleteFileW(DA); DeleteFileW(L"tmp\\log.txt"); }
/* можно открывать растущий MP4, когда заголовок moov скачан целиком */
static int ready(void){
  HANDLE f=CreateFileW(VID,GENERIC_READ,7,0,OPEN_EXISTING,0,0); if(f==INVALID_HANDLE_VALUE) return 0;
  ULONGLONG off=0,have=sizeOf(VID); int r=0; LARGE_INTEGER li; DWORD g; unsigned char h[8];
  while(off+8<=have){ li.QuadPart=off; SetFilePointerEx(f,li,0,FILE_BEGIN); if(!ReadFile(f,h,8,&g,0)||g<8) break;
    ULONGLONG z=((ULONGLONG)h[0]<<24)|(h[1]<<16)|(h[2]<<8)|h[3];
    if(!memcmp(h+4,"moov",4)){ r=have>=off+z+(4<<20); break; }
    if(!memcmp(h+4,"mdat",4)||z<8) break; off+=z; }
  CloseHandle(f); return r;
}
static HANDLE spawn(wchar_t *c,HANDLE out,DWORD flags){
  STARTUPINFOW si={sizeof si}; PROCESS_INFORMATION pi; if(out){si.dwFlags=STARTF_USESTDHANDLES; si.hStdOutput=out; si.hStdError=out;}
  if(!CreateProcessW(0,c,0,0,out!=0,flags|CREATE_SUSPENDED,0,0,&si,&pi)) return 0;
  if(out) AssignProcessToJobObject(jobObj,pi.hProcess);
  ResumeThread(pi.hThread); CloseHandle(pi.hThread); return pi.hProcess;
}
static void readLog(char *b,int max){ DWORD g=0; HANDLE f=CreateFileW(L"tmp\\log.txt",GENERIC_READ,7,0,OPEN_EXISTING,0,0);
  if(f!=INVALID_HANDLE_VALUE){ DWORD z=GetFileSize(f,0); if(z>(DWORD)max-1) SetFilePointer(f,z-(max-1),0,FILE_BEGIN); ReadFile(f,b,max-1,&g,0); CloseHandle(f);} b[g]=0; }
static int playJob(void){
  static char log[8000]; ULARGE_INTEGER fr; const ULONGLONG GB=1ULL<<30;
  CreateDirectoryW(L"tmp",0); clean();
  if(!GetDiskFreeSpaceExW(L"tmp",&fr,0,0) || fr.QuadPart<GB+(50<<20)){ wcscpy(res,L"Не хватает места на диске (нужно оставить 1 ГБ свободным)"); return 0; }
  ULONGLONG room=fr.QuadPart-GB, lim=room>4*GB?4*GB:room;
  int q=forceAudio?4:quality, grow=q==2; HANDLE dl=0; wchar_t c[2048], fmt[200];
  if(q==4) wcscpy(fmt,L"-f ba[ext=m4a] -o " DA);
  else if(grow) wcscpy(fmt,L"-f b[ext=mp4]/b -S res:360 -o " VID);
  else _snwprintf(fmt,200,L"-f \"bv[height<=%d][vcodec^=avc1],ba[ext=m4a]\" -o tmp\\dash.%%(ext)s",q==0?144:q==1?240:q==5?360:480);
  int fast0=fastOk, fell=0;
 again:
  for(int t=fastOk?0:1;t<2;t++){
    clean();
    SECURITY_ATTRIBUTES sa={sizeof sa,0,TRUE};
    HANDLE f=CreateFileW(L"tmp\\log.txt",GENERIC_WRITE,7,&sa,CREATE_ALWAYS,0,0);
    jobObj=CreateJobObjectW(0,0);
    _snwprintf(c,2048,L"yt-dlp_x86.exe --encoding utf-8 --no-playlist --no-part --no-continue --no-mtime --max-filesize %uM --match-filter !is_live %ls %ls \"%ls\"",
      (unsigned)(lim>>20), t?L"--js-runtimes quickjs:qjs_x86.exe":L"--extractor-args youtube:player_client=android_vr", fmt, vurl);
    phase=fell==2?L"Выбранное качество не скачалось, пробую 360p...":fell?L"Готовый 360p не скачался, загружаю отдельными дорожками...":grow?L"Загрузка начала ролика...":L"Загрузка целиком, потом откроется плеер...";
    dl=spawn(c,f,CREATE_NO_WINDOW|CREATE_BREAKAWAY_FROM_JOB); if(!dl) dl=spawn(c,f,CREATE_NO_WINDOW);
    CloseHandle(f);
    if(!dl){ wcscpy(res,L"Не найден yt-dlp_x86.exe рядом с программой"); return 0; }
    int ok;
    if(grow){ while(WaitForSingleObject(dl,700)==WAIT_TIMEOUT && !ready()); ok=sizeOf(VID)>0; }
    else { WaitForSingleObject(dl,INFINITE); DWORD ex=1; GetExitCodeProcess(dl,&ex); ok=!ex && sizeOf(DA) && (q==4||sizeOf(DV)); }
    if(cancel){ TerminateProcess(dl,1); WaitForSingleObject(dl,5000); CloseHandle(dl); CloseHandle(jobObj);
      for(int k=0;k<10;k++){ clean(); if(!sizeOf(VID)&&!sizeOf(DV)&&!sizeOf(DA)) break; Sleep(500); }
      wcscpy(res,L"Загрузка отменена"); return 0; }
    if(ok) break;
    CloseHandle(dl); CloseHandle(jobObj); dl=0; readLog(log,sizeof log);
    char *m=strstr(log,"larger than max-filesize");
    if(m){ unsigned long long need=0; char *p=strchr(m,'('); if(p) need=strtoull(p+1,0,10);
      _snwprintf(res,400,L"Не хватает места: ролику нужно %u МБ, доступно %u МБ (лимит 4 ГБ). Выберите качество ниже",(unsigned)(need>>20),(unsigned)(lim>>20)); return 0; }
    if(strstr(log,"does not pass filter")){ wcscpy(res,L"Прямые эфиры не поддерживаются"); return 0; }
    if(t==0) fastOk=0;
  }
  if(!dl && grow){ grow=0; fell=1; fastOk=fast0; wcscpy(fmt,L"-f \"bv[height<=360][vcodec^=avc1],ba[ext=m4a]\" -o tmp\\dash.%(ext)s"); goto again; }
  if(!dl && !grow && !fell && q!=4){ grow=1; fell=2; fastOk=fast0; wcscpy(fmt,L"-f b[ext=mp4]/b -S res:360 -o " VID); goto again; }
  if(!dl){ char *e=strstr(log,"ERROR"); if(!MultiByteToWideChar(CP_UTF8,0,e?e:"Не удалось скачать видео",-1,res,400)) wcscpy(res,L"Не удалось скачать видео"); return 0; }
  wchar_t m1[MAX_PATH], m2[MAX_PATH], pc[4*MAX_PATH];
  GetFullPathNameW(q==4?DA:grow?VID:DV,MAX_PATH,m1,0); GetFullPathNameW(DA,MAX_PATH,m2,0);
  if(q!=4&&!grow) _snwprintf(pc,4*MAX_PATH,L"\"%ls\" \"%ls\" /dub \"%ls\" /new /play",ppath,m1,m2);
  else _snwprintf(pc,4*MAX_PATH,L"\"%ls\" \"%ls\" /new /play",ppath,m1);
  playing=1; HANDLE pl=spawn(pc,0,0); int ok=pl!=0;
  if(ok){ phase=L"Плеер открыт. Чтобы выбрать другое, закройте его."; WaitForSingleObject(pl,INFINITE); CloseHandle(pl); playing=0; }
  TerminateJobObject(jobObj,0); WaitForSingleObject(dl,5000); CloseHandle(dl); CloseHandle(jobObj);
  for(int k=0;k<10;k++){ clean(); if(!sizeOf(VID)&&!sizeOf(DV)&&!sizeOf(DA)) break; Sleep(500); }
  wcscpy(res,ok?L"Плеер закрыт, временные файлы удалены":L"Плеер не запустился"); return ok;
}
static char *rss(const wchar_t *out){
  const wchar_t *p=wcsstr(out,L"|UC"); if(!p) return 0; wchar_t cid[40]={0}, path[120]; wcsncpy(cid,p+1,wcscspn(p+1,L"|")<39?wcscspn(p+1,L"|"):39);
  _snwprintf(path,120,L"/feeds/videos.xml?channel_id=%ls",cid);
  HINTERNET a=WinHttpOpen(L"Mozilla/5.0",0,0,0,0), c=0, r=0; char *b=0; DWORD tls=0x800, code=0, cl=4, g=0, len=0;
  if(a){ WinHttpSetOption(a,WINHTTP_OPTION_SECURE_PROTOCOLS,&tls,4); WinHttpSetTimeouts(a,10000,10000,10000,10000); c=WinHttpConnect(a,L"www.youtube.com",443,0); }
  if(c) r=WinHttpOpenRequest(c,L"GET",path,0,0,0,WINHTTP_FLAG_SECURE);
  if(r&&WinHttpSendRequest(r,0,0,0,0,0,0)&&WinHttpReceiveResponse(r,0)&&WinHttpQueryHeaders(r,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,0,&code,&cl,0)&&code==200){
    b=calloc(1,262144); while(len<262000&&WinHttpReadData(r,b+len,262000-len,&g)&&g) len+=g; }
  if(r)WinHttpCloseHandle(r); if(c)WinHttpCloseHandle(c); if(a)WinHttpCloseHandle(a); return b;
}
static void exact(Item *x){ char k[100],id[64]; WideCharToMultiByte(CP_UTF8,0,x->id,-1,id,64,0,0); snprintf(k,100,"<yt:videoId>%s</yt:videoId>",id);
  char *p=feed?strstr(feed,k):0; if(p) p=strstr(p,"<published>"); if(p){ p+=11; _snwprintf(x->date,16,L"%.2hs.%.2hs.%.4hs",p+8,p+5,p); x->date[15]=0; } }
static DWORD WINAPI worker(void *x){
  if(job==1){ wchar_t *a=run(cmd), *d=run(cmd2); free(feed); feed=*base?rss(a):0; PostMessageW(w,WM_DONE,(WPARAM)d,(LPARAM)a); }
  else { int ok=playJob(); PostMessageW(w,WM_DONE,ok,0); }
  return 0;
}
static void status(const wchar_t *s){ SetWindowTextW(st,s); }
static void start(int j){ busy=1; cancel=0; playing=0; job=j; phase=L"Работаю, подождите..."; t0=GetTickCount(); status(L"Работаю, подождите..."); SetTimer(w,1,1000,0); CloseHandle(CreateThread(0,0,worker,0,0,0)); }
static void start(int j);
static int isSearch; static wchar_t srch[2600];
/* адрес поиска, как на сайте: запрос в UTF-8 с %XX */
static void searchUrl(const wchar_t *q,wchar_t *out){ char u[800]; int k=WideCharToMultiByte(CP_UTF8,0,q,wcslen(q)>250?250:(int)wcslen(q),u,799,0,0); u[k]=0;
  wchar_t *d=out+_snwprintf(out,60,L"https://www.youtube.com/results?search_query=");
  for(unsigned char *p=(unsigned char*)u;*p;p++){ if((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')) *d++=*p; else if(*p==' ') *d++=L'+'; else d+=_snwprintf(d,4,L"%%%02X",*p); } *d=0; }
static void listCmd(const wchar_t *target,int first){
  from=first; wcsncpy(lastQ,target,499);
  _snwprintf(cmd,4096,L"yt-dlp_x86.exe --encoding utf-8 --no-warnings --flat-playlist -I %d:%d --extractor-args youtube:lang=ru --print \"%%(id)s|%%(channel_id,playlist_channel_id)s|%%(channel,playlist_channel)s|%%(duration_string)s|%%(title)s\" \"%ls\"",first,first+39,target);
  _snwprintf(cmd2,4096,L"yt-dlp_x86.exe --encoding utf-8 --no-warnings --flat-playlist -I %d:%d --extractor-args youtubetab:approximate_date --print \"%%(id)s|%%(timestamp)s\" \"%ls\"",first,first+39,target);
  start(1);
}
static void listChan(int first){ isSearch=0; wchar_t u[560]; _snwprintf(u,560,L"%ls/%ls",base,tab?L"streams":L"videos"); SetWindowTextW(bTab,tab?L"Ролики":L"Трансляции"); listCmd(u,first); }
static void setBase(const wchar_t *u){ wcsncpy(base,u,499); wchar_t *q=wcschr(base,L'?'); if(q)*q=0;
  const wchar_t *t[4]={L"/videos",L"/streams",L"/featured",L"/"}; for(int i=0;i<4;i++){ size_t n_=wcslen(base),k=wcslen(t[i]); if(n_>k&&!wcscmp(base+n_-k,t[i])) base[n_-k]=0; } }
static void field(wchar_t *d,int max,const wchar_t *s){ wcsncpy(d,s,max-1); d[max-1]=0; }
static int parse(wchar_t *line,Item *x,int withDur){
  wchar_t *p[5]={line}; int k=withDur?5:4; for(int i=1;i<k;i++){ p[i]=wcschr(p[i-1],L'|'); if(!p[i])return 0; *p[i]++=0; }
  field(x->id,64,p[0]); field(x->cid,64,p[1]); field(x->chan,128,p[2]); field(x->title,300,p[k-1]);
  field(x->dur,16,withDur&&wcscmp(p[3],L"NA")?p[3]:L""); x->date[0]=0; return 1;
}
static char durs[400000]; static CRITICAL_SECTION cs;
static char *known(const char *id){ char k[40]; snprintf(k,40,"\n%s|",id); char *p=strstr(durs,k); return p?p+strlen(k):0; }
static void remember(const char *id,const char *d){ EnterCriticalSection(&cs); size_t z=strlen(durs);
  if(*d&&!known(id)&&z+60<sizeof durs){ snprintf(durs+z,60,"\n%s|%s",id,d); FILE *f=fopen("dur.txt","ab"); if(f){ fputs(durs+z,f); fclose(f); } } LeaveCriticalSection(&cs); }
static void lookup(Item *x){ char id[64]; WideCharToMultiByte(CP_UTF8,0,x->id,-1,id,64,0,0); char *p=known(id);
  if(p){ int i=0; while(i<15&&p[i]&&p[i]!='\n'){ x->dur[i]=p[i]; i++; } x->dur[i]=0; } }
static void cell(int row,int col,const wchar_t *t){ LVITEMW v={0}; v.iSubItem=col; v.pszText=(wchar_t*)t; SendMessageW(lb,LVM_SETITEMTEXTW,row,(LPARAM)&v); }
static void clear(void){ n=0; home=0; sortCol=-1; SendMessageW(lb,LVM_DELETEALLITEMS,0,0); }
static void addRow(int i){ Item *x=&it[i]; if(flt&&x->color!=flt) return; LVITEMW v={0}; v.mask=LVIF_TEXT|LVIF_PARAM; v.iItem=100000; v.lParam=i; v.pszText=x->date;
  int r=SendMessageW(lb,LVM_INSERTITEMW,0,(LPARAM)&v); cell(r,1,x->title); cell(r,2,x->chan); cell(r,3,x->dur); }
static void showItem(void){ Item *x=&it[n]; x->cnt=0;
  if(mode){ x->cnt=GetPrivateProfileIntW(L"new",x->cid,0,INI); x->dur[0]=0; if(x->cnt){ size_t z=wcslen(x->title); _snwprintf(x->title+z,299-z,L"  (%d%ls)",x->cnt,x->cnt>=15?L"+":L""); x->title[299]=0; } }
  else if(!x->dur[0]) lookup(x); else { char id[64],d[16]; WideCharToMultiByte(CP_UTF8,0,x->id,-1,id,64,0,0); WideCharToMultiByte(CP_UTF8,0,x->dur,-1,d,16,0,0); remember(id,d); } x->color=GetPrivateProfileIntW(L"colors",x->cid,0,INI); if(x->color<0||x->color>10) x->color=0; if(!mode&&!x->date[0]) wcscpy(x->date,L"~"); addRow(n); n++; }
static void refill(void){ SendMessageW(lb,LVM_DELETEALLITEMS,0,0); for(int i=0;i<n;i++) addRow(i); }
static int sel(void){ LVITEMW v={0}; v.mask=LVIF_PARAM; v.iItem=SendMessageW(lb,LVM_GETNEXTITEM,(WPARAM)-1,LVNI_SELECTED); if(v.iItem<0||!SendMessageW(lb,LVM_GETITEMW,0,(LPARAM)&v)) return -1; return v.lParam; }
static void fmtDate(const wchar_t *ts,wchar_t *d){
  time_t t=(time_t)wcstoll(ts,0,10); struct tm *m=localtime(&t); if(t<=0||!m) return;
  _snwprintf(d,16,L"~%02d.%02d.%04d",m->tm_mday,m->tm_mon+1,m->tm_year+1900);
  d[15]=0; }
static void save(const char *f,const Item *x){
  wchar_t s[640]; char u[2000]; _snwprintf(s,640,L"%ls|%ls|%ls|%ls\n",x->id,x->cid,x->chan,x->title);
  WideCharToMultiByte(CP_UTF8,0,s,-1,u,2000,0,0); FILE *h=fopen(f,"ab"); if(h){fputs(u,h);fclose(h);}
}
static void load(const char *f,int subs){ base[0]=0; isSearch=0;
  static char l[MAXI][2000]; int c=0; FILE *h=fopen(f,"rb"); clear(); mode=subs;
  if(h){ while(fgets(l[c%MAXI],2000,h)) c++; fclose(h); }
  for(int k=0;k<c&&k<MAXI;k++){ wchar_t s[700]; int i=subs?(c>MAXI?c-MAXI:0)+k:c-1-k;
    if(!MultiByteToWideChar(CP_UTF8,0,l[i%MAXI],-1,s,700)) continue; s[wcscspn(s,L"\r\n")]=0;
    if(!parse(s,&it[n],0)) continue; if(!subs){ int j=0; while(j<n&&wcscmp(it[j].id,it[n].id)) j++; if(j<n) continue; } if(subs){ it[n].date[0]=0; wcscpy(it[n].title,it[n].chan); it[n].chan[0]=0; showItem(); wcscpy(it[n-1].chan,it[n-1].title); } else showItem(); }
  status(n?(subs?L"Подписки: двойной щелчок по каналу":L"История просмотра"):L"Пока пусто");
}
static int wantAudio;
static void plsUrl(const wchar_t *f,wchar_t *u){
  char b[4096]; DWORD g=0; u[0]=0; HANDLE h=CreateFileW(f,GENERIC_READ,7,0,OPEN_EXISTING,0,0); if(h==INVALID_HANDLE_VALUE) return;
  ReadFile(h,b,sizeof b-1,&g,0); CloseHandle(h); b[g]=0;
  char *p=strstr(b,"File1="); if(!p) return; p+=6; p[strcspn(p,"\r\n")]=0;
  if(!MultiByteToWideChar(CP_UTF8,0,p,-1,u,512)) u[0]=0;
}
static int player(wchar_t *p){
  GetPrivateProfileStringW(L"p",L"player",L"",p,MAX_PATH,L".\\nectube.ini");
  if(*p && GetFileAttributesW(p)!=INVALID_FILE_ATTRIBUTES) return 1;
  *p=0; OPENFILENAMEW o={sizeof o}; o.hwndOwner=w; o.lpstrFilter=L"Программы\0*.exe\0"; o.lpstrFile=p; o.nMaxFile=MAX_PATH;
  o.lpstrTitle=L"Укажите MPC-BE (mpc-be.exe)"; o.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
  if(!GetOpenFileNameW(&o)) return 0;
  WritePrivateProfileStringW(L"p",L"player",p,L".\\nectube.ini"); return 1;
}
static void play(const Item *x,const wchar_t *link){ int au=wantAudio; wantAudio=0; Item sel_={0}; wchar_t url[512]=L"";
  if(x) sel_=*x; else field(url,512,link);
  if(!player(ppath)) return; forceAudio=au;
  if(x){cur=sel_; _snwprintf(vurl,511,L"https://www.youtube.com/watch?v=%ls",cur.id);} else {cur.id[0]=0; field(vurl,512,url);}
  for(wchar_t *p=vurl;*p;p++) if(*p==L'"'||*p==L' ') { *p=0; break; }
  start(2);
}
static void open_(void){
  int i=sel(); if(busy||i<0||i>=n) return;
  if(mode){ SYSTEMTIME t; GetSystemTime(&t); wchar_t now[24]; _snwprintf(now,24,L"%04d-%02d-%02dT%02d:%02d:%02d",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
    WritePrivateProfileStringW(L"open",it[i].cid,now,INI); WritePrivateProfileStringW(L"new",it[i].cid,L"0",INI); wchar_t u[200]; _snwprintf(u,200,L"https://www.youtube.com/channel/%ls/videos",it[i].cid); field(curCid,64,it[i].cid); setBase(u); tab=0; listChan(1); }
  else play(&it[i],0);
}
static void go(void){
  wchar_t q[400]; GetWindowTextW(ed,q,400); if(busy||!*q) return;
  for(wchar_t *p=q;*p;p++) if(*p==L'"') *p=L' ';
  if(!wcsncmp(q,L"http",4)){ if(wcsstr(q,L"/@")||wcsstr(q,L"/channel/")) { setBase(q); tab=wcsstr(q,L"/streams")!=0; listChan(1); } else play(0,q); }
  else { searchUrl(q,srch); base[0]=0; isSearch=1; listCmd(srch,1); }
}
static void subscribe(void){
  int i=sel(); if(i<0||i>=n||wcsncmp(it[i].cid,L"UC",2)){status(L"Выберите в списке ролик");return;}
  FILE *h=fopen("subs.txt","rb"); char l[2000],id[64]; WideCharToMultiByte(CP_UTF8,0,it[i].cid,-1,id,64,0,0);
  if(h){ while(fgets(l,2000,h)) if(strstr(l,id)){fclose(h);status(L"Уже в подписках");return;} fclose(h); }
  save("subs.txt",&it[i]); status(L"Подписка добавлена");
}
static void drop(const char *file,const wchar_t *id);
static void see(const wchar_t *id){ if(wcslen(seen)+70<200000){ wcscat(seen,id); wcscat(seen,L"|"); } }
static void done(wchar_t *o,WPARAM w1){
  int ok=(int)w1; busy=0; KillTimer(w,1); wchar_t msg[300]; int sec=(GetTickCount()-t0)/1000;
  if(job==1){ if(from==1) clear(); mode=0; int old=n, c=0; static Item tmp[40];
    msg[0]=0;
    for(wchar_t *l=o;l&&*l;){ wchar_t *e=wcschr(l,L'\n'); if(e)*e++=0; l[wcscspn(l,L"\r")]=0;
      if(!wcsncmp(l,L"ERROR",5)) field(msg,300,l); else if(c<40&&parse(l,&tmp[c],1)&&wcslen(tmp[c].id)==11){ c++; } l=e; }
    wchar_t *d=(wchar_t*)w1;
    for(wchar_t *l=d;l&&*l;){ wchar_t *e=wcschr(l,L'\n'); if(e)*e++=0; l[wcscspn(l,L"\r")]=0;
      wchar_t *bar=wcschr(l,L'|'); if(bar){ *bar++=0; if(wcscmp(bar,L"NA")) for(int i=0;i<c;i++) if(!wcscmp(tmp[i].id,l)) fmtDate(bar,tmp[i].date); } l=e; }
    free(d);
    for(int i=0;i<c&&n<MAXI;i++){ it[n]=tmp[i]; exact(&it[n]); showItem(); }
    if(n>old){ _snwprintf(msg,300,L"Показано: %d (%d с)%ls",n,sec,*base&&!feed?L". RSS недоступен, даты приблизительные":L""); } else if(!*msg) wcscpy(msg,L"Больше ничего нет");
    status(msg);
  } else { if(ok&&cur.id[0]){ drop("history.txt",cur.id); save("history.txt",&cur); see(cur.id); InvalidateRect(lb,0,TRUE); } status(res); }
  free(o);
}
static void drop(const char *file,const wchar_t *id){
  FILE *f=fopen(file,"rb"), *t=fopen("drop.tmp","wb"); char l[2000], k[70]; WideCharToMultiByte(CP_UTF8,0,id,-1,k,64,0,0); strcat(k,"|");
  if(f&&t) while(fgets(l,2000,f)) if(strncmp(l,k,strlen(k))) fputs(l,t);
  if(f)fclose(f); if(t)fclose(t); wchar_t wf[40]; _snwprintf(wf,40,L"%hs",file); MoveFileExW(L"drop.tmp",wf,MOVEFILE_REPLACE_EXISTING); }
static HBITMAP swatch(COLORREF c){ HDC d=GetDC(0), m=CreateCompatibleDC(d); HBITMAP b=CreateCompatibleBitmap(d,28,14); SelectObject(m,b);
  RECT r={0,0,28,14}; HBRUSH h=CreateSolidBrush(c); FillRect(m,&r,h); FrameRect(m,&r,GetStockObject(BLACK_BRUSH)); DeleteObject(h); DeleteDC(m); ReleaseDC(0,d); return b; }
static void pic(HMENU m,int pos,HBITMAP b){ MENUITEMINFOW i={sizeof i}; i.fMask=MIIM_BITMAP; i.hbmpItem=b; SetMenuItemInfoW(m,pos,TRUE,&i); }
static int popup(HMENU m){ POINT p; GetCursorPos(&p); return TrackPopupMenu(m,TPM_RETURNCMD,p.x,p.y,0,w,0); }
static void redraw(int reload);
static void menu(void){
  int i=sel(); if(i<0) return; Item x=it[i]; HMENU m=CreatePopupMenu(); HBITMAP b[11]={0};
  if(!mode){ AppendMenuW(m,0,20,L"В избранное"); AppendMenuW(m,0,21,L"Убрать из избранного"); AppendMenuW(m,MF_SEPARATOR,0,0); }
  for(int k=0;k<11;k++){ wchar_t t[40]; if(k) _snwprintf(t,40,L"Канал: Цвет %d",k); else wcscpy(t,L"Канал: Без цвета"); AppendMenuW(m,x.color==k?MF_CHECKED:0,30+k,t);
    if(k&&x.color!=k){ b[k]=swatch(CC[k]); pic(m,GetMenuItemCount(m)-1,b[k]); } }
  int c=popup(m); DestroyMenu(m); for(int k=1;k<11;k++) if(b[k]) DeleteObject(b[k]);
  if(c==20){ drop("fav.txt",x.id); save("fav.txt",&x); status(L"Добавлено в избранное"); }
  else if(c==21){ drop("fav.txt",x.id); status(L"Убрано из избранного"); }
  else if(c>=30){ if(wcsncmp(x.cid,L"UC",2)){ status(L"Канал этого ролика неизвестен"); return; }
    wchar_t v[4]; _snwprintf(v,4,L"%d",c-30); WritePrivateProfileStringW(L"colors",x.cid,v,INI);
    for(int k=0;k<n;k++) if(!wcscmp(it[k].cid,x.cid)) it[k].color=c-30; redraw(0); }
}
static void colorMenu(void){
  HMENU m=CreatePopupMenu(); HBITMAP b[11];
  AppendMenuW(m,flt?0:MF_CHECKED,100,L"Все цвета");
  for(int k=1;k<11;k++){ HMENU u=CreatePopupMenu(); AppendMenuW(u,0,100+k,L"Показать только этот"); AppendMenuW(u,0,120+k,L"Изменить цвет...");
    wchar_t t[20]; _snwprintf(t,20,L"Цвет %d%ls",k,flt==k?L"  (показан)":L""); AppendMenuW(m,MF_POPUP,(UINT_PTR)u,t); b[k]=swatch(CC[k]); pic(m,k,b[k]); }
  int c=popup(m); DestroyMenu(m); for(int k=1;k<11;k++) DeleteObject(b[k]);
  if(c>120){ static COLORREF cust[16]; CHOOSECOLORW cc={sizeof cc}; cc.hwndOwner=w; cc.rgbResult=CC[c-120]; cc.lpCustColors=cust; cc.Flags=CC_RGBINIT|CC_FULLOPEN;
    if(ChooseColorW(&cc)){ CC[c-120]=cc.rgbResult; wchar_t key[8],v[16]; _snwprintf(key,8,L"c%d",c-120); _snwprintf(v,16,L"%u",(unsigned)cc.rgbResult); WritePrivateProfileStringW(L"pal",key,v,INI); InvalidateRect(lb,0,TRUE); } }
  else if(c>=100){ flt=c-100; refill(); }
}
/* ===== Главная: RSS всех подписок, 40 самых новых ===== */
static void unxml(char *s);
typedef struct { char key[20], line[800]; } Top;
static void getDur(HINTERNET c,const char *id){
  static char page[1600000]; if(known(id)||strlen(id)!=11) return; wchar_t path[60]; _snwprintf(path,60,L"/watch?v=%hs",id);
  HINTERNET r=WinHttpOpenRequest(c,L"GET",path,0,0,0,WINHTTP_FLAG_SECURE); DWORD g=0,len=0; char *p=0;
  if(r&&WinHttpSendRequest(r,L"Cookie: SOCS=CAI\r\n",-1,0,0,0,0)&&WinHttpReceiveResponse(r,0))
    while(!p&&len<sizeof page-1&&WinHttpReadData(r,page+len,sizeof page-1-len,&g)&&g){ size_t from=len>40?len-40:0; len+=g; page[len]=0; p=strstr(page+from,"\"lengthSeconds\":\""); if(p&&!strchr(p+17,'"')) p=0; }
  if(r) WinHttpCloseHandle(r);
  if(p){ int v=atoi(p+17); char d[16]; if(v>=3600) snprintf(d,16,"%d:%02d:%02d",v/3600,v/60%60,v%60); else snprintf(d,16,"%d:%02d",v/60,v%60); if(v) remember(id,d); } }
static void durFile(HINTERNET c,const char *file){ static char l[60][20]; char b[2000]; int k=0; FILE *f=fopen(file,"rb"); if(!f) return;
  while(fgets(b,2000,f)){ b[strcspn(b,"|")]=0; strncpy(l[k%60],b,19); k++; } fclose(f);
  for(int i=0;i<k&&i<60;i++){ while(playing) Sleep(3000); getDur(c,l[(k-1-i)%60]); } }
static DWORD WINAPI homeThread(void *arg){ DWORD begin=GetTickCount(); char now[24]; SYSTEMTIME st_; GetSystemTime(&st_);
  snprintf(now,24,"%04d-%02d-%02dT%02d:%02d:%02d",st_.wYear,st_.wMonth,st_.wDay,st_.wHour,st_.wMinute,st_.wSecond);
  static Top top[40]; static char xml[262144], l[2000]; int cnt=0, total=0, k=0; DWORD tls=0x800;
  FILE *f=fopen("subs.txt","rb"); if(f){ while(fgets(l,2000,f)) total++; rewind(f); }
  HINTERNET a=WinHttpOpen(L"Mozilla/5.0",0,0,0,0), c=0; if(a){ WinHttpSetOption(a,WINHTTP_OPTION_SECURE_PROTOCOLS,&tls,4); WinHttpSetTimeouts(a,10000,10000,10000,10000); c=WinHttpConnect(a,L"www.youtube.com",443,0); }
  while(f&&c&&fgets(l,2000,f)){
    while(playing) Sleep(3000);
    PostMessageW(w,WM_HOME,++k,total);
    char *cid=strchr(l,'|'); if(!cid) continue; cid++; char *name=strchr(cid,'|'); if(!name) continue; *name++=0; name[strcspn(name,"|\r\n")]=0;
    char mark[24]; int nc=0; GetPrivateProfileStringA("open",cid,"",mark,24,".\\nectube.ini"); if(!*mark){ strcpy(mark,now); WritePrivateProfileStringA("open",cid,now,".\\nectube.ini"); }
    wchar_t path[120]; _snwprintf(path,120,L"/feeds/videos.xml?channel_id=%hs",cid); path[119]=0;
    HINTERNET r=WinHttpOpenRequest(c,L"GET",path,0,0,0,WINHTTP_FLAG_SECURE); DWORD g=0,len=0;
    if(r&&WinHttpSendRequest(r,0,0,0,0,0,0)&&WinHttpReceiveResponse(r,0)) while(len<262000&&WinHttpReadData(r,xml+len,262000-len,&g)&&g) len+=g;
    if(r) WinHttpCloseHandle(r); xml[len]=0;
    for(char *p=xml;(p=strstr(p,"<yt:videoId>"));){ p+=12; char *ie=strchr(p,'<'), *t=strstr(p,"<title>"), *d=strstr(p,"<published>"); if(!ie||!t||!d) break;
      char id[20]={0}, key[20]={0}, title[500]={0}; strncpy(id,p,ie-p<19?ie-p:19); t+=7; size_t tl=strcspn(t,"<"); strncpy(title,t,tl<499?tl:499); unxml(title); strncpy(key,d+11,19); if(strcmp(key,mark)>0) nc++;
      int pos=cnt; while(pos>0&&strcmp(key,top[pos-1].key)>0) pos--; if(pos>=40) continue; if(cnt<40) cnt++;
      memmove(top+pos+1,top+pos,(cnt-1-pos)*sizeof(Top)); strcpy(top[pos].key,key);
      snprintf(top[pos].line,800,"%.19s|%.30s|%.150s|%.500s|%.2s.%.2s.%.4s\n",id,cid,name,title,key+8,key+5,key); }
    if(strstr(xml,"<feed")){ char v[8]; snprintf(v,8,"%d",nc); WritePrivateProfileStringA("new",cid,v,".\\nectube.ini"); }
  }
  if(f)fclose(f);
  if(cnt){ FILE *o=fopen("home.tmp","wb"); if(o){ for(int i=0;i<cnt;i++) fputs(top[i].line,o); fclose(o); MoveFileExW(L"home.tmp",L"home.txt",MOVEFILE_REPLACE_EXISTING); } }
  PostMessageW(w,WM_HOME,(WPARAM)-1,cnt?(GetTickCount()-begin)/1000+1:0);
  if(c){ durFile(c,"home.txt"); durFile(c,"history.txt"); durFile(c,"fav.txt"); PostMessageW(w,WM_HOME,(WPARAM)-2,0); }
  if(c)WinHttpCloseHandle(c); if(a)WinHttpCloseHandle(a); refreshing=0; return 0;
}
static void refresh(void){ if(refreshing) return; refreshing=1; CloseHandle(CreateThread(0,0,homeThread,0,0,0)); }
static void showHome(void){
  static char l[2000]; wchar_t s[900]; clear(); mode=0; home=1; base[0]=0; isSearch=0; FILE *f=fopen("home.txt","rb");
  while(f&&n<40&&fgets(l,2000,f)){ if(!MultiByteToWideChar(CP_UTF8,0,l,-1,s,900)) continue; s[wcscspn(s,L"\r\n")]=0;
    wchar_t *d=wcsrchr(s,L'|'); if(!d) continue; *d++=0; if(!parse(s,&it[n],0)) continue; field(it[n].date,16,d); showItem(); }
  if(f)fclose(f); status(n?L"Главная (обновляется...)":L"Главная: собираю ленту, это может занять несколько минут"); }
static int cmpItem(const void *pa,const void *pb);
static void redraw(int reload){
  int top=SendMessageW(lb,LVM_GETTOPINDEX,0,0), i=sel(), col=sortCol, dir=sortDir; wchar_t id[64]=L""; if(i>=0) wcscpy(id,it[i].id);
  if(reload){ showHome(); if(col>=0){ sortCol=col; sortDir=dir; qsort(it,n,sizeof *it,cmpItem); refill(); } }
  else { for(int k=0;k<n;k++) if(!mode&&!it[k].dur[0]) lookup(&it[k]); refill(); }
  int rows=SendMessageW(lb,LVM_GETITEMCOUNT,0,0); if(rows){ SendMessageW(lb,LVM_ENSUREVISIBLE,rows-1,0); SendMessageW(lb,LVM_ENSUREVISIBLE,top<rows?top:0,0); }
  for(int r=0;r<rows;r++){ LVITEMW v={0}; v.mask=LVIF_PARAM; v.iItem=r; SendMessageW(lb,LVM_GETITEMW,0,(LPARAM)&v);
    if(*id&&!wcscmp(it[v.lParam].id,id)){ v.stateMask=v.state=LVIS_SELECTED|LVIS_FOCUSED; SendMessageW(lb,LVM_SETITEMSTATE,r,(LPARAM)&v); break; } } }
static int secs(const wchar_t *d){ int v=0,p=0; for(;*d;d++){ if(*d==L':'){ p=p*60+v; v=0; } else v=v*10+*d-L'0'; } return p*60+v; }
static int dkey(const wchar_t *d){ int a,b,c; if(*d==L'~') d++; return swscanf(d,L"%d.%d.%d",&a,&b,&c)==3?c*10000+b*100+a:0; }
static int cmpItem(const void *pa,const void *pb){ const Item *a=pa,*b=pb; int r;
  if(sortCol==0||sortCol==3){ int x=sortCol?secs(a->dur):dkey(a->date), y=sortCol?secs(b->dur):dkey(b->date); if(!x||!y) return !x-!y; r=(x>y)-(x<y); }
  else r=lstrcmpiW(sortCol==1?a->title:a->chan,sortCol==1?b->title:b->chan);
  return r*sortDir; }
static void sortBy(int col){ sortDir=col==sortCol?-sortDir:(col==0||col==3?-1:1); sortCol=col; qsort(it,n,sizeof *it,cmpItem); refill(); }
static void unxml(char *s){ const char *e[5]={"&amp;","&quot;","&#39;","&lt;","&gt;"}, r[5]={'&','"','\'','<','>'}; char *d=s;
  while(*s){ int k=0; for(;k<5;k++) if(!strncmp(s,e[k],strlen(e[k]))) break; if(k<5){ *d++=r[k]; s+=strlen(e[k]); } else { *d++=*s=='|'?'/':*s; s++; } } *d=0; }
static void import_(void){
  wchar_t p[MAX_PATH]=L""; OPENFILENAMEW o={sizeof o}; o.hwndOwner=w; o.lpstrFilter=L"Подписки (csv, json, db, opml)\0*.csv;*.json;*.db;*.opml;*.xml\0"; o.lpstrFile=p; o.nMaxFile=MAX_PATH; o.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
  if(!GetOpenFileNameW(&o)) return; FILE *f=_wfopen(p,L"rb"); if(!f) return;
  static char in[2000000], old[300000]; size_t z=fread(in,1,sizeof in-1,f); in[z]=0; fclose(f);
  f=fopen("subs.txt","rb"); z=0; if(f){ z=fread(old,1,sizeof old-1,f); fclose(f); } old[z]=0;
  f=fopen("subs.txt","ab"); int added=0; const char *ok="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-";
  for(char *u=in; f&&(u=strstr(u,"UC")); u+=2){
    if(strspn(u,ok)!=24 || (u>in&&strchr(ok,u[-1]))) continue; char id[25]={0}, name[200]={0}; memcpy(id,u,24); if(strstr(old,id)) continue;
    char *a=u; while(a>in&&a[-1]!='\n'&&a[-1]!='{') a--; char *e=u+strcspn(u,"}\n"), *q=0, stop='"';
    const char *key[3]={"\"name\":\"","title=\"","text=\""}; for(int k=0;k<3&&!q;k++){ q=strstr(a,key[k]); if(q&&q<e) q+=strlen(key[k]); else q=0; }
    if(!q){ char *c=strchr(u,','); c=c&&c<e?strchr(c+1,','):0; if(c){ q=c+1; stop='\r'; if(*q=='"'){ q++; stop='"'; } } }
    if(q){ int i=0; while(i<199&&q[i]&&q[i]!=stop&&q[i]!='\n'){ name[i]=q[i]=='|'?'/':q[i]; i++; } }
    unxml(name); if(!*name) strcpy(name,id); fprintf(f,"-|%s|%s|%s\n",id,name,name); added++;
    size_t n_=strlen(old); if(n_+30<sizeof old){ strcpy(old+n_,id); } }
  if(f)fclose(f); load("subs.txt",1); wchar_t m[80]; _snwprintf(m,80,L"Импортировано каналов: %d",added); status(m);
}
static HWND mk(const wchar_t *cls,const wchar_t *t,DWORD s,int id){
  HWND h=CreateWindowExW(0,cls,t,WS_CHILD|WS_VISIBLE|s,0,0,10,10,w,(HMENU)(INT_PTR)id,0,0);
  SendMessageW(h,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),0); return h;
}
static void openPls(const wchar_t *f){
  wchar_t u[512]; plsUrl(f,u);
  if(!wcsstr(u,L"youtu")){ status(L"В плейлисте нет ссылки YouTube"); return; }
  SetWindowTextW(ed,u); wantAudio=1; play(0,u);
}
#include <bcrypt.h>
#define WM_UPD (WM_APP+3)
static int mv(const char *a,const char *b){ return MoveFileExA(a,b,MOVEFILE_REPLACE_EXISTING)!=0; }
#include "upd_core.h"
static wchar_t updMsg[300];
/* path на github.com; в файл dest или в буфер */
static int http(const char *path,const char *dest,char *buf,int cap){
  DWORD tls=0x800, code=0, cl=4, total=0, sz=4, g=0, len=0; int ok=0; wchar_t wp[220]; _snwprintf(wp,219,L"%hs",path); wp[219]=0;
  HINTERNET a=WinHttpOpen(L"NecTube",0,0,0,0), c=0, r=0; FILE *f=0;
  if(a){ WinHttpSetOption(a,WINHTTP_OPTION_SECURE_PROTOCOLS,&tls,4); WinHttpSetTimeouts(a,15000,15000,20000,30000); c=WinHttpConnect(a,L"github.com",443,0); }
  if(c) r=WinHttpOpenRequest(c,L"GET",wp,0,0,0,WINHTTP_FLAG_SECURE);
  if(r&&WinHttpSendRequest(r,0,0,0,0,0,0)&&WinHttpReceiveResponse(r,0)&&WinHttpQueryHeaders(r,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,0,&code,&cl,0)&&code==200){
    WinHttpQueryHeaders(r,WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,0,&total,&sz,0);
    static char chunk[32768]; if(dest) f=fopen(dest,"wb");
    while(!cancel){ if(!WinHttpReadData(r,chunk,sizeof chunk,&g)) break; if(!g){ ok=!total||len==total; break; }
      if(dest){ if(!f||fwrite(chunk,1,g,f)!=g) break; wchar_t t[120]; if((len>>20)!=((len+g)>>20)){ _snwprintf(t,120,L"Загрузка %hs: %u МБ (Esc отменяет)",dest,(unsigned)((len+g)>>20)); status(t); } }
      else { if(len+g>=(DWORD)cap) break; memcpy(buf+len,chunk,g); } len+=g; } }
  if(f&&fclose(f)) ok=0; if(buf) buf[len<(DWORD)cap?len:0]=0;
  if(r)WinHttpCloseHandle(r); if(c)WinHttpCloseHandle(c); if(a)WinHttpCloseHandle(a); return ok&&!cancel; }
static int getFile(const char *path,const char *dest){ return http(path,dest,0,0); }
static int sha(const char *file,char *hex){
  BCRYPT_ALG_HANDLE a=0; BCRYPT_HASH_HANDLE h=0; unsigned char obj[1024], d[32]; static char b[32768]; size_t g; int ok=0; FILE *f=fopen(file,"rb");
  if(f&&!BCryptOpenAlgorithmProvider(&a,BCRYPT_SHA256_ALGORITHM,0,0)&&!BCryptCreateHash(a,&h,obj,sizeof obj,0,0,0)){
    ok=1; while((g=fread(b,1,sizeof b,f))>0) if(BCryptHashData(h,(PUCHAR)b,g,0)) ok=0;
    if(BCryptFinishHash(h,d,32,0)) ok=0; for(int i=0;i<32;i++) sprintf(hex+2*i,"%02x",d[i]); }
  if(h)BCryptDestroyHash(h); if(a)BCryptCloseAlgorithmProvider(a,0); if(f)fclose(f); return ok; }
static DWORD WINAPI updThread(void *x){
  static char atom[200000], sums[8000]; char tag[48], cur_[48], path[200];
  GetPrivateProfileStringA("upd","tag","",cur_,48,".\\nectube.ini");
  status(L"Проверяю версию... (Esc отменяет)");
  int got=http(UPD_DIR ".atom",0,atom,sizeof atom); atom[sizeof atom-1]=0;
  if(cancel||(!got&&!strstr(atom,"releases/tag/"))||!tagFrom(atom,tag)) goto fail;
  if(!strcmp(tag,cur_)&&has(UPD[0])&&has(UPD[1])){ _snwprintf(updMsg,300,L"Уже последняя версия: %hs",tag); goto end; }
  wchar_t q[500]; _snwprintf(q,500,L"Найдена версия: %hs\nСейчас: %hs\n\nЭто неофициальная сборка стороннего автора (anefzaoui на GitHub).\nСкачать и установить?",tag,*cur_?cur_:"неизвестно (ставили вручную или файлов нет)"); q[499]=0;
  if(MessageBoxW(w,q,L"NecTube",MB_YESNO|MB_ICONQUESTION)!=IDYES){ wcscpy(updMsg,L"Обновление отменено"); goto end; }
  snprintf(path,200,UPD_DIR "/download/%s/SHA256SUMS.txt",tag);
  if(!http(path,0,sums,sizeof sums)) goto fail;
  int e=install(tag,sums,getFile,sha);
  if(!e){ WritePrivateProfileStringA("upd","tag",tag,".\\nectube.ini"); fastOk=1; _snwprintf(updMsg,300,L"Установлено: %hs",tag); goto end; }
  if(e==2){ wcscpy(updMsg,L"Файл не прошёл проверку, прежние файлы не тронуты"); goto end; }
  if(e==3){ wcscpy(updMsg,L"Не удалось заменить файлы, возвращены прежние"); goto end; }
fail:
  if(cancel) wcscpy(updMsg,L"Обновление отменено, прежние файлы на месте");
  else { wcscpy(updMsg,L"Не удалось скачать, прежние файлы на месте");
    if(MessageBoxW(w,L"Не удалось скачать с GitHub.\nОткрыть страницу в браузере?",L"NecTube",MB_YESNO)==IDYES) ShellExecuteW(0,L"open",L"https://github.com/anefzaoui/mdm-win7-helpers/releases",0,0,SW_SHOW); }
end:
  PostMessageW(w,WM_UPD,0,0); return 0; }
static void update(void){ if(busy){ status(L"Сначала закройте плеер или дождитесь окончания"); return; } busy=1; job=3; cancel=0; CloseHandle(CreateThread(0,0,updThread,0,0,0)); }
static void updMenu(void){ HMENU m=CreatePopupMenu(); AppendMenuW(m,0,1,L"Проверить обновление yt-dlp"); AppendMenuW(m,0,2,L"Вернуть предыдущие файлы");
  int c=popup(m); DestroyMenu(m); if(c==1) update();
  else if(c==2){ if(busy){ status(L"Сначала дождитесь окончания"); return; }
    if(rollback()){ WritePrivateProfileStringA("upd","tag",0,".\\nectube.ini"); status(L"Предыдущие файлы возвращены"); } else status(L"Предыдущих файлов нет или их не удалось вернуть"); } }
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM a,LPARAM b){
  if(m==WM_CREATE){ w=h; ed=mk(L"EDIT",L"",WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL,9);
    const wchar_t *t[5]={L"Найти / открыть",L"Главная",L"Подписаться",L"Подписки",L"История"};
    for(int i=0;i<5;i++) btn[i]=mk(L"BUTTON",t[i],WS_TABSTOP,i+1);
    lb=mk(WC_LISTVIEWW,L"",WS_BORDER|WS_TABSTOP|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS,10); SendMessageW(lb,LVM_SETEXTENDEDLISTVIEWSTYLE,0,LVS_EX_FULLROWSELECT);
    const wchar_t *hd[4]={L"Дата",L"Название",L"Автор",L"Длительность"}; const int wd[4]={90,400,125,85};
    for(int i=0;i<4;i++){ wchar_t key[4]; _snwprintf(key,4,L"c%d",i); LVCOLUMNW col={0}; col.mask=LVCF_TEXT|LVCF_WIDTH; col.pszText=(wchar_t*)hd[i];
      col.cx=GetPrivateProfileIntW(L"p",key,wd[i],L".\\nectube.ini"); SendMessageW(lb,LVM_INSERTCOLUMNW,i,(LPARAM)&col); }
    bTab=mk(L"BUTTON",L"Трансляции",WS_TABSTOP,13); bMore=mk(L"BUTTON",L"Ещё 40",WS_TABSTOP,14); mk(L"BUTTON",L"Избранное",WS_TABSTOP,15); mk(L"BUTTON",L"Импорт",WS_TABSTOP,16);
    mk(L"BUTTON",L"Цвета ▼",WS_TABSTOP,17); mk(L"BUTTON",L"yt-dlp ▼",WS_TABSTOP,18); SendMessageW(lb,LVM_SETIMAGELIST,LVSIL_SMALL,(LPARAM)ImageList_Create(1,42,ILC_COLOR,1,1));
    for(int i=1;i<11;i++){ wchar_t key[8]; _snwprintf(key,8,L"c%d",i); CC[i]=GetPrivateProfileIntW(L"pal",key,CC[i],INI); } SetTimer(w,2,30*60*1000,0);
    LOGFONTW lf; GetObjectW(GetStockObject(DEFAULT_GUI_FONT),sizeof lf,&lf); lf.lfWeight=FW_BOLD; bold=CreateFontIndirectW(&lf);
    FILE *h=fopen("history.txt","rb"); if(h){ char l[2000]; while(fgets(l,2000,h)){ l[strcspn(l,"|")]=0; wchar_t id[64]; if(MultiByteToWideChar(CP_UTF8,0,l,-1,id,64)) see(id); } fclose(h); }
    st=mk(L"STATIC",L"Введите запрос или вставьте ссылку и нажмите Enter",SS_NOPREFIX,11);
    combo=mk(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP,12); const wchar_t *qn[6]={L"144p",L"240p",L"360p",L"480p",L"Только звук",L"360p (разд.)"};
    for(int i=0;i<6;i++) SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)qn[i]);
    quality=GetPrivateProfileIntW(L"p",L"quality",2,L".\\nectube.ini"); SendMessageW(combo,CB_SETCURSEL,quality,0); }
  else if(m==WM_SIZE){ int x=LOWORD(b),y=HIWORD(b); MoveWindow(ed,8,9,x-146,22,1); MoveWindow(btn[0],x-130,8,122,24,1);
    for(int i=1;i<5;i++) MoveWindow(btn[i],8+(i-1)*108,38,102,24,1);
    MoveWindow(combo,548,38,110,200,1); MoveWindow(bTab,8,66,140,24,1); MoveWindow(GetDlgItem(h,15),264,66,102,24,1); MoveWindow(GetDlgItem(h,16),374,66,102,24,1); MoveWindow(GetDlgItem(h,17),548,66,110,24,1); MoveWindow(GetDlgItem(h,18),664,38,72,24,1); MoveWindow(bMore,154,66,102,24,1); MoveWindow(lb,8,96,x-16,y-140,1); MoveWindow(st,8,y-38,x-16,32,1); }
  else if(m==WM_COMMAND){ int id=LOWORD(a);
    if(id==12){ if(HIWORD(a)==CBN_SELCHANGE){ quality=SendMessageW(combo,CB_GETCURSEL,0,0); wchar_t v[4]; _snwprintf(v,4,L"%d",quality); WritePrivateProfileStringW(L"p",L"quality",v,L".\\nectube.ini"); } }
    else if(id==1||id==IDOK){ if(GetFocus()==lb) open_(); else go(); }
    else if(id==2&&!busy){ showHome(); refresh(); }
    else if(id==3) subscribe();
    else if(id==15&&!busy){ load("fav.txt",0); status(n?L"Избранное":L"Пока пусто"); }
    else if(id==16&&!busy) import_();
    else if(id==17) colorMenu(); else if(id==18) updMenu();
    else if((id==13||id==14)&&!busy){ if(id==14&&isSearch&&!mode){ if(n<MAXI) listCmd(srch,from+40); }
      else if(!*base||mode) status(L"Сначала откройте канал");
      else if(id==13){ tab=!tab; listChan(1); } else if(n<MAXI) listChan(from+40); else status(L"Список заполнен"); }
    else if(id==4&&!busy) load("subs.txt",1);
    else if(id==5&&!busy) load("history.txt",0); }
  else if(m==WM_NOTIFY){ NMHDR *nh=(NMHDR*)b; if(nh->idFrom==10){
      if(nh->code==(UINT)NM_DBLCLK) open_();
      else if(nh->code==(UINT)NM_RCLICK) menu();
      else if(nh->code==(UINT)LVN_COLUMNCLICK) sortBy(((NMLISTVIEW*)b)->iSubItem);
      else if(nh->code==(UINT)NM_CUSTOMDRAW){ NMLVCUSTOMDRAW *d=(void*)b;
        if(d->nmcd.dwDrawStage==CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        Item *x=&it[d->nmcd.lItemlParam]; wchar_t k[70]; _snwprintf(k,70,L"%ls|",x->id); int nw=mode?x->cnt>0:!wcsstr(seen,k);
        if(d->nmcd.dwDrawStage==CDDS_ITEMPREPAINT){ if(x->color) d->clrTextBk=CC[x->color]; if(nw) SelectObject(d->nmcd.hdc,bold); return CDRF_NEWFONT|CDRF_NOTIFYSUBITEMDRAW; }
        if(d->nmcd.dwDrawStage==(CDDS_ITEMPREPAINT|CDDS_SUBITEM)){ int col=d->iSubItem; const wchar_t *tx=col==0?x->date:col==1?x->title:col==2?x->chan:x->dur;
          RECT r={0}; r.top=col; r.left=LVIR_LABEL; SendMessageW(lb,LVM_GETSUBITEMRECT,d->nmcd.dwItemSpec,(LPARAM)&r);
          int on=SendMessageW(lb,LVM_GETITEMSTATE,d->nmcd.dwItemSpec,LVIS_SELECTED)&LVIS_SELECTED; HDC h=d->nmcd.hdc;
          HBRUSH br=CreateSolidBrush(on?GetSysColor(COLOR_HIGHLIGHT):x->color?CC[x->color]:GetSysColor(COLOR_WINDOW)); FillRect(h,&r,br); DeleteObject(br);
          SetBkMode(h,TRANSPARENT); SetTextColor(h,GetSysColor(on?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT)); SelectObject(h,nw?bold:GetStockObject(DEFAULT_GUI_FONT));
          r.left+=4; r.right-=4; r.top+=1; r.bottom-=1; DrawTextW(h,tx,-1,&r,(col==1?DT_WORDBREAK|DT_EDITCONTROL:DT_SINGLELINE)|DT_END_ELLIPSIS|DT_NOPREFIX); return CDRF_SKIPDEFAULT; }
        return CDRF_NEWFONT; } }
    else if(nh->code==(UINT)HDN_ITEMCHANGINGW){ NMHEADERW *q=(void*)b; if(q->iItem==1&&q->pitem&&(q->pitem->mask&HDI_WIDTH)&&q->pitem->cxy<160) return TRUE; } }
  else if(m==WM_UPD){ busy=0; status(updMsg); }
  else if(m==WM_HOME){ int k=(int)a; wchar_t t[100];
    if(k==-1){ if(home&&!busy){ redraw(1); if(b) _snwprintf(t,100,L"Главная обновлена (за %d мин %d с)",(int)(b-1)/60,(int)(b-1)%60); else wcscpy(t,L"Не удалось обновить ленту"); status(t); } }
    else if(k==-2){ if(!busy) redraw(0); }
    else if(home&&!busy){ _snwprintf(t,100,L"Главная: опрошено каналов %d из %d",k,(int)b); status(t); } }
  else if(m==WM_TIMER&&a==2) refresh();
  else if(m==WM_TIMER){ wchar_t s[160]; _snwprintf(s,160,L"%ls %d с, %u МБ",phase,(int)(GetTickCount()-t0)/1000,(unsigned)((sizeOf(VID)+sizeOf(DV)+sizeOf(DA))>>20)); status(s); }
  else if(m==WM_COPYDATA){ if(busy) status(L"Сначала закройте плеер, потом откройте плейлист"); else openPls((wchar_t*)((COPYDATASTRUCT*)b)->lpData); return 1; }
  else if(m==WM_DONE) done((wchar_t*)b,a);
  else if(m==WM_DESTROY){ for(int i=0;i<4;i++){ wchar_t key[4],v[8]; _snwprintf(key,4,L"c%d",i); _snwprintf(v,8,L"%d",(int)SendMessageW(lb,LVM_GETCOLUMNWIDTH,i,0)); WritePrivateProfileStringW(L"p",key,v,L".\\nectube.ini"); } if(busy&&job==2) TerminateJobObject(jobObj,0); PostQuitMessage(0); }
  else return DefWindowProcW(h,m,a,b);
  return 0;
}
int WINAPI wWinMain(HINSTANCE hi,HINSTANCE p,PWSTR c,int show){
  wchar_t d[MAX_PATH]; GetModuleFileNameW(0,d,MAX_PATH); *wcsrchr(d,L'\\')=0; SetCurrentDirectoryW(d);
  int argc; wchar_t **argv=CommandLineToArgvW(GetCommandLineW(),&argc); const wchar_t *pls=argc>1?argv[1]:0;
  if(pls){ wchar_t u[512]; plsUrl(pls,u);
    if(!wcsstr(u,L"youtu")){ wchar_t pp[MAX_PATH], line[2*MAX_PATH+10]; if(player(pp)){ _snwprintf(line,2*MAX_PATH+10,L"\"%ls\" \"%ls\"",pp,pls); STARTUPINFOW si={sizeof si}; PROCESS_INFORMATION pi; CreateProcessW(0,line,0,0,FALSE,0,0,0,&si,&pi); } return 0; } }
  CreateMutexW(0,FALSE,L"NecTubeOne");
  if(GetLastError()==ERROR_ALREADY_EXISTS){ HWND o=FindWindowW(L"nectube",0);
    if(o){ if(pls){ COPYDATASTRUCT cd={0,(DWORD)(wcslen(pls)+1)*2,(void*)pls}; SendMessageW(o,WM_COPYDATA,0,(LPARAM)&cd); } ShowWindow(o,SW_RESTORE); SetForegroundWindow(o); } return 0; }
  clean();
  InitializeCriticalSection(&cs); { FILE *f=fopen("dur.txt","rb"); if(f){ size_t z=fread(durs,1,sizeof durs-20000,f); durs[z]=0; fclose(f); } } InitCommonControls(); WNDCLASSW k={0}; k.lpfnWndProc=proc; k.hInstance=hi; k.lpszClassName=L"nectube"; k.hCursor=LoadCursor(0,IDC_ARROW); k.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1); RegisterClassW(&k);
  CreateWindowExW(0,L"nectube",L"NecTube 0.13",WS_OVERLAPPEDWINDOW|WS_VISIBLE,20,10,760,540,0,0,hi,0);
  if(pls) openPls(pls); else { showHome(); refresh(); }
  if(!pls&&(GetFileAttributesW(L"yt-dlp_x86.exe")==INVALID_FILE_ATTRIBUTES||GetFileAttributesW(L"qjs_x86.exe")==INVALID_FILE_ATTRIBUTES)) update();
  MSG m; while(GetMessageW(&m,0,0,0)>0) if(m.message==WM_KEYDOWN&&m.wParam==VK_ESCAPE){ if(busy&&job==3) cancel=1; else if(busy&&job==2&&!playing){ cancel=1; TerminateJobObject(jobObj,0); status(L"Отмена..."); } }
    else if(!IsDialogMessageW(w,&m)){TranslateMessage(&m);DispatchMessageW(&m);}
  return 0;
}
