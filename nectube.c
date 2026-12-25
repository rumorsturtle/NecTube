#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#define WM_DONE (WM_APP+1)
#define MAXI 100
typedef struct { wchar_t id[64], cid[64], chan[128], title[300]; } Item;
static Item it[MAXI]; static int n, mode /*0 video,1 subs*/, busy, job, fastOk=1;
static HWND w, ed, lb, st, btn[5];
static wchar_t cmd[4096], vurl[512], curCid[64];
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
static ULONGLONG fsize(void){ WIN32_FILE_ATTRIBUTE_DATA d; if(!GetFileAttributesExW(VID,GetFileExInfoStandard,&d))return 0; return ((ULONGLONG)d.nFileSizeHigh<<32)|d.nFileSizeLow; }
static void clean(void){ DeleteFileW(VID); DeleteFileW(VID L".ytdl"); DeleteFileW(L"tmp\\log.txt"); }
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
  if(!GetDiskFreeSpaceExW(L"tmp",&fr,0,0) || fr.QuadPart<GB+(50<<20)){ wcscpy(res,L"Мало места на диске: нужен запас больше 1 ГБ"); return 0; }
  ULONGLONG lim=fr.QuadPart-GB; if(lim>GB) lim=GB;
  HANDLE pl=0, dl=0; wchar_t c[2048];
  for(int t=fastOk?0:1;t<2;t++){
    SECURITY_ATTRIBUTES sa={sizeof sa,0,TRUE};
    HANDLE f=CreateFileW(L"tmp\\log.txt",GENERIC_WRITE,7,&sa,CREATE_ALWAYS,0,0);
    jobObj=CreateJobObjectW(0,0);
    _snwprintf(c,2048,L"yt-dlp_x86.exe --encoding utf-8 --no-playlist --no-part --no-mtime --max-filesize %uM --match-filter !is_live %ls -f b[ext=mp4]/b -S res:360 -o " VID L" \"%ls\"",
      (unsigned)(lim>>20), t?L"--js-runtimes quickjs:qjs_x86.exe":L"--extractor-args youtube:player_client=android_vr", vurl);
    phase=t?L"Загрузка (способ с QuickJS)...":L"Загрузка начала ролика...";
    dl=spawn(c,f,CREATE_NO_WINDOW|CREATE_BREAKAWAY_FROM_JOB); if(!dl) dl=spawn(c,f,CREATE_NO_WINDOW);
    CloseHandle(f);
    if(!dl){ wcscpy(res,L"Не найден yt-dlp_x86.exe рядом с программой"); return 0; }
    while(WaitForSingleObject(dl,500)==WAIT_TIMEOUT && fsize()<(3<<20));
    if(fsize()) break;
    CloseHandle(dl); CloseHandle(jobObj); dl=0; readLog(log,sizeof log);
    if(strstr(log,"max-filesize")){ wcscpy(res,L"Ролик больше лимита (1 ГБ или свободное место)"); return 0; }
    if(strstr(log,"does not pass filter")){ wcscpy(res,L"Прямые эфиры не поддерживаются"); return 0; }
    if(t==0) fastOk=0;
  }
  if(!dl){ char *e=strstr(log,"ERROR"); if(!MultiByteToWideChar(CP_UTF8,0,e?e:"Не удалось скачать видео",-1,res,400)) wcscpy(res,L"Не удалось скачать видео"); return 0; }
  wchar_t full[MAX_PATH], pc[2*MAX_PATH+40]; GetFullPathNameW(VID,MAX_PATH,full,0);
  _snwprintf(pc,2*MAX_PATH+40,L"\"%ls\" \"%ls\" /new /play",ppath,full);
  pl=spawn(pc,0,0);
  int ok=pl!=0;
  if(ok){ phase=L"Плеер открыт. Чтобы выбрать другое, закройте его."; WaitForSingleObject(pl,INFINITE); CloseHandle(pl); }
  TerminateJobObject(jobObj,0); WaitForSingleObject(dl,5000); CloseHandle(dl); CloseHandle(jobObj);
  for(int k=0;k<10;k++){ clean(); if(!fsize()) break; Sleep(500); }
  wcscpy(res,ok?L"Плеер закрыт, временный файл удалён":L"Плеер не запустился"); return ok;
}
static DWORD WINAPI worker(void *x){
  if(job==1) PostMessageW(w,WM_DONE,0,(LPARAM)run(cmd));
  else { int ok=playJob(); PostMessageW(w,WM_DONE,ok,0); }
  return 0;
}
static void status(const wchar_t *s){ SetWindowTextW(st,s); }
static void start(int j){ busy=1; job=j; phase=L"Работаю, подождите..."; t0=GetTickCount(); status(L"Работаю, подождите..."); SetTimer(w,1,1000,0); CloseHandle(CreateThread(0,0,worker,0,0,0)); }
static void listCmd(const wchar_t *target){
  _snwprintf(cmd,4096,L"yt-dlp_x86.exe --encoding utf-8 --no-warnings --flat-playlist -I 1:40 --extractor-args youtube:lang=ru --print \"%%(id)s|%%(channel_id,playlist_channel_id)s|%%(channel,playlist_channel)s|%%(title)s\" \"%ls\"",target);
  start(1);
}
static void field(wchar_t *d,int max,const wchar_t *s){ wcsncpy(d,s,max-1); d[max-1]=0; }
static int parse(wchar_t *line,Item *x){
  wchar_t *p[4]={line}; for(int i=1;i<4;i++){ p[i]=wcschr(p[i-1],L'|'); if(!p[i])return 0; *p[i]++=0; }
  field(x->id,64,p[0]); field(x->cid,64,p[1]); field(x->chan,128,p[2]); field(x->title,300,p[3]); return 1;
}
static void add(const wchar_t *s){ SendMessageW(lb,LB_ADDSTRING,0,(LPARAM)s); }
static void clear(void){ n=0; SendMessageW(lb,LB_RESETCONTENT,0,0); }
static void showItem(void){ wchar_t s[460]; _snwprintf(s,460,L"%ls  —  %ls",it[n].title,it[n].chan); add(s); n++; }
static void save(const char *f,const Item *x){
  wchar_t s[640]; char u[2000]; _snwprintf(s,640,L"%ls|%ls|%ls|%ls\n",x->id,x->cid,x->chan,x->title);
  WideCharToMultiByte(CP_UTF8,0,s,-1,u,2000,0,0); FILE *h=fopen(f,"ab"); if(h){fputs(u,h);fclose(h);}
}
static void load(const char *f,int subs){
  static char l[MAXI][2000]; int c=0; FILE *h=fopen(f,"rb"); clear(); mode=subs;
  if(h){ while(fgets(l[c%MAXI],2000,h)) c++; fclose(h); }
  for(int k=0;k<c&&k<MAXI;k++){ wchar_t s[700]; int i=subs?(c>MAXI?c-MAXI:0)+k:c-1-k;
    if(!MultiByteToWideChar(CP_UTF8,0,l[i%MAXI],-1,s,700)) continue; s[wcscspn(s,L"\r\n")]=0;
    if(!parse(s,&it[n])) continue; if(subs){add(it[n].chan);n++;} else showItem(); }
  status(n?(subs?L"Подписки: двойной щелчок по каналу":L"История просмотра"):L"Пока пусто");
}
static int player(wchar_t *p){
  GetPrivateProfileStringW(L"p",L"player",L"",p,MAX_PATH,L".\\nectube.ini");
  if(*p && GetFileAttributesW(p)!=INVALID_FILE_ATTRIBUTES) return 1;
  *p=0; OPENFILENAMEW o={sizeof o}; o.hwndOwner=w; o.lpstrFilter=L"Программы\0*.exe\0"; o.lpstrFile=p; o.nMaxFile=MAX_PATH;
  o.lpstrTitle=L"Укажите MPC-BE (mpc-be.exe)"; o.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
  if(!GetOpenFileNameW(&o)) return 0;
  WritePrivateProfileStringW(L"p",L"player",p,L".\\nectube.ini"); return 1;
}
static void play(const Item *x,const wchar_t *link){
  if(!player(ppath)) return;
  if(x){cur=*x; _snwprintf(vurl,512,L"https://www.youtube.com/watch?v=%ls",x->id);} else {cur.id[0]=0; field(vurl,512,link);}
  start(2);
}
static void open_(void){
  int i=SendMessageW(lb,LB_GETCURSEL,0,0); if(busy||i<0||i>=n) return;
  if(mode){ wchar_t u[200]; _snwprintf(u,200,L"https://www.youtube.com/channel/%ls/videos",it[i].cid); field(curCid,64,it[i].cid); listCmd(u); }
  else play(&it[i],0);
}
static void go(void){
  wchar_t q[400],t[500]; GetWindowTextW(ed,q,400); if(busy||!*q) return;
  for(wchar_t *p=q;*p;p++) if(*p==L'"') *p=L' ';
  if(!wcsncmp(q,L"http",4)){ if(wcsstr(q,L"/@")||wcsstr(q,L"/channel/")) listCmd(q); else play(0,q); }
  else { _snwprintf(t,500,L"ytsearch40:%ls",q); listCmd(t); }
}
static void subscribe(void){
  int i=SendMessageW(lb,LB_GETCURSEL,0,0); if(i<0||i>=n||wcsncmp(it[i].cid,L"UC",2)){status(L"Выберите в списке ролик");return;}
  FILE *h=fopen("subs.txt","rb"); char l[2000],id[64]; WideCharToMultiByte(CP_UTF8,0,it[i].cid,-1,id,64,0,0);
  if(h){ while(fgets(l,2000,h)) if(strstr(l,id)){fclose(h);status(L"Уже в подписках");return;} fclose(h); }
  save("subs.txt",&it[i]); status(L"Подписка добавлена");
}
static void done(wchar_t *o,int ok){
  busy=0; KillTimer(w,1); wchar_t msg[300]; int sec=(GetTickCount()-t0)/1000;
  if(job==1){ clear(); mode=0;
    for(wchar_t *l=wcstok(o,L"\r\n");l&&n<MAXI;l=wcstok(0,L"\r\n")){
      if(!wcsncmp(l,L"ERROR",5)){field(msg,300,l);status(msg);continue;}
      if(parse(l,&it[n])) showItem(); }
    if(n){_snwprintf(msg,300,L"Найдено: %d (%d с)",n,sec);status(msg);}
  } else { if(ok&&cur.id[0]) save("history.txt",&cur); status(res); }
  free(o);
}
static HWND mk(const wchar_t *cls,const wchar_t *t,DWORD s,int id){
  HWND h=CreateWindowExW(0,cls,t,WS_CHILD|WS_VISIBLE|s,0,0,10,10,w,(HMENU)(INT_PTR)id,0,0);
  SendMessageW(h,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),0); return h;
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM a,LPARAM b){
  if(m==WM_CREATE){ w=h; ed=mk(L"EDIT",L"",WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL,9);
    const wchar_t *t[5]={L"Найти / открыть",L"Смотреть",L"Подписаться",L"Подписки",L"История"};
    for(int i=0;i<5;i++) btn[i]=mk(L"BUTTON",t[i],WS_TABSTOP,i+1);
    lb=mk(L"LISTBOX",L"",WS_BORDER|WS_VSCROLL|WS_HSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,10); SendMessageW(lb,LB_SETHORIZONTALEXTENT,1600,0);
    st=mk(L"STATIC",L"Введите запрос или вставьте ссылку и нажмите Enter",SS_NOPREFIX,11); }
  else if(m==WM_SIZE){ int x=LOWORD(b),y=HIWORD(b); MoveWindow(ed,8,9,x-146,22,1); MoveWindow(btn[0],x-130,8,122,24,1);
    for(int i=1;i<5;i++) MoveWindow(btn[i],8+(i-1)*108,38,102,24,1);
    MoveWindow(lb,8,68,x-16,y-112,1); MoveWindow(st,8,y-38,x-16,32,1); }
  else if(m==WM_COMMAND){ int id=LOWORD(a);
    if(id==1||id==IDOK){ if(GetFocus()==lb) open_(); else go(); }
    else if(id==2||(id==10&&HIWORD(a)==LBN_DBLCLK)) open_();
    else if(id==3) subscribe();
    else if(id==4&&!busy) load("subs.txt",1);
    else if(id==5&&!busy) load("history.txt",0); }
  else if(m==WM_TIMER){ wchar_t s[160]; _snwprintf(s,160,L"%ls %d с",phase,(int)(GetTickCount()-t0)/1000); status(s); }
  else if(m==WM_DONE) done((wchar_t*)b,(int)a);
  else if(m==WM_DESTROY){ if(busy&&job==2) TerminateJobObject(jobObj,0); PostQuitMessage(0); }
  else return DefWindowProcW(h,m,a,b);
  return 0;
}
int WINAPI wWinMain(HINSTANCE hi,HINSTANCE p,PWSTR c,int show){
  wchar_t d[MAX_PATH]; GetModuleFileNameW(0,d,MAX_PATH); *wcsrchr(d,L'\\')=0; SetCurrentDirectoryW(d); clean();
  WNDCLASSW k={0}; k.lpfnWndProc=proc; k.hInstance=hi; k.lpszClassName=L"nectube"; k.hCursor=LoadCursor(0,IDC_ARROW); k.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1); RegisterClassW(&k);
  CreateWindowExW(0,L"nectube",L"NecTube 0.3",WS_OVERLAPPEDWINDOW|WS_VISIBLE,20,10,760,540,0,0,hi,0);
  MSG m; while(GetMessageW(&m,0,0,0)>0) if(!IsDialogMessageW(w,&m)){TranslateMessage(&m);DispatchMessageW(&m);}
  return 0;
}
