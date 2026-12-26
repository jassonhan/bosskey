// BossKeyLite v1.0 — 老板键（分组隐藏/结束进程 + 鼠标连击 + 防止睡眠 + 本地控制端口）
// 正式精简版：在 v19.3 基础上整合逻辑、去除开发残留、降低 I/O 与 CPU 开销。
// 编译: g++ -O2 -municode -mwindows -static BossKeyLite.cpp -o BossKeyLite.exe ^
//        -luser32 -lshell32 -ladvapi32 -lole32 -luuid -lwinmm -lws2_32
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windowsx.h>
#include <cctype>
#include <shellapi.h>
#include <shlobj.h>
#include <Shobjidl.h>
#include <tlhelp32.h>
#include <random>
#include <string>
#include <vector>
#include <deque>
#include <algorithm>
#include <cwctype>
#include <cstdlib>
#include <cstdio>
#include <sstream>
#include <cmath>
#include <mmsystem.h>
#pragma comment(lib,"user32.lib")
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"advapi32.lib")
#pragma comment(lib,"ws2_32.lib")
#pragma comment(lib,"winmm.lib")
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"uuid.lib")

// ---- 常量 ----------------------------------------------------------------
#define APP_VER          L"BossKey Lite v1.1"
#define SINGLE_INSTANCE L"BossKeyLite_SingleInstance"
#define TASK_NAME        L"BossKeyLite"
#define MAX_GROUPS 8
#define HOTKEY_BASE_MIN 2001
#define HOTKEY_BASE_KILL 2101
#define ID_HOTKEY_ACTOGGLE  2998
#define ID_HOTKEY_SHOWUI   1999

#define IDC_GROUP_SEL      3001
#define IDC_GROUP_NAME     3002
#define IDC_GROUP_ADD      3003
#define IDC_GROUP_DEL      3004
#define IDC_HK_MIN_MOD_CTRL 3101
#define IDC_HK_MIN_MOD_ALT  3102
#define IDC_HK_MIN_MOD_SHIFT 3103
#define IDC_HK_MIN_MOD_WIN  3104
#define IDC_HK_MIN_KEY      3105
#define IDC_HK_KILL_MOD_CTRL 3201
#define IDC_HK_KILL_MOD_ALT  3202
#define IDC_HK_KILL_MOD_SHIFT 3203
#define IDC_HK_KILL_MOD_WIN  3204
#define IDC_HK_KILL_KEY      3205
#define IDC_HK_UI_MOD_CTRL  3301
#define IDC_HK_UI_MOD_ALT   3302
#define IDC_HK_UI_MOD_SHIFT 3303
#define IDC_HK_UI_MOD_WIN   3304
#define IDC_HK_UI_KEY       3305
#define IDC_HK_UI_COUNT     3306
#define IDC_PROC_LIST       3401
#define IDC_PROC_EDIT       3402
#define IDC_PROC_ADD        3403
#define IDC_PROC_DEL        3404
#define IDC_SELF_RENAME     3405
#define IDC_TIMEWINDOW      3406
#define IDC_AUTOSTART       3407
#define IDC_RUNASADMIN      3408
#define IDC_HK_AC_MOD_CTRL  3310
#define IDC_HK_AC_MOD_ALT   3311
#define IDC_HK_AC_MOD_SHIFT 3312
#define IDC_HK_AC_MOD_WIN   3313
#define IDC_HK_AC_KEY       3314
#define IDC_AC_TRIGGER_CLICKS 3409
#define IDC_AC_CPS_MIN      3410
#define IDC_AC_CPS_MAX      3411
#define IDC_AC_TRIGGER_WINDOW 3412
#define IDC_AC_USEARDUINO   3415
#define IDC_AC_COMPORT      3416
#define IDC_AC_BEEP         3417
#define IDC_BTN_SAVE        3501
#define IDC_BTN_RESET       3502
#define IDC_BTN_CLOSE       3503
// 防止睡眠
#define IDC_KS_ENABLE   3601
#define IDC_KS_SECONDS  3602
#define IDC_KS_INTERVAL 3603
#define IDC_KS_PORTEN   3604
#define IDC_KS_PORT     3605
#define IDC_KS_MOVEPX   3606
#define IDC_DBG_LOG     3700
// 输入避让
#define IDC_AV_ENABLE   3801
#define IDC_AV_HOLDMS   3802
#define IDC_AV_LIST     3803
#define IDC_AV_ADD      3804
#define IDC_AV_DEL      3805

// ---- 数据 ----------------------------------------------------------------
struct ActionGroup {
    std::wstring name;
    UINT minMod=0, minVk='M', killMod=0, killVk='K';
    std::vector<std::wstring> processes;
};

struct Config {
    std::vector<ActionGroup> groups;
    UINT uiMod=MOD_CONTROL|MOD_ALT, uiVk='H';
    int uiThreshold=5;
    DWORD uiTimeWindow=3000;
    bool autoStart=true, runAsAdmin=true;
    std::wstring selfRename=L"BossKeyLite.exe";
    // 自动点击
    bool  acEnabled=false;
    UINT  acHotkeyMod=MOD_CONTROL|MOD_ALT, acHotkeyVk='A';
    int   acTriggerClicks=5;
    DWORD acTriggerWindow=1000;
    int   acCPSMin=20, acCPSMax=30;
    bool acUseArduino=false;
    std::wstring acComPort=L"COM11";
    bool acBeep=true;
    // 防止睡眠
    bool  ksEnabled=false;
    int   ksSeconds=-1;     // 持续时间(秒)，-1=长期
    int   ksInterval=60;    // 刷新周期(秒)
    int   ksMovePx=1;       // 每次轻量输入移动像素(±)
    bool  ksPortEnabled=true;
    int   ksPort=18888;     // 本地控制端口(仅 127.0.0.1)
    // 输入避让：连点优先级置于选定按键(键盘任意键+右键)之下，这些键激活时临时屏蔽连点
    bool  avEnabled=false;
    std::vector<int> avKeys;
    int   avHoldMs=250;     // 松键后继续屏蔽的保持时长(ms)
} g_config;

// 自动点击运行时状态
struct AutoClickState {
    bool enabled=false, active=false, leftDown=false;
    int clickCount=0; DWORD lastClickTime=0;
    HANDLE thread=nullptr; volatile bool stop=false;
    HHOOK hook=nullptr;
    volatile bool arming=false; HANDLE armThread=nullptr;
} g_ac;
DWORD WINAPI AutoClickThread(LPVOID);
DWORD WINAPI ArmThread(LPVOID);
bool IsRunningAsAdmin();

// 防止睡眠运行时状态
struct KeepAwakeState {
    volatile bool active=false;
    int durationSec=-1, intervalSec=60, movePx=1;
    DWORD startTick=0;
    HANDLE thread=nullptr;
    volatile bool stop=false;
} g_ks;
// 本地控制端口运行时状态
struct PortState {
    volatile bool enabled=false;
    int port=18888;
    SOCKET listenSock=INVALID_SOCKET;
    HANDLE thread=nullptr;
    volatile bool stop=false;
} g_port;
void SetKeepAwake(bool on,int seconds,int interval,int movePx=-1);
void StopKeepAwake();
void StartPortServer();
void StopPortServer();
DWORD WINAPI KeepAwakeThread(LPVOID);
DWORD WINAPI PortServerThread(LPVOID);
void HandleClient(SOCKET cs);

// Raw Input 物理鼠标追踪：按设备名区分物理鼠标与 Arduino 虚拟鼠标
static HANDLE g_physMouse=nullptr;
static std::wstring g_physMouseName=L"";

// 用 PlaySound 播放内存正弦 WAV（走正常声卡，不被 PC 扬声器模拟静音影响）
static void PlayTone(int freq, int durMs){
    if(freq<=0||durMs<=0) return;
    const int sr=44100;
    int n=(int)(sr*(durMs/1000.0)); if(n<1) n=1;
    std::vector<unsigned char> wav;
    int dataBytes=n*2; DWORD dw; WORD w;
    auto put=[&](const void* p, int sz){ const unsigned char* q=(const unsigned char*)p; wav.insert(wav.end(),q,q+sz); };
    put("RIFF",4); dw=36+(DWORD)dataBytes; put(&dw,4);
    put("WAVE",4); put("fmt ",4); dw=16; put(&dw,4);
    w=1; put(&w,2); w=1; put(&w,2);
    dw=sr; put(&dw,4); dw=sr*2; put(&dw,4);
    w=2; put(&w,2); w=16; put(&w,2);
    put("data",4); dw=(DWORD)dataBytes; put(&dw,4);
    for(int i=0;i<n;i++){
        double t=(double)i/sr;
        short smp=(short)(32767*0.30*sin(2.0*3.141592653589793*freq*t));
        wav.push_back((unsigned char)(smp&0xFF));
        wav.push_back((unsigned char)((smp>>8)&0xFF));
    }
    PlaySoundA((LPCSTR)wav.data(), nullptr, SND_MEMORY|SND_SYNC|SND_NODEFAULT);
}
static volatile bool g_physLeftDown=false;   // 物理鼠标左键状态(Raw Input 维护)
static DWORD g_lastPhysRawTime=0;            // 上次收到物理鼠标 Raw Input 时间
static volatile bool g_asyncLeftDown=false;  // 主线程采样兜底
static DWORD g_asyncUpSince=0;

// Arduino/Pico 设备判定(VID_2E8A = Raspberry Pi)
bool IsArduinoDevice(HANDLE dev){
    UINT sz=0;
    GetRawInputDeviceInfoW(dev,RIDI_DEVICENAME,nullptr,&sz);
    if(sz<=1) return false;
    std::vector<wchar_t> name(sz);
    if(GetRawInputDeviceInfoW(dev,RIDI_DEVICENAME,name.data(),&sz)==(UINT)-1||sz==0) return false;
    return wcsstr(name.data(),L"VID_2E8A")!=nullptr;
}
// 枚举第一个非 Arduino 的鼠标设备作为物理鼠标兜底
HANDLE FindPhysMouse(){
    UINT n=0;
    GetRawInputDeviceList(nullptr,&n,sizeof(RAWINPUTDEVICELIST));
    if(!n) return nullptr;
    std::vector<RAWINPUTDEVICELIST> list(n);
    if(GetRawInputDeviceList(list.data(),&n,sizeof(RAWINPUTDEVICELIST))==(UINT)-1) return nullptr;
    HANDLE firstMouse=nullptr;
    for(UINT i=0;i<n;i++){
        if(list[i].dwType!=RIM_TYPEMOUSE) continue;
        if(firstMouse==nullptr) firstMouse=list[i].hDevice;
        if(!IsArduinoDevice(list[i].hDevice)) return list[i].hDevice;
    }
    return firstMouse;
}

HINSTANCE g_hInst; HWND g_hWnd=nullptr; wchar_t g_cfgPath[MAX_PATH]={0};

// 调试日志：文件句柄一次性打开( g_hDbgLog )，面板用 EM_REPLACESEL 增量追加。
// toFile=false 时只进面板、不写文件(用于高频的防睡 MOVE，避免小周期时每秒写盘)。
HWND g_hLog=nullptr; std::wstring g_logBuf; CRITICAL_SECTION g_logCs;
HANDLE g_hDbgLog=INVALID_HANDLE_VALUE; wchar_t g_dbgPath[MAX_PATH]={0};
void LogDebug(const std::wstring& msg, bool toFile=true){
    wchar_t ts[32]; swprintf_s(ts,32,L"[%lu] ",GetTickCount());
    std::wstring line=std::wstring(ts)+msg+L"\r\n";
    bool trimmed=false;
    EnterCriticalSection(&g_logCs);
    g_logBuf+=line;
    if(g_logBuf.size()>16000){ g_logBuf.erase(0,g_logBuf.size()-16000); trimmed=true; }
    LeaveCriticalSection(&g_logCs);
    if(toFile && g_hDbgLog!=INVALID_HANDLE_VALUE){
        DWORD w=0; WriteFile(g_hDbgLog,line.c_str(),(DWORD)(line.size()*sizeof(wchar_t)),&w,nullptr);
    }
    if(g_hLog&&IsWindow(g_hLog)){
        if(trimmed){
            SetWindowTextW(g_hLog,g_logBuf.c_str());
            int len=GetWindowTextLengthW(g_hLog);
            SendMessageW(g_hLog,EM_SETSEL,(WPARAM)len,(LPARAM)len);
        } else {
            int len=GetWindowTextLengthW(g_hLog);
            SendMessageW(g_hLog,EM_SETSEL,(WPARAM)len,(LPARAM)len);
            SendMessageW(g_hLog,EM_REPLACESEL,0,(LPARAM)line.c_str());
        }
    }
}
int g_uiCount=0; DWORD g_uiLast=0;

// ---- 工具 ----------------------------------------------------------------
std::wstring ToLower(std::wstring s){ std::transform(s.begin(),s.end(),s.begin(),::towlower); return s; }
std::wstring Trim(const std::wstring& s){ size_t a=s.find_first_not_of(L" \t\r\n"),b=s.find_last_not_of(L" \t\r\n"); return (a==std::wstring::npos)?L"":s.substr(a,b-a+1); }
void GetModuleDir(wchar_t*p,size_t sz){ GetModuleFileNameW(nullptr,p,(DWORD)sz); wchar_t*x=wcsrchr(p,L'\\'); if(x)*x=0; }
std::wstring ModToStr(UINT m){ std::wstring s; if(m&MOD_CONTROL)s+=L"Ctrl+"; if(m&MOD_ALT)s+=L"Alt+"; if(m&MOD_SHIFT)s+=L"Shift+"; if(m&MOD_WIN)s+=L"Win+"; if(!s.empty())s.pop_back(); return s; }
std::wstring VkToName(UINT vk){ if(vk>='A'&&vk<='Z')return std::wstring(1,(wchar_t)vk); if(vk>=VK_F1&&vk<=VK_F12)return L"F"+std::to_wstring(vk-VK_F1+1); return L"?"; }
void ParseHotkey(const std::wstring& s,UINT&mod,UINT&vk){ mod=0;vk=0; std::wstring t=ToLower(s); size_t p=0; std::wstring tok; while((p=t.find(L'+'))!=std::wstring::npos){ tok=Trim(t.substr(0,p)); if(tok==L"ctrl")mod|=MOD_CONTROL; else if(tok==L"alt")mod|=MOD_ALT; else if(tok==L"shift")mod|=MOD_SHIFT; else if(tok==L"win")mod|=MOD_WIN; t=t.substr(p+1); } tok=Trim(t); if(tok.size()==1)vk=towupper(tok[0]); else if(tok[0]==L'f'&&tok.size()>1){int n=_wtoi(tok.c_str()+1); if(n>=1&&n<=12)vk=VK_F1+n-1;} }

// ---- 输入避让 (Auto-Avoid) ----------------------------------------------
// 连点(树莓派/AutoClick)优先级置于选定按键之下：这些键按下(或松键后短暂窗口内)时，
// 临时屏蔽自动连点，避免其在 ZZZ 等强输入要求游戏中冲掉 E / 闪避等按键。
// 避让键可从键盘任意键 + 鼠标右键中多选。
#define VK_AVOID_RMB 0x200  // 避让集中"鼠标右键"哨兵值(普通键盘 VK 范围 1..255)
static bool      g_avEnabled=false;
static bool      g_avVK[256]={false};
static bool      g_avRMB=false;
static LONG      g_avHold=0;        // 当前被按住(未松开)的避让键计数
static ULONGLONG g_avLastUp=0;     // 最近一次避让键松开的时刻
static bool      g_avCapturing=false;
static bool      g_avPrevDown[256]={false};
static HHOOK     g_avKbHook=nullptr;
static bool      g_avPollDown=false;       // 轮询兜底：GetAsyncKeyState 检测到的"有避让键正按住"
static ULONGLONG g_avLastDownTick=0;       // 最近一次(轮询或钩子)检测到避让键按下的时刻

static std::wstring AvKeyName(int code){
    if(code==VK_AVOID_RMB) return L"鼠标右键 (RMB)";
    if(code>='A'&&code<='Z') return std::wstring(1,(wchar_t)code);
    if(code>=VK_F1&&code<=VK_F12) return L"F"+std::to_wstring(code-VK_F1+1);
    UINT sc=MapVirtualKeyW((UINT)code,MAPVK_VK_TO_VSC);
    wchar_t nm[64]={0};
    if(sc&&GetKeyNameTextW((LONG)(sc<<16),nm,64)&&nm[0]) return nm;
    return L"VK"+std::to_wstring(code);
}
static void AvRebuild(){            // 由 config.avKeys 重建运行时快速查表(并清状态)
    for(int i=0;i<256;i++) g_avVK[i]=false; g_avRMB=false;
    for(int c:g_config.avKeys){ if(c==VK_AVOID_RMB) g_avRMB=true; else if(c>=0&&c<256) g_avVK[c]=true; }
    g_avEnabled=g_config.avEnabled;
    g_avHold=0; for(int i=0;i<256;i++) g_avPrevDown[i]=false; g_avLastUp=0;
}
static void AvAddKey(int code){ for(int c:g_config.avKeys) if(c==code) return; g_config.avKeys.push_back(code); AvRebuild(); }
static bool AvIsMember(int code){ if(code==VK_AVOID_RMB) return g_avRMB; if(code>=0&&code<256) return g_avVK[code]; return false; }
static void AvKeyDown(int code){ if(AvIsMember(code)){ InterlockedIncrement(&g_avHold); g_avLastDownTick=GetTickCount64(); } }
static void AvKeyUp(int code){ if(AvIsMember(code)){ LONG v=InterlockedDecrement(&g_avHold); if(v<0)g_avHold=0; g_avLastUp=GetTickCount64(); g_avLastDownTick=GetTickCount64(); } }
// 轮询兜底：即便低层键盘/鼠标钩子被连点自身使用的 WH_JOURNALPLAYBACK(日志回放)钩子或游戏干扰未触发，
// 也用 GetAsyncKeyState 实时检测避让键是否正按住，确保避让 100% 生效。
static void AvUpdatePoll(){
    if(!g_avEnabled || g_config.avKeys.empty()){ g_avPollDown=false; return; }
    bool any=false; ULONGLONG now=GetTickCount64();
    for(int c:g_config.avKeys){
        SHORT st = (c==VK_AVOID_RMB)? GetAsyncKeyState(VK_RBUTTON) : GetAsyncKeyState(c);
        if(st&0x8000){ any=true; g_avLastDownTick=now; }
    }
    g_avPollDown=any;
}
static bool AvSuppressed(){ ULONGLONG now=GetTickCount64();
    return g_avEnabled && (g_avHold>0 || g_avPollDown || (now-g_avLastDownTick) < (ULONGLONG)g_config.avHoldMs); }
static void AvRefreshList(HWND hw){ HWND lb=GetDlgItem(hw,IDC_AV_LIST); if(!lb)return; ListBox_ResetContent(lb); for(int c:g_config.avKeys) ListBox_AddString(lb,AvKeyName(c).c_str()); }
static void AvSyncUI(){ if(g_hWnd&&IsWindow(g_hWnd)){ HWND add=GetDlgItem(g_hWnd,IDC_AV_ADD); if(add) SetWindowTextW(add, g_avCapturing?L"按键中…点此取消":L"添加避让键"); AvRefreshList(g_hWnd); } }

// ---- 配置读写 ------------------------------------------------------------
void LoadConfig(){
    g_config=Config();
    wchar_t buf[4096];
    GetPrivateProfileStringW(L"UI",L"Hotkey",L"Ctrl+Alt+H",buf,256,g_cfgPath); ParseHotkey(buf,g_config.uiMod,g_config.uiVk);
    g_config.uiThreshold=GetPrivateProfileIntW(L"UI",L"Threshold",5,g_cfgPath);
    g_config.uiTimeWindow=GetPrivateProfileIntW(L"UI",L"TimeWindow",3000,g_cfgPath);
    g_config.autoStart=GetPrivateProfileIntW(L"UI",L"AutoStart",1,g_cfgPath)!=0;
    g_config.runAsAdmin=GetPrivateProfileIntW(L"UI",L"RunAsAdmin",1,g_cfgPath)!=0;
    GetPrivateProfileStringW(L"UI",L"SelfRename",L"BossKeyLite.exe",buf,256,g_cfgPath); g_config.selfRename=buf;
    for(int i=1;i<=MAX_GROUPS;i++){
        std::wstring sec=L"Group."+std::to_wstring(i);
        wchar_t nameBuf[128]={0};
        GetPrivateProfileStringW(sec.c_str(),L"Name",L"",nameBuf,128,g_cfgPath);
        if(!nameBuf[0]) continue;
        ActionGroup g; g.name=nameBuf;
        GetPrivateProfileStringW(sec.c_str(),L"Minimize",L"Ctrl+Alt+M",buf,256,g_cfgPath); ParseHotkey(buf,g.minMod,g.minVk);
        GetPrivateProfileStringW(sec.c_str(),L"Kill",L"Ctrl+Alt+K",buf,256,g_cfgPath); ParseHotkey(buf,g.killMod,g.killVk);
        GetPrivateProfileStringW(sec.c_str(),L"Processes",L"",buf,4096,g_cfgPath);
        if(buf[0]){ std::wstring pl(buf); std::wistringstream ss(pl); std::wstring item; while(std::getline(ss,item,L';')){ item=Trim(item); if(!item.empty()) g.processes.push_back(item); } }
        g_config.groups.push_back(g);
    }
    if(g_config.groups.empty()){
        ActionGroup d; d.name=L"默认组"; d.minMod=MOD_CONTROL|MOD_ALT; d.minVk='M'; d.killMod=MOD_CONTROL|MOD_ALT; d.killVk='K';
        g_config.groups.push_back(d);
    }
    GetPrivateProfileStringW(L"AutoClick",L"Hotkey",L"Ctrl+Alt+A",buf,256,g_cfgPath); ParseHotkey(buf,g_config.acHotkeyMod,g_config.acHotkeyVk);
    g_config.acTriggerClicks=GetPrivateProfileIntW(L"AutoClick",L"TriggerClicks",5,g_cfgPath);
    g_config.acTriggerWindow=GetPrivateProfileIntW(L"AutoClick",L"TriggerWindow",1000,g_cfgPath);
    g_config.acCPSMin=GetPrivateProfileIntW(L"AutoClick",L"CPSMin",20,g_cfgPath);
    g_config.acCPSMax=GetPrivateProfileIntW(L"AutoClick",L"CPSMax",30,g_cfgPath);
    g_config.acUseArduino=GetPrivateProfileIntW(L"AutoClick",L"UseArduino",0,g_cfgPath)!=0;
    GetPrivateProfileStringW(L"AutoClick",L"ComPort",L"COM11",buf,64,g_cfgPath); g_config.acComPort=buf;
    g_config.acBeep=GetPrivateProfileIntW(L"AutoClick",L"Beep",1,g_cfgPath)!=0;
    g_config.acEnabled=false;  // 启动时恒为关闭(保护硬盘)
    g_config.ksEnabled=GetPrivateProfileIntW(L"KeepAwake",L"Enabled",0,g_cfgPath)!=0;
    g_config.ksSeconds=GetPrivateProfileIntW(L"KeepAwake",L"Seconds",-1,g_cfgPath);
    g_config.ksInterval=GetPrivateProfileIntW(L"KeepAwake",L"Interval",60,g_cfgPath);
    g_config.ksMovePx=GetPrivateProfileIntW(L"KeepAwake",L"MovePx",1,g_cfgPath);
    g_config.ksPortEnabled=GetPrivateProfileIntW(L"KeepAwake",L"PortEnabled",1,g_cfgPath)!=0;
    g_config.ksPort=GetPrivateProfileIntW(L"KeepAwake",L"Port",18888,g_cfgPath);
    // 输入避让
    g_config.avEnabled=GetPrivateProfileIntW(L"Avoid",L"Enabled",0,g_cfgPath)!=0;
    g_config.avHoldMs=GetPrivateProfileIntW(L"Avoid",L"HoldMs",250,g_cfgPath); if(g_config.avHoldMs<0)g_config.avHoldMs=250;
    wchar_t abuf[4096]; GetPrivateProfileStringW(L"Avoid",L"Keys",L"",abuf,4096,g_cfgPath);
    g_config.avKeys.clear();
    { std::wstring ks(abuf); std::wistringstream ass(ks); std::wstring item;
      while(std::getline(ass,item,L';')){ item=Trim(item); if(item.empty())continue;
        if(item==L"RMB") g_config.avKeys.push_back(VK_AVOID_RMB);
        else { int v=_wtoi(item.c_str()); if(v>0) g_config.avKeys.push_back(v); } } }
}
void SaveConfig(){
    for(int i=1;i<=MAX_GROUPS+2;i++) WritePrivateProfileStringW((L"Group."+std::to_wstring(i)).c_str(),nullptr,nullptr,g_cfgPath);
    WritePrivateProfileStringW(L"UI",L"Hotkey",(ModToStr(g_config.uiMod)+L"+"+VkToName(g_config.uiVk)).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"UI",L"Threshold",std::to_wstring(g_config.uiThreshold).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"UI",L"TimeWindow",std::to_wstring(g_config.uiTimeWindow).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"UI",L"AutoStart",g_config.autoStart?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"UI",L"RunAsAdmin",g_config.runAsAdmin?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"UI",L"SelfRename",g_config.selfRename.c_str(),g_cfgPath);
    for(size_t i=0;i<g_config.groups.size();i++){
        auto& g=g_config.groups[i];
        std::wstring sec=L"Group."+std::to_wstring(i+1);
        WritePrivateProfileStringW(sec.c_str(),L"Name",g.name.c_str(),g_cfgPath);
        WritePrivateProfileStringW(sec.c_str(),L"Minimize",(ModToStr(g.minMod)+L"+"+VkToName(g.minVk)).c_str(),g_cfgPath);
        WritePrivateProfileStringW(sec.c_str(),L"Kill",(ModToStr(g.killMod)+L"+"+VkToName(g.killVk)).c_str(),g_cfgPath);
        std::wstring pl; for(size_t j=0;j<g.processes.size();j++){ if(j)pl+=L";"; pl+=g.processes[j]; }
        WritePrivateProfileStringW(sec.c_str(),L"Processes",pl.c_str(),g_cfgPath);
    }
    for(size_t i=g_config.groups.size()+1;i<=(size_t)MAX_GROUPS;i++) WritePrivateProfileStringW((L"Group."+std::to_wstring(i)).c_str(),nullptr,nullptr,g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"Enabled",L"0",g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"Hotkey",(ModToStr(g_config.acHotkeyMod)+L"+"+VkToName(g_config.acHotkeyVk)).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"TriggerClicks",std::to_wstring(g_config.acTriggerClicks).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"TriggerWindow",std::to_wstring(g_config.acTriggerWindow).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"CPSMin",std::to_wstring(g_config.acCPSMin).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"CPSMax",std::to_wstring(g_config.acCPSMax).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"UseArduino",g_config.acUseArduino?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"ComPort",g_config.acComPort.c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"Beep",g_config.acBeep?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"KeepAwake",L"Enabled",g_config.ksEnabled?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"KeepAwake",L"Seconds",std::to_wstring(g_config.ksSeconds).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"KeepAwake",L"Interval",std::to_wstring(g_config.ksInterval).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"KeepAwake",L"MovePx",std::to_wstring(g_config.ksMovePx).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"KeepAwake",L"PortEnabled",g_config.ksPortEnabled?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"KeepAwake",L"Port",std::to_wstring(g_config.ksPort).c_str(),g_cfgPath);
    // 输入避让
    WritePrivateProfileStringW(L"Avoid",L"Enabled",g_config.avEnabled?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"Avoid",L"HoldMs",std::to_wstring(g_config.avHoldMs).c_str(),g_cfgPath);
    { std::wstring ks; for(size_t i=0;i<g_config.avKeys.size();i++){ if(i)ks+=L";"; ks+=(g_config.avKeys[i]==VK_AVOID_RMB)?L"RMB":std::to_wstring(g_config.avKeys[i]); }
      WritePrivateProfileStringW(L"Avoid",L"Keys",ks.c_str(),g_cfgPath); }
}
void CreateDefaultConfig(){ SaveConfig(); }

// ---- 安装向导(首次运行) --------------------------------------------------
bool RunInstaller(wchar_t* outCfg, size_t sz){
    MessageBoxW(nullptr,(std::wstring(APP_VER)+L" 首次启动\n\n请选择安装目录，程序将创建 BossKeyLite.exe、config.ini 和 README.txt。").c_str(),L"安装向导",MB_OK|MB_ICONINFORMATION);
    wchar_t installDir[MAX_PATH]={0}; bool ok=false;
    HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE); bool nu=SUCCEEDED(hr);
    IFileOpenDialog*pDlg=nullptr;
    if(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_ALL,IID_IFileOpenDialog,(void**)&pDlg))){
        DWORD opt=0; pDlg->GetOptions(&opt); pDlg->SetOptions(opt|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DEFAULTNOMINIMODE);
        pDlg->SetTitle(L"请选择 BossKeyLite 的安装目录");
        if(SUCCEEDED(pDlg->Show(nullptr))){ IShellItem*pi=nullptr; if(SUCCEEDED(pDlg->GetResult(&pi))){ PWSTR ps=nullptr; if(SUCCEEDED(pi->GetDisplayName(SIGDN_FILESYSPATH,&ps))){ wcscpy_s(installDir,MAX_PATH,ps); CoTaskMemFree(ps); ok=true; } pi->Release(); } }
        pDlg->Release();
    }
    if(nu) CoUninitialize();
    if(!ok) return false;

    wchar_t src[MAX_PATH],dst[MAX_PATH]; GetModuleFileNameW(nullptr,src,MAX_PATH);
    swprintf_s(dst,MAX_PATH,L"%s\\BossKeyLite.exe",installDir);
    if(_wcsicmp(src,dst)!=0){ if(!CopyFileW(src,dst,FALSE)){ MessageBoxW(nullptr,L"复制失败，请检查权限和磁盘空间。",L"错误",MB_OK|MB_ICONERROR); return false; } }
    swprintf_s(outCfg,sz,L"%s\\config.ini",installDir);
    wcscpy_s(g_cfgPath,MAX_PATH,outCfg);
    CreateDefaultConfig();
    wchar_t rp[MAX_PATH]; swprintf_s(rp,MAX_PATH,L"%s\\README.txt",installDir);
    HANDLE hR=CreateFileW(rp,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(hR!=INVALID_HANDLE_VALUE){
        WORD b=0xFEFF; DWORD w;
        const wchar_t* txt=L"BossKeyLite v1.0 - 老板键工具（分组隐藏/连击/防睡）\r\n"
        L"=====================================================\r\n\r\n"
        L"功能:\r\n"
        L"  1. 进程隐藏/杀死 - 多组独立热键, 每组独立进程列表\r\n"
        L"  2. 鼠标连击辅助 - 热键开关, 单击N次后长按触发, 随机抖动防检测\r\n"
        L"  3. 管理员提权 - 任务计划, 开机不弹UAC\r\n"
        L"  4. 自身进程伪装 - 可重命名exe文件名\r\n"
        L"  5. 精确进程名匹配 - 填\"chrome.exe\"只匹配chrome\r\n"
        L"  6. 防止睡眠 - 保持系统/显示器唤醒, 并提供本地控制端口\r\n"
        L"  7. 输入避让 - 选定按键(键盘任意键+右键)激活时临时屏蔽连点, 连点优先级置于其下\r\n\r\n"
        L"默认快捷键:\r\n"
        L"  最小化:  Ctrl+Alt+M   杀死:  Ctrl+Alt+K\r\n"
        L"  呼出面板: Ctrl+Alt+H 连按5次(3秒内)\r\n"
        L"  连击开关: Ctrl+Alt+A (每次重启需重新开启)\r\n\r\n"
        L"防止睡眠端口(127.0.0.1):\r\n"
        L"  ON [秒] [周期] [px]   启用(-1=长期)\r\n"
        L"  OFF                  停用\r\n"
        L"  STATUS               查询\r\n\r\n"
        L"退出: 任务管理器结束 BossKeyLite.exe\r\n";
        WriteFile(hR,&b,sizeof(b),&w,nullptr); WriteFile(hR,txt,(DWORD)(wcslen(txt)*sizeof(wchar_t)),&w,nullptr); CloseHandle(hR);
    }
    ShellExecuteW(nullptr,L"open",rp,nullptr,nullptr,SW_SHOW);
    if(_wcsicmp(src,dst)!=0){ MessageBoxW(nullptr,(std::wstring(L"安装完成！\n")+installDir).c_str(),L"BossKeyLite",MB_OK|MB_ICONINFORMATION); SHELLEXECUTEINFOW si={sizeof(si)}; si.lpFile=dst; si.nShow=SW_HIDE; ShellExecuteExW(&si); return false; }
    return true;
}

// ---- 进程操作 ------------------------------------------------------------
bool MatchProcess(const std::wstring& rule, const std::wstring& exeName){
    std::wstring r=ToLower(Trim(rule));
    std::wstring e=ToLower(exeName);
    if(r.size()<4 || r.substr(r.size()-4)!=L".exe") r+=L".exe";
    return r==e;
}
void ActOnGroup(const ActionGroup& g, bool kill){
    LogDebug(std::wstring(L"[BossKey] 操作=")+(kill?L"结束进程(KILL)":L"最小化(MINIMIZE)")+L" 组="+g.name);
    HANDLE hSnap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(hSnap==INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe={sizeof(pe)};
    if(Process32FirstW(hSnap,&pe)){
        do {
            for(auto& r:g.processes){
                if(!MatchProcess(r,pe.szExeFile)) continue;
                if(kill){
                    HANDLE hP=OpenProcess(PROCESS_TERMINATE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pe.th32ProcessID);
                    if(hP){ TerminateProcess(hP,0); WaitForSingleObject(hP,2000); CloseHandle(hP); LogDebug(L"[BossKey] KILL "+std::wstring(pe.szExeFile)+L" pid="+std::to_wstring(pe.th32ProcessID)); }
                }
                break;
            }
        } while(Process32NextW(hSnap,&pe));
    }
    CloseHandle(hSnap);

    if(!kill){
        EnumWindows([](HWND hw,LPARAM lp)->BOOL{
            ActionGroup* pg=(ActionGroup*)lp;
            if(!IsWindow(hw)||!IsWindowVisible(hw)) return TRUE;
            DWORD pid=0; GetWindowThreadProcessId(hw,&pid);
            HANDLE hp=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
            if(!hp) return TRUE;
            wchar_t ip[MAX_PATH]={0}; DWORD sz=MAX_PATH;
            if(QueryFullProcessImageNameW(hp,0,ip,&sz)){
                wchar_t* fn=wcsrchr(ip,L'\\');
                std::wstring n=fn?fn+1:ip;
                for(auto& r:pg->processes){
                    if(MatchProcess(r,n)){
                        ShowWindow(hw,SW_FORCEMINIMIZE);
                        LogDebug(L"[BossKey] MINIMIZE "+n);
                        SendMessageTimeoutW(hw,WM_SYSCOMMAND,SC_MINIMIZE,0,SMTO_ABORTIFHUNG,300,nullptr);
                        break;
                    }
                }
            }
            CloseHandle(hp);
            return TRUE;
        },(LPARAM)&g);
    }
}
void ActOnGroupByIndex(int idx, bool kill){
    if(idx>=0&&idx<(int)g_config.groups.size()) ActOnGroup(g_config.groups[idx],kill);
}

// ---- 鼠标连击辅助 --------------------------------------------------------
// WH_JOURNALPLAYBACK 回放队列(不带注入标志，能绕过部分反作弊检测)
static CRITICAL_SECTION g_jpCS;
static std::deque<EVENTMSG> g_jpQueue;
static bool g_jpInited=false;

LRESULT CALLBACK JournalPlaybackProc(int nCode,WPARAM wParam,LPARAM lParam){
    if(nCode==HC_GETNEXT){
        EVENTMSG* ev=(EVENTMSG*)lParam;
        EnterCriticalSection(&g_jpCS);
        if(!g_jpQueue.empty()){
            *ev=g_jpQueue.front(); g_jpQueue.pop_front();
            LeaveCriticalSection(&g_jpCS);
            return 0;
        }
        LeaveCriticalSection(&g_jpCS);
        return 1; // 无回放事件，走真实输入
    }
    return CallNextHookEx(nullptr,nCode,wParam,lParam);
}

// 物理左键是否已松开(用于停止连点)
bool PhysButtonReleased(){
    if(g_physMouse==nullptr) g_physMouse=FindPhysMouse();
    if(g_physMouse!=nullptr) return !g_physLeftDown;          // HOLD 模式：物理鼠标松开即停
    if(g_asyncLeftDown){ g_asyncUpSince=0; return false; }
    if(g_asyncUpSince==0) g_asyncUpSince=GetTickCount();
    return (GetTickCount()-g_asyncUpSince)>=40;              // 兜底去抖
}

DWORD WINAPI AutoClickThread(LPVOID p){
    AutoClickState* s=(AutoClickState*)p;
    std::mt19937 rng((unsigned)GetTickCount());
    if(!g_jpInited){ InitializeCriticalSection(&g_jpCS); g_jpInited=true; }
    std::wstring avNote = (g_avEnabled && !g_config.avKeys.empty()) ? (std::wstring(L" 避让=ON(")+std::to_wstring((int)g_config.avKeys.size())+L"键)") : std::wstring(L" 避让=OFF");
    LogDebug(L"[AutoClick] 连点开始 CPS="+std::to_wstring(g_config.acCPSMin)+L"-"+std::to_wstring(g_config.acCPSMax)+(g_config.acUseArduino?L" Arduino=ON":L" Arduino=OFF")+avNote);
    DWORD lastClickLog=0;
    bool loggedSupp=false;

    HANDLE hCom=INVALID_HANDLE_VALUE;
    if(g_config.acUseArduino){
        std::wstring port=L"\\\\.\\"+g_config.acComPort;
        hCom=CreateFileW(port.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
        if(hCom!=INVALID_HANDLE_VALUE){
            // 必须显式拉高 DTR/RTS：Mbed RP2040 USBSerial 靠 DTR 判断"主机已连接"，
            // 默认 HANDSHAKE 空闲会拉低 DTR 导致不回执。
            DCB dcb={0}; dcb.DCBlength=sizeof(dcb);
            GetCommState(hCom,&dcb);
            dcb.BaudRate=CBR_115200; dcb.ByteSize=8; dcb.Parity=NOPARITY; dcb.StopBits=ONESTOPBIT;
            dcb.fBinary=TRUE; dcb.fOutxCtsFlow=FALSE; dcb.fOutxDsrFlow=FALSE; dcb.fDsrSensitivity=FALSE;
            dcb.fOutX=FALSE; dcb.fInX=FALSE; dcb.fErrorChar=FALSE; dcb.fNull=FALSE; dcb.fAbortOnError=FALSE;
            dcb.fDtrControl=DTR_CONTROL_ENABLE; dcb.fRtsControl=RTS_CONTROL_ENABLE;
            SetCommState(hCom,&dcb);
            COMMTIMEOUTS to={0}; to.WriteTotalTimeoutConstant=200; to.ReadTotalTimeoutConstant=500; to.ReadIntervalTimeout=0;
            SetCommTimeouts(hCom,&to);
            PurgeComm(hCom,PURGE_RXCLEAR|PURGE_TXCLEAR);
            Sleep(300);
        } else {
            PlayTone(600,300); // 诊断：Arduino 串口打开失败
        }
    }

    g_asyncUpSince=0;
    if(g_physMouse==nullptr) g_physMouse=FindPhysMouse();
    HHOOK jpHook=SetWindowsHookExW(WH_JOURNALPLAYBACK,JournalPlaybackProc,g_hInst,0);

    while(!s->stop){
        AvUpdatePoll();
        if(AvSuppressed()){
            if(PhysButtonReleased()) break;
            if(!loggedSupp){ LogDebug(L"[Avoid] 优先级键激活，连点已临时屏蔽"); loggedSupp=true; }
            Sleep(15);
            continue;
        } else if(loggedSupp){ LogDebug(L"[Avoid] 优先级键释放，连点恢复"); loggedSupp=false; }
        int baseDelay=1000/(g_config.acCPSMin+(rng()%(g_config.acCPSMax-g_config.acCPSMin+1)));
        int jitter=(int)(baseDelay*0.18*((int)(rng()%200)-100)/100.0);
        int delay=baseDelay+jitter; if(delay<8)delay=8;

        if(hCom!=INVALID_HANDLE_VALUE){
            char cmd='C'; DWORD w=0;
            if(!WriteFile(hCom,&cmd,1,&w,nullptr)||w!=1) PlayTone(200,200); // 诊断：写串口失败
            char ack=0; DWORD n=0; bool gotK=false;
            DWORD t0=GetTickCount();
            while(GetTickCount()-t0<500){
                if(ReadFile(hCom,&ack,1,&n,nullptr)&&n==1){
                    if(ack=='K'){ gotK=true; break; }
                } else break;
            }
            if(PhysButtonReleased()) break;
            if(g_config.acBeep) PlayTone(1500,30);
            if(!gotK) PlayTone(250,120); // 诊断：本次 500ms 内无回执 K
            DWORD slStart=GetTickCount();
            while(GetTickCount()-slStart < (DWORD)delay){ Sleep(10); if(PhysButtonReleased()) break; }
            if(PhysButtonReleased()) break;
            if(GetTickCount()-lastClickLog>=1000){ LogDebug(L"[AutoClick] CLICK (Arduino通道)"); lastClickLog=GetTickCount(); }
            continue;
        }

        POINT pt; GetCursorPos(&pt);
        DWORD now=GetTickCount();
        EnterCriticalSection(&g_jpCS);
        EVENTMSG down; ZeroMemory(&down,sizeof(down));
        down.message=WM_LBUTTONDOWN; down.paramL=pt.x; down.paramH=pt.y; down.time=now; down.hwnd=WindowFromPoint(pt);
        g_jpQueue.push_back(down);
        EVENTMSG up=down; up.message=WM_LBUTTONUP; up.time=now+1;
        g_jpQueue.push_back(up);
        LeaveCriticalSection(&g_jpCS);
        if(!jpHook){
            INPUT in[2]={{INPUT_MOUSE,{0,0,0,MOUSEEVENTF_LEFTDOWN,0,0}},{INPUT_MOUSE,{0,0,0,MOUSEEVENTF_LEFTUP,0,0}}};
            SendInput(2,in,sizeof(INPUT));
        }
        Sleep(delay);
        if(GetTickCount()-lastClickLog>=1000){ wchar_t pos[40]; swprintf_s(pos,40,L"@(%d,%d)",pt.x,pt.y); LogDebug(L"[AutoClick] CLICK "+std::wstring(pos)); lastClickLog=GetTickCount(); }
        if(PhysButtonReleased()) break;
    }

    if(hCom!=INVALID_HANDLE_VALUE){
        char cmd='S'; DWORD w; WriteFile(hCom,&cmd,1,&w,nullptr);
        CloseHandle(hCom);
    }
    if(jpHook) UnhookWindowsHookEx(jpHook);
    LogDebug(L"[AutoClick] 连点停止 (userStop="+std::to_wstring((int)s->stop)+L")");
    s->active=false; s->clickCount=0; s->leftDown=false;
    g_avHold=0; g_avLastUp=0;            // 清避让状态，避免残留按住计数
    return 0;
}

// 长按确认线程：第6下按下后等待≥250ms；仍按住→触发(HOLD，松开即停)；提前松开→取消。
static const DWORD AC_HOLD_THRESHOLD_MS=250;
DWORD WINAPI ArmThread(LPVOID p){
    (void)p;
    Sleep(AC_HOLD_THRESHOLD_MS);
    if(!g_ac.arming) return 0;
    if(g_physMouse==nullptr) g_physMouse=FindPhysMouse();
    bool stillDown = (g_physMouse!=nullptr)
        ? g_physLeftDown
        : ((GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0);
    if(stillDown){
        g_ac.arming=false; g_ac.active=true; g_ac.stop=false;
        if(g_physMouse==nullptr) g_physMouse=FindPhysMouse();
        g_physLeftDown=true; g_asyncUpSince=0;
        PlayTone(1200,80);
        g_ac.thread=CreateThread(nullptr,0,AutoClickThread,&g_ac,0,nullptr);
    } else {
        g_ac.arming=false; g_ac.clickCount=0; g_ac.leftDown=false;
    }
    return 0;
}

LRESULT CALLBACK MouseLLHook(int nCode,WPARAM wp,LPARAM lp){
    if(nCode<0) return CallNextHookEx(nullptr,nCode,wp,lp);
    auto* m=(MSLLHOOKSTRUCT*)lp;
    if(m->flags&0x01) return CallNextHookEx(nullptr,nCode,wp,lp); // 过滤注入事件
    // ---- 输入避让：优先级键(右键)捕获/检测，置于 auto-click 门控之前 ----
    if(g_avEnabled || g_avCapturing){
        if(wp==WM_RBUTTONDOWN || wp==WM_RBUTTONUP){
            int code=VK_AVOID_RMB;
            if(g_avCapturing && wp==WM_RBUTTONDOWN){
                AvAddKey(code); g_avCapturing=false; AvSyncUI();
                LogDebug(L"[Avoid] 录制到: 鼠标右键 (RMB)");
                return 1; // 吞掉本次按键，不传给游戏
            }
            if(AvIsMember(code)){
                if(wp==WM_RBUTTONDOWN) AvKeyDown(code); else AvKeyUp(code);
                LogDebug(std::wstring(L"[Avoid] ")+(wp==WM_RBUTTONDOWN?L"DOWN ":L"UP   ")+L"RMB");
            }
            return CallNextHookEx(nullptr,nCode,wp,lp); // 不吞右键本身，仅屏蔽连点
        }
    }
    // ---- auto-click 触发逻辑(原有) ----
    if(!g_ac.enabled) return CallNextHookEx(nullptr,nCode,wp,lp);
    if(g_ac.active) return CallNextHookEx(nullptr,nCode,wp,lp);
    if(g_ac.arming) return CallNextHookEx(nullptr,nCode,wp,lp);

    DWORD now=GetTickCount();
    if(wp==WM_LBUTTONDOWN){
        if(!g_ac.leftDown){
            g_ac.leftDown=true;
            if(g_ac.clickCount>=g_config.acTriggerClicks){   // 进入长按确认，不直接触发
                g_ac.arming=true;
                HANDLE h=CreateThread(nullptr,0,ArmThread,&g_ac,0,nullptr);
                if(h) CloseHandle(h);
            }
        }
    } else if(wp==WM_LBUTTONUP){
        if(!g_ac.leftDown) return CallNextHookEx(nullptr,nCode,wp,lp);
        g_ac.leftDown=false;
        if(g_ac.arming) return CallNextHookEx(nullptr,nCode,wp,lp);
        if(!g_ac.lastClickTime||(now-g_ac.lastClickTime)>g_config.acTriggerWindow) g_ac.clickCount=1;
        else g_ac.clickCount++;
        g_ac.lastClickTime=now;
    }
    return CallNextHookEx(nullptr,nCode,wp,lp);
}

// 键盘低层钩子：用于输入避让的按键捕获与检测(可捕获键盘任意键)
LRESULT CALLBACK KeyboardLLHook(int nCode,WPARAM wp,LPARAM lp){
    if(nCode<0) return CallNextHookEx(nullptr,nCode,wp,lp);
    auto* k=(KBDLLHOOKSTRUCT*)lp;
    bool down=(wp==WM_KEYDOWN||wp==WM_SYSKEYDOWN);
    if(g_avCapturing){
        if(k->vkCode==VK_ESCAPE){ g_avCapturing=false; AvSyncUI(); return CallNextHookEx(nullptr,nCode,wp,lp); }
        if(down){
            AvAddKey((int)k->vkCode); g_avCapturing=false; AvSyncUI();
            LogDebug(L"[Avoid] 录制到按键: "+AvKeyName((int)k->vkCode)+L" (VK="+std::to_wstring(k->vkCode)+L")");
            return 1; // 吞掉本次按键，不传给游戏
        }
        return CallNextHookEx(nullptr,nCode,wp,lp);
    }
    if(g_avEnabled){
        int code=(int)k->vkCode;
        if(AvIsMember(code)){
            int idx=code&0xFF;
            if(down){ if(!g_avPrevDown[idx]){ g_avPrevDown[idx]=true; AvKeyDown(code); } }
            else { g_avPrevDown[idx]=false; AvKeyUp(code); }
            LogDebug(std::wstring(L"[Avoid] ")+(down?L"DOWN ":L"UP   ")+AvKeyName(code));
        }
    }
    return CallNextHookEx(nullptr,nCode,wp,lp);
}

void ToggleAutoClick(){
    g_config.acEnabled=!g_config.acEnabled; g_ac.enabled=g_config.acEnabled;
    if(g_ac.enabled){
        g_ac.clickCount=0; g_ac.leftDown=false; g_ac.active=false; g_ac.stop=false; g_ac.arming=false;
        g_physMouse=nullptr; g_physMouseName.clear(); g_physLeftDown=false; g_asyncUpSince=0; g_lastPhysRawTime=0;
        std::wstring msg=L"AutoClick enabled\n\nClick "+std::to_wstring(g_config.acTriggerClicks)+L" times, then HOLD the next click (keep pressed) to start; release to stop.";
        if(g_config.runAsAdmin&&!IsRunningAsAdmin()) msg+=L"\n\n注意: 当前非管理员权限，游戏以管理员运行时连点会被UIPI拦截，请以管理员重跑。";
        MessageBoxW(nullptr,msg.c_str(),L"BossKeyLite",MB_OK|MB_ICONINFORMATION);
        g_ac.clickCount=0; g_ac.leftDown=false;
    } else {
        g_ac.stop=true; g_ac.leftDown=false; g_ac.active=false; g_ac.arming=false; g_ac.clickCount=0;
        g_physMouse=nullptr; g_physMouseName.clear(); g_physLeftDown=false; g_asyncUpSince=0; g_lastPhysRawTime=0;
        if(g_ac.thread){ WaitForSingleObject(g_ac.thread,500); CloseHandle(g_ac.thread); g_ac.thread=nullptr; }
        MessageBoxW(nullptr,L"AutoClick disabled.",L"BossKeyLite",MB_OK|MB_ICONINFORMATION);
    }
    SaveConfig();
}

// ===================== 防止睡眠 =====================
// SetThreadExecutionState 保持系统+显示器唤醒；并按周期注入净位移为0的鼠标轻移对抗强制锁屏。
void StopKeepAwake(){
    HANDLE th=g_ks.thread;          // 缓存句柄：线程退出会自置 nullptr，避免读到空句柄泄漏
    if(th){
        g_ks.stop=true;
        WaitForSingleObject(th,2000);
        CloseHandle(th);
    }
    g_ks.thread=nullptr; g_ks.active=false;
}
void SetKeepAwake(bool on,int seconds,int interval,int movePx){
    if(on){
        if(g_ks.active) StopKeepAwake();
        g_ks.durationSec=(seconds<0)?-1:seconds;
        g_ks.intervalSec=(interval<1)?1:interval;
        g_ks.movePx=(movePx<1)?1:movePx;
        g_ks.startTick=0; g_ks.stop=false; g_ks.active=true;
        g_ks.thread=CreateThread(nullptr,0,KeepAwakeThread,&g_ks,0,nullptr);
    } else StopKeepAwake();
}
DWORD WINAPI KeepAwakeThread(LPVOID p){
    KeepAwakeState* s=(KeepAwakeState*)p;
    s->startTick=GetTickCount();
    LogDebug(L"[KeepAwake] START dur="+std::to_wstring(s->durationSec)+L" iv="+std::to_wstring(s->intervalSec)+L"s px=±"+std::to_wstring(s->movePx));
    while(!s->stop){
        SetThreadExecutionState(ES_CONTINUOUS|ES_SYSTEM_REQUIRED|ES_DISPLAY_REQUIRED);
        INPUT in[2]={0};
        in[0].type=INPUT_MOUSE; in[0].mi.dx=(LONG)s->movePx; in[0].mi.dy=0; in[0].mi.dwFlags=MOUSEEVENTF_MOVE;
        in[1].type=INPUT_MOUSE; in[1].mi.dx=-(LONG)s->movePx; in[1].mi.dy=0; in[1].mi.dwFlags=MOUSEEVENTF_MOVE;
        SendInput(2,in,sizeof(INPUT));
        LogDebug(L"[KeepAwake] MOVE ±"+std::to_wstring(s->movePx)+L"px",false); // 高频，仅进面板不写文件
        if(s->durationSec>0){
            DWORD el=(GetTickCount()-s->startTick)/1000;
            if((int)el>=(int)s->durationSec) break;
        }
        int total=s->intervalSec*1000; if(total<400)total=400;
        const int chunk=400;
        for(int t=0;t<total;){
            if(s->stop) break;
            int sl=(total-t<chunk)?(total-t):chunk;
            Sleep(sl); t+=sl;
        }
    }
    SetThreadExecutionState(ES_CONTINUOUS);
    LogDebug(L"[KeepAwake] STOP");
    s->active=false; s->thread=nullptr;
    return 0;
}

// ===================== 本地控制端口 =====================
// 文本协议(仅 127.0.0.1)：ON [秒] [周期] [px] / OFF / STATUS
static bool IEqualsPrefix(const std::string& s,const char* pre){
    size_t n=strlen(pre);
    if(s.size()<n) return false;
    for(size_t i=0;i<n;i++) if(tolower((unsigned char)s[i])!=tolower((unsigned char)pre[i])) return false;
    return true;
}
void HandleClient(SOCKET cs){
    char buf[256]; int total=0;
    timeval tv; tv.tv_sec=3; tv.tv_usec=0; fd_set rfds;
    while(total<(int)sizeof(buf)-1){
        FD_ZERO(&rfds); FD_SET(cs,&rfds);
        if(select(0,&rfds,nullptr,nullptr,&tv)<=0) break;
        char c; int r=recv(cs,&c,1,0);
        if(r<=0) break;
        if(c=='\n') break;
        if(c!='\r') buf[total++]=c;
    }
    buf[total]=0;
    std::string cmd=buf;
    while(!cmd.empty()&&(cmd.back()==' '||cmd.back()=='\t'||cmd.back()=='\r'||cmd.back()=='\n')) cmd.pop_back();
    while(!cmd.empty()&&(cmd[0]==' '||cmd[0]=='\t')) cmd.erase(0,1);

    std::string resp="ERR UNKNOWN_CMD Use: ON [seconds] [interval] [movePx] | OFF | STATUS\r\n";
    LogDebug(L"[Port] RECV: "+std::wstring(cmd.begin(),cmd.end()));
    if(IEqualsPrefix(cmd,"ON")){
        int sec=-1, iv=-1, px=-1;
        char* q=(char*)cmd.c_str()+2; while(*q==' '||*q=='\t')q++;
        if(*q){ sec=(int)strtol(q,&q,10); while(*q==' '||*q=='\t')q++; if(*q){ iv=(int)strtol(q,&q,10); while(*q==' '||*q=='\t')q++; if(*q) px=(int)strtol(q,nullptr,10); } }
        if(sec<0) sec=g_config.ksSeconds;
        if(iv<1) iv=g_config.ksInterval;
        if(px<1) px=g_config.ksMovePx;
        SetKeepAwake(true,sec,iv,px);
        resp="OK ACTIVE=1 DURATION="+std::to_string(sec)+" INTERVAL="+std::to_string(iv)+" MOVE=±"+std::to_string(px)+"\r\n";
    } else if(IEqualsPrefix(cmd,"OFF")){
        SetKeepAwake(false,0,0);
        resp="OK ACTIVE=0\r\n";
    } else if(IEqualsPrefix(cmd,"STATUS")){
        std::string rem;
        if(g_ks.active && g_ks.durationSec>0){
            int left=(int)(g_ks.durationSec-(GetTickCount()-g_ks.startTick)/1000); if(left<0)left=0;
            rem=" REMAIN="+std::to_string(left);
        }
        resp=std::string("ACTIVE=")+(g_ks.active?"1":"0")+" DURATION="+std::to_string(g_ks.durationSec)
            +" INTERVAL="+std::to_string(g_ks.intervalSec)+" MOVE=±"+std::to_string(g_ks.movePx)+rem+"\r\n";
    }
    LogDebug(L"[Port] SEND: "+std::wstring(resp.begin(),resp.end()-2));
    send(cs,resp.c_str(),(int)resp.size(),0);
}
DWORD WINAPI PortServerThread(LPVOID){
    WSADATA wsa; if(WSAStartup(MAKEWORD(2,2),&wsa)!=0) return 0;
    SOCKET ls=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(ls==INVALID_SOCKET){ WSACleanup(); return 0; }
    int opt=1; setsockopt(ls,SOL_SOCKET,SO_REUSEADDR,(const char*)&opt,sizeof(opt));
    sockaddr_in addr; memset(&addr,0,sizeof(addr));
    addr.sin_family=AF_INET; addr.sin_addr.s_addr=inet_addr("127.0.0.1"); addr.sin_port=htons((u_short)g_port.port);
    if(bind(ls,(sockaddr*)&addr,sizeof(addr))==SOCKET_ERROR){ closesocket(ls); WSACleanup(); return 0; }
    if(listen(ls,SOMAXCONN)==SOCKET_ERROR){ closesocket(ls); WSACleanup(); return 0; }
    g_port.listenSock=ls;
    LogDebug(L"[Port] LISTEN 127.0.0.1:"+std::to_wstring(g_port.port));
    while(!g_port.stop){
        fd_set rfds; FD_ZERO(&rfds); FD_SET(ls,&rfds);
        timeval tv; tv.tv_sec=1; tv.tv_usec=0;
        if(select(0,&rfds,nullptr,nullptr,&tv)>0 && FD_ISSET(ls,&rfds)){
            SOCKET cs=accept(ls,nullptr,nullptr);
            if(cs!=INVALID_SOCKET){ LogDebug(L"[Port] CONNECT"); HandleClient(cs); closesocket(cs); }
        }
    }
    closesocket(ls); g_port.listenSock=INVALID_SOCKET;
    WSACleanup();
    return 0;
}
void StartPortServer(){
    if(g_port.thread) return;
    g_port.stop=false; g_port.enabled=true;
    g_port.thread=CreateThread(nullptr,0,PortServerThread,&g_port,0,nullptr);
}
void StopPortServer(){
    g_port.stop=true; g_port.enabled=false;
    HANDLE th=g_port.thread;       // 等 5s：HandleClient 在 select 最多阻塞 3s，2s 放弃会留下存活线程导致重 bind 失败
    if(th){ WaitForSingleObject(th,5000); CloseHandle(th); }
    g_port.thread=nullptr;
}

// Raw Input 物理鼠标：用独立窗口过程处理 WM_INPUT(即便主泵被模态弹窗阻塞，模态循环
// 内的 DispatchMessage 仍回调本过程)，保证弹窗开着时触发连点也能即时感知松开。
static LRESULT CALLBACK RawInputWndProc(HWND hw,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INPUT){
        UINT sz=0;
        GetRawInputData((HRAWINPUT)lp,RID_INPUT,nullptr,&sz,sizeof(RAWINPUTHEADER));
        if(sz>0 && sz<=4096){
            std::vector<BYTE> buf(sz);
            if(GetRawInputData((HRAWINPUT)lp,RID_INPUT,buf.data(),&sz,sizeof(RAWINPUTHEADER))!=(UINT)-1 && sz>0){
                RAWINPUT* raw=(RAWINPUT*)buf.data();
                if(raw->header.dwType==RIM_TYPEMOUSE){
                    USHORT f=raw->data.mouse.usButtonFlags;
                    bool down=(f&RI_MOUSE_LEFT_BUTTON_DOWN)!=0;
                    bool up=(f&RI_MOUSE_LEFT_BUTTON_UP)!=0;
                    if(down||up){
                        HANDLE dev=raw->header.hDevice;
                        std::wstring dname;
                        { UINT s2=0; GetRawInputDeviceInfoW(dev,RIDI_DEVICENAME,nullptr,&s2);
                          if(s2>1){ std::vector<wchar_t> b(s2);
                            if(GetRawInputDeviceInfoW(dev,RIDI_DEVICENAME,b.data(),&s2)!=(UINT)-1) dname=b.data(); } }
                        // 首个产生 left-down 的设备即物理鼠标(Arduino 的 down 在连点开始后才有)。
                        if(g_physMouseName.empty() && down && !dname.empty()){
                            g_physMouseName=dname; g_physMouse=dev;
                        }
                        if(!g_physMouseName.empty()){
                            if(dname==g_physMouseName){   // Arduino 名不同自然被忽略
                                g_physMouse=dev; g_lastPhysRawTime=GetTickCount();
                                if(down) g_physLeftDown=true;
                                if(up)   g_physLeftDown=false;
                            }
                        } else {
                            if(g_physMouse==nullptr && down) g_physMouse=dev;
                            if(dev==g_physMouse){
                                g_lastPhysRawTime=GetTickCount();
                                if(down) g_physLeftDown=true;
                                if(up)   g_physLeftDown=false;
                            }
                        }
                    }
                }
            }
        }
        return 0;
    }
    return DefWindowProcW(hw,msg,wp,lp);
}

// ---- 自启动 --------------------------------------------------------------
void RunSchtasks(const wchar_t* args,bool elev=true){
    wchar_t sd[MAX_PATH]; GetSystemDirectoryW(sd,MAX_PATH); std::wstring cmd=std::wstring(sd)+L"\\schtasks.exe "+args;
    STARTUPINFOW si={sizeof(si),0,0,0,0,0,0,0,0,0,0,STARTF_USESHOWWINDOW,0,0,nullptr,0,0,0}; si.wShowWindow=SW_HIDE; PROCESS_INFORMATION pi={0};
    std::vector<wchar_t> cb(cmd.begin(),cmd.end()); cb.push_back(0);
    if(!CreateProcessW(nullptr,cb.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)) return;
    WaitForSingleObject(pi.hProcess,5000); DWORD ec=0; GetExitCodeProcess(pi.hProcess,&ec); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    if(elev&&ec!=0){ SHELLEXECUTEINFOW se={sizeof(se),0,nullptr,L"runas",sd,cmd.c_str()+wcslen(sd)+1,nullptr,SW_HIDE}; se.fMask=SEE_MASK_NOCLOSEPROCESS; if(ShellExecuteExW(&se)&&se.hProcess){ WaitForSingleObject(se.hProcess,5000); CloseHandle(se.hProcess); } }
}
void CleanupOldAutoStart(){
    RunSchtasks((std::wstring(L"/Delete /TN \"")+TASK_NAME+L"\" /F").c_str(),false);
    HKEY hk; if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_SET_VALUE,&hk)==ERROR_SUCCESS){ RegDeleteValueW(hk,TASK_NAME); RegCloseKey(hk); }
}
void SetAutoStart(bool on){
    RunSchtasks((std::wstring(L"/Delete /TN \"")+TASK_NAME+L"\" /F").c_str(),false);
    HKEY hk; if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_SET_VALUE,&hk)==ERROR_SUCCESS){ RegDeleteValueW(hk,TASK_NAME); RegCloseKey(hk); }
    if(!on) return;
    wchar_t ep[MAX_PATH]; GetModuleFileNameW(nullptr,ep,MAX_PATH);
    if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_SET_VALUE,&hk)==ERROR_SUCCESS){ RegSetValueExW(hk,TASK_NAME,0,REG_SZ,(const BYTE*)ep,(DWORD)((wcslen(ep)+1)*sizeof(wchar_t))); RegCloseKey(hk); }
    if(g_config.runAsAdmin){ std::wstring a=L"/Create /TN \""+std::wstring(TASK_NAME)+L"\" /TR \"\\\""+std::wstring(ep)+L"\\\"\" /SC ONLOGON /RL HIGHEST /F"; RunSchtasks(a.c_str(),true); }
}
bool IsAutoStartEnabled(){
    wchar_t sd[MAX_PATH]; GetSystemDirectoryW(sd,MAX_PATH); std::wstring cmd=std::wstring(sd)+L"\\schtasks.exe /Query /TN \""+std::wstring(TASK_NAME)+L"\" /FO CSV /NH";
    STARTUPINFOW si={sizeof(si),0,0,0,0,0,0,0,0,0,0,STARTF_USESHOWWINDOW,0,0,nullptr,0,0,0}; si.wShowWindow=SW_HIDE; PROCESS_INFORMATION pi={0};
    std::vector<wchar_t> cb(cmd.begin(),cmd.end()); cb.push_back(0);
    if(CreateProcessW(nullptr,cb.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)){ WaitForSingleObject(pi.hProcess,3000); DWORD ec=0; GetExitCodeProcess(pi.hProcess,&ec); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); if(ec==0) return true; }
    HKEY hk; if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_READ,&hk)==ERROR_SUCCESS){ wchar_t v[MAX_PATH]={0}; DWORD sz=sizeof(v),ty=0; LONG r=RegQueryValueExW(hk,TASK_NAME,nullptr,&ty,(BYTE*)v,&sz); RegCloseKey(hk); return r==ERROR_SUCCESS; }
    return false;
}
bool IsRunningAsAdmin(){ BOOL a=FALSE; PSID sg=nullptr; SID_IDENTIFIER_AUTHORITY nt=SECURITY_NT_AUTHORITY; if(AllocateAndInitializeSid(&nt,2,SECURITY_BUILTIN_DOMAIN_RID,DOMAIN_ALIAS_RID_ADMINS,0,0,0,0,0,0,&sg)){ CheckTokenMembership(nullptr,sg,&a); FreeSid(sg); } return a!=FALSE; }

// ---- 热键管理 ------------------------------------------------------------
void RegisterAllHotkeys(){
    for(size_t i=0;i<g_config.groups.size();i++){ RegisterHotKey(nullptr,HOTKEY_BASE_MIN+(int)i,g_config.groups[i].minMod,g_config.groups[i].minVk); RegisterHotKey(nullptr,HOTKEY_BASE_KILL+(int)i,g_config.groups[i].killMod,g_config.groups[i].killVk); }
    RegisterHotKey(nullptr,ID_HOTKEY_SHOWUI,g_config.uiMod,g_config.uiVk);
    RegisterHotKey(nullptr,ID_HOTKEY_ACTOGGLE,g_config.acHotkeyMod,g_config.acHotkeyVk);
}
void UnregisterAllHotkeys(){
    for(int i=0;i<MAX_GROUPS;i++){ UnregisterHotKey(nullptr,HOTKEY_BASE_MIN+i); UnregisterHotKey(nullptr,HOTKEY_BASE_KILL+i); }
    UnregisterHotKey(nullptr,ID_HOTKEY_SHOWUI);
    UnregisterHotKey(nullptr,ID_HOTKEY_ACTOGGLE);
}

// ---- 配置界面 ------------------------------------------------------------
void FillKeyCombo(HWND hc,UINT vk){ for(wchar_t c='A';c<='Z';c++) ComboBox_AddString(hc,std::wstring(1,c).c_str()); for(int i=1;i<=12;i++) ComboBox_AddString(hc,(L"F"+std::to_wstring(i)).c_str()); int sel=(vk>='A'&&vk<='Z')?(vk-'A'):(vk>=VK_F1&&vk<=VK_F12)?(26+vk-VK_F1):0; ComboBox_SetCurSel(hc,sel); }
UINT ReadKeyCombo(HWND hc){ int s=ComboBox_GetCurSel(hc); return (s<0)?'A':(s<26)?(UINT)('A'+s):(UINT)(VK_F1+s-26); }
void SetModCbs(HWND hw,UINT m,int b){ CheckDlgButton(hw,b,(m&MOD_CONTROL)?BST_CHECKED:BST_UNCHECKED); CheckDlgButton(hw,b+1,(m&MOD_ALT)?BST_CHECKED:BST_UNCHECKED); CheckDlgButton(hw,b+2,(m&MOD_SHIFT)?BST_CHECKED:BST_UNCHECKED); CheckDlgButton(hw,b+3,(m&MOD_WIN)?BST_CHECKED:BST_UNCHECKED); }
UINT ReadModCbs(HWND hw,int b){ UINT m=0; if(IsDlgButtonChecked(hw,b))m|=MOD_CONTROL; if(IsDlgButtonChecked(hw,b+1))m|=MOD_ALT; if(IsDlgButtonChecked(hw,b+2))m|=MOD_SHIFT; if(IsDlgButtonChecked(hw,b+3))m|=MOD_WIN; return m; }

void RefreshGroupUI(HWND hw){
    HWND sel=GetDlgItem(hw,IDC_GROUP_SEL); int idx=ComboBox_GetCurSel(sel);
    if(idx<0||idx>=(int)g_config.groups.size()) return;
    auto& g=g_config.groups[idx];
    SetDlgItemTextW(hw,IDC_GROUP_NAME,g.name.c_str());
    SetModCbs(hw,g.minMod,IDC_HK_MIN_MOD_CTRL); FillKeyCombo(GetDlgItem(hw,IDC_HK_MIN_KEY),g.minVk);
    SetModCbs(hw,g.killMod,IDC_HK_KILL_MOD_CTRL); FillKeyCombo(GetDlgItem(hw,IDC_HK_KILL_KEY),g.killVk);
    HWND pl=GetDlgItem(hw,IDC_PROC_LIST); ListBox_ResetContent(pl); for(auto&p:g.processes) ListBox_AddString(pl,p.c_str());
}
void SaveGroupFromUI(HWND hw){
    HWND sel=GetDlgItem(hw,IDC_GROUP_SEL); int idx=ComboBox_GetCurSel(sel);
    if(idx<0||idx>=(int)g_config.groups.size()) return;
    auto& g=g_config.groups[idx];
    wchar_t buf[128]; GetDlgItemTextW(hw,IDC_GROUP_NAME,buf,128); g.name=buf;
    g.minMod=ReadModCbs(hw,IDC_HK_MIN_MOD_CTRL); g.minVk=ReadKeyCombo(GetDlgItem(hw,IDC_HK_MIN_KEY));
    g.killMod=ReadModCbs(hw,IDC_HK_KILL_MOD_CTRL); g.killVk=ReadKeyCombo(GetDlgItem(hw,IDC_HK_KILL_KEY));
    g.processes.clear(); HWND pl=GetDlgItem(hw,IDC_PROC_LIST); int cnt=ListBox_GetCount(pl); for(int i=0;i<cnt;i++){ wchar_t b[256]; ListBox_GetText(pl,i,b); if(b[0])g.processes.push_back(b); }
}
void ReloadGroupCombo(HWND hw){
    HWND sel=GetDlgItem(hw,IDC_GROUP_SEL); int cur=ComboBox_GetCurSel(sel); ComboBox_ResetContent(sel);
    for(auto& g:g_config.groups) ComboBox_AddString(sel,g.name.c_str());
    if(cur<0||cur>=(int)g_config.groups.size()) cur=0;
    if(!g_config.groups.empty()){ ComboBox_SetCurSel(sel,cur); RefreshGroupUI(hw); }
}
BOOL CALLBACK DestroyChildProc(HWND c,LPARAM){ DestroyWindow(c); return TRUE; }

LRESULT CALLBACK ConfigWndProc(HWND hw,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:{
        HFONT hf=(HFONT)GetStockObject(DEFAULT_GUI_FONT); HWND bt,grp;

        grp=CreateWindowExW(0,L"BUTTON",L"热键设置（修改后点保存生效）",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,10,5,595,175,hw,nullptr,g_hInst,nullptr);
        SendMessage(grp,WM_SETFONT,(WPARAM)hf,TRUE);
        CreateWindowExW(0,L"STATIC",L"当前组:",WS_CHILD|WS_VISIBLE,22,24,55,22,hw,nullptr,g_hInst,nullptr);
        HWND gs=CreateWindowExW(0,L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,78,22,140,200,hw,(HMENU)IDC_GROUP_SEL,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"+组",WS_CHILD|WS_VISIBLE,225,20,50,24,hw,(HMENU)IDC_GROUP_ADD,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"删除组",WS_CHILD|WS_VISIBLE,280,20,60,24,hw,(HMENU)IDC_GROUP_DEL,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"名称:",WS_CHILD|WS_VISIBLE,348,24,40,22,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE,390,22,120,22,hw,(HMENU)IDC_GROUP_NAME,g_hInst,nullptr);
        const wchar_t* hkRowLabels[4]={L"最小化:",L"杀死:",L"显示界面:",L"连击开关:"};
        int hkModBases[4]={IDC_HK_MIN_MOD_CTRL,IDC_HK_KILL_MOD_CTRL,IDC_HK_UI_MOD_CTRL,IDC_HK_AC_MOD_CTRL};
        int hkKeyIds[4]={IDC_HK_MIN_KEY,IDC_HK_KILL_KEY,IDC_HK_UI_KEY,IDC_HK_AC_KEY};
        const wchar_t* modNames[]={L"Ctrl",L"Alt",L"Shift",L"Win"};
        for(int i=0;i<4;i++){
            int y=52+i*28;
            CreateWindowExW(0,L"STATIC",hkRowLabels[i],WS_CHILD|WS_VISIBLE|SS_RIGHT,22,y+2,68,20,hw,nullptr,g_hInst,nullptr);
            for(int j=0;j<4;j++){ int x=98+j*58; bt=CreateWindowExW(0,L"BUTTON",modNames[j],WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,x,y,52,20,hw,(HMENU)(hkModBases[i]+j),g_hInst,nullptr); }
            CreateWindowExW(0,L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,335,y,50,200,hw,(HMENU)hkKeyIds[i],g_hInst,nullptr);
        }
        CreateWindowExW(0,L"STATIC",L"连按",WS_CHILD|WS_VISIBLE,392,112,30,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"5",WS_CHILD|WS_VISIBLE|ES_NUMBER,425,110,38,22,hw,(HMENU)IDC_HK_UI_COUNT,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"次呼出",WS_CHILD|WS_VISIBLE,466,112,45,20,hw,nullptr,g_hInst,nullptr);

        grp=CreateWindowExW(0,L"BUTTON",L"进程列表 (精确进程名, 可省略.exe)",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,10,185,595,175,hw,nullptr,g_hInst,nullptr);
        SendMessage(grp,WM_SETFONT,(WPARAM)hf,TRUE);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE,22,208,440,22,hw,(HMENU)IDC_PROC_EDIT,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"+添加",WS_CHILD|WS_VISIBLE,470,207,65,24,hw,(HMENU)IDC_PROC_ADD,g_hInst,nullptr);
        HWND pl=CreateWindowExW(WS_EX_CLIENTEDGE,L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|LBS_NOTIFY,22,236,440,110,hw,(HMENU)IDC_PROC_LIST,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"删除选中",WS_CHILD|WS_VISIBLE,470,260,65,28,hw,(HMENU)IDC_PROC_DEL,g_hInst,nullptr);

        grp=CreateWindowExW(0,L"BUTTON",L"鼠标连击参数",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,10,365,595,95,hw,nullptr,g_hInst,nullptr);
        SendMessage(grp,WM_SETFONT,(WPARAM)hf,TRUE);
        CreateWindowExW(0,L"STATIC",L"触发:",WS_CHILD|WS_VISIBLE,22,392,35,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"5",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_NUMBER,60,390,40,22,hw,(HMENU)IDC_AC_TRIGGER_CLICKS,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"次后长按  CPS:",WS_CHILD|WS_VISIBLE,105,392,80,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"20",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_NUMBER,190,390,35,22,hw,(HMENU)IDC_AC_CPS_MIN,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"-",WS_CHILD|WS_VISIBLE,228,392,10,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"30",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_NUMBER,240,390,35,22,hw,(HMENU)IDC_AC_CPS_MAX,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"触发窗口:",WS_CHILD|WS_VISIBLE,280,392,55,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"1000",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_NUMBER,338,390,55,22,hw,(HMENU)IDC_AC_TRIGGER_WINDOW,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"ms",WS_CHILD|WS_VISIBLE,396,392,25,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(0,L"BUTTON",L"启用Arduino硬件鼠标",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,22,416,150,22,hw,(HMENU)IDC_AC_USEARDUINO,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"COM口:",WS_CHILD|WS_VISIBLE,180,418,50,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"COM11",WS_CHILD|WS_VISIBLE,230,416,80,22,hw,(HMENU)IDC_AC_COMPORT,g_hInst,nullptr);
        CreateWindowExW(0,L"BUTTON",L"提示音",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,320,416,70,22,hw,(HMENU)IDC_AC_BEEP,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"(游戏战斗场景连点用)",WS_CHILD|WS_VISIBLE,395,418,160,20,hw,nullptr,g_hInst,nullptr);

        grp=CreateWindowExW(0,L"BUTTON",L"高级设置",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,10,465,595,65,hw,nullptr,g_hInst,nullptr);
        SendMessage(grp,WM_SETFONT,(WPARAM)hf,TRUE);
        CreateWindowExW(0,L"STATIC",L"时间窗口(秒):",WS_CHILD|WS_VISIBLE,22,492,80,22,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"3",WS_CHILD|WS_VISIBLE|ES_NUMBER,105,490,40,22,hw,(HMENU)IDC_TIMEWINDOW,g_hInst,nullptr);
        CreateWindowExW(0,L"BUTTON",L"开机自启动",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,155,492,100,22,hw,(HMENU)IDC_AUTOSTART,g_hInst,nullptr);
        CreateWindowExW(0,L"BUTTON",L"管理员运行",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,258,492,100,22,hw,(HMENU)IDC_RUNASADMIN,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"进程名:",WS_CHILD|WS_VISIBLE,362,494,50,22,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"BossKeyLite.exe",WS_CHILD|WS_VISIBLE,412,490,110,22,hw,(HMENU)IDC_SELF_RENAME,g_hInst,nullptr);

        grp=CreateWindowExW(0,L"BUTTON",L"防止睡眠（保持系统/显示器唤醒，对抗因无操作进入睡眠或锁屏）",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,10,535,595,180,hw,nullptr,g_hInst,nullptr);
        SendMessage(grp,WM_SETFONT,(WPARAM)hf,TRUE);
        CreateWindowExW(0,L"BUTTON",L"启用防止睡眠（开机自启）",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,22,556,210,22,hw,(HMENU)IDC_KS_ENABLE,g_hInst,nullptr);
        CreateWindowExW(0,L"BUTTON",L"启用控制端口",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,330,556,120,22,hw,(HMENU)IDC_KS_PORTEN,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"端口:",WS_CHILD|WS_VISIBLE,455,558,40,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"18888",WS_CHILD|WS_VISIBLE|ES_NUMBER,490,556,90,22,hw,(HMENU)IDC_KS_PORT,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"持续时间(秒, -1=长期):",WS_CHILD|WS_VISIBLE,22,586,150,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"-1",WS_CHILD|WS_VISIBLE|ES_NUMBER,175,584,55,22,hw,(HMENU)IDC_KS_SECONDS,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"刷新周期(秒):",WS_CHILD|WS_VISIBLE,240,586,100,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"60",WS_CHILD|WS_VISIBLE|ES_NUMBER,345,584,50,22,hw,(HMENU)IDC_KS_INTERVAL,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"移动像素(±px):",WS_CHILD|WS_VISIBLE,22,616,110,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"1",WS_CHILD|WS_VISIBLE|ES_NUMBER,137,614,45,22,hw,(HMENU)IDC_KS_MOVEPX,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"提示: 其它程序可连 127.0.0.1:端口 发送 ON [秒] [周期] [px] / OFF / STATUS",WS_CHILD|WS_VISIBLE,22,648,560,20,hw,nullptr,g_hInst,nullptr);

        // 输入避让组
        grp=CreateWindowExW(0,L"BUTTON",L"输入避让（连点优先级置于下列按键之下；这些键激活时临时屏蔽连点，避免冲掉 E/闪避）",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,10,718,595,178,hw,nullptr,g_hInst,nullptr);
        SendMessage(grp,WM_SETFONT,(WPARAM)hf,TRUE);
        CreateWindowExW(0,L"BUTTON",L"启用输入避让",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,22,736,210,22,hw,(HMENU)IDC_AV_ENABLE,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"松键后继续屏蔽(ms):",WS_CHILD|WS_VISIBLE,250,738,130,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"250",WS_CHILD|WS_VISIBLE|ES_NUMBER,385,736,55,22,hw,(HMENU)IDC_AV_HOLDMS,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"（可多选：键盘任意键 + 鼠标右键）",WS_CHILD|WS_VISIBLE,450,738,150,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|LBS_NOTIFY,22,766,440,80,hw,(HMENU)IDC_AV_LIST,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"添加避让键",WS_CHILD|WS_VISIBLE,475,768,110,26,hw,(HMENU)IDC_AV_ADD,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"删除选中",WS_CHILD|WS_VISIBLE,475,800,110,28,hw,(HMENU)IDC_AV_DEL,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"提示：点“添加”后按任意键或右键即录入；选中列表项点“删除选中”移除。",WS_CHILD|WS_VISIBLE,22,852,560,18,hw,nullptr,g_hInst,nullptr);

        bt=CreateWindowExW(0,L"BUTTON",L"保存配置",WS_CHILD|WS_VISIBLE,100,910,90,30,hw,(HMENU)IDC_BTN_SAVE,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"重置",WS_CHILD|WS_VISIBLE,200,910,60,30,hw,(HMENU)IDC_BTN_RESET,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"关闭",WS_CHILD|WS_VISIBLE,270,910,60,30,hw,(HMENU)IDC_BTN_CLOSE,g_hInst,nullptr);

        grp=CreateWindowExW(0,L"BUTTON",L"调试日志（实时显示端口收发 / 连点 / 移动鼠标 / 结束进程 / 输入避让等操作）",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,10,952,595,170,hw,nullptr,g_hInst,nullptr);
        SendMessage(grp,WM_SETFONT,(WPARAM)hf,TRUE);
        g_hLog=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,22,972,571,140,hw,(HMENU)IDC_DBG_LOG,g_hInst,nullptr);
        SendMessage(g_hLog,EM_LIMITTEXT,(WPARAM)64000,0);

        for(HWND c=GetWindow(hw,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)) SendMessage(c,WM_SETFONT,(WPARAM)hf,TRUE);
        ReloadGroupCombo(hw);
        SetModCbs(hw,g_config.uiMod,IDC_HK_UI_MOD_CTRL); FillKeyCombo(GetDlgItem(hw,IDC_HK_UI_KEY),g_config.uiVk);
        SetModCbs(hw,g_config.acHotkeyMod,IDC_HK_AC_MOD_CTRL); FillKeyCombo(GetDlgItem(hw,IDC_HK_AC_KEY),g_config.acHotkeyVk);
        SetDlgItemTextW(hw,IDC_HK_UI_COUNT,std::to_wstring(g_config.uiThreshold).c_str());
        SetDlgItemTextW(hw,IDC_TIMEWINDOW,std::to_wstring(g_config.uiTimeWindow/1000).c_str());
        CheckDlgButton(hw,IDC_AUTOSTART,g_config.autoStart?BST_CHECKED:BST_UNCHECKED);
        CheckDlgButton(hw,IDC_RUNASADMIN,g_config.runAsAdmin?BST_CHECKED:BST_UNCHECKED);
        SetDlgItemTextW(hw,IDC_SELF_RENAME,g_config.selfRename.c_str());
        SetDlgItemTextW(hw,IDC_AC_TRIGGER_CLICKS,std::to_wstring(g_config.acTriggerClicks).c_str());
        SetDlgItemTextW(hw,IDC_AC_CPS_MIN,std::to_wstring(g_config.acCPSMin).c_str());
        SetDlgItemTextW(hw,IDC_AC_CPS_MAX,std::to_wstring(g_config.acCPSMax).c_str());
        SetDlgItemTextW(hw,IDC_AC_TRIGGER_WINDOW,std::to_wstring(g_config.acTriggerWindow).c_str());
        CheckDlgButton(hw,IDC_AC_USEARDUINO,g_config.acUseArduino?BST_CHECKED:BST_UNCHECKED);
        SetDlgItemTextW(hw,IDC_AC_COMPORT,g_config.acComPort.c_str());
        CheckDlgButton(hw,IDC_AC_BEEP,g_config.acBeep?BST_CHECKED:BST_UNCHECKED);
        CheckDlgButton(hw,IDC_KS_ENABLE,g_config.ksEnabled?BST_CHECKED:BST_UNCHECKED);
        CheckDlgButton(hw,IDC_KS_PORTEN,g_config.ksPortEnabled?BST_CHECKED:BST_UNCHECKED);
        SetDlgItemTextW(hw,IDC_KS_SECONDS,std::to_wstring(g_config.ksSeconds).c_str());
        SetDlgItemTextW(hw,IDC_KS_INTERVAL,std::to_wstring(g_config.ksInterval).c_str());
        SetDlgItemTextW(hw,IDC_KS_PORT,std::to_wstring(g_config.ksPort).c_str());
        SetDlgItemTextW(hw,IDC_KS_MOVEPX,std::to_wstring(g_config.ksMovePx).c_str());
        CheckDlgButton(hw,IDC_AV_ENABLE,g_config.avEnabled?BST_CHECKED:BST_UNCHECKED);
        SetDlgItemTextW(hw,IDC_AV_HOLDMS,std::to_wstring(g_config.avHoldMs).c_str());
        AvRebuild(); AvRefreshList(hw);
        { HWND avAdd=GetDlgItem(hw,IDC_AV_ADD); if(avAdd) SetWindowTextW(avAdd, g_avCapturing?L"按键中…点此取消":L"添加避让键"); }
        if(g_hLog){ SetWindowTextW(g_hLog,g_logBuf.c_str()); int len=GetWindowTextLengthW(g_hLog); SendMessageW(g_hLog,EM_SETSEL,(WPARAM)len,(LPARAM)len); SendMessageW(g_hLog,EM_SCROLLCARET,0,0); }
        return 0;
    }
    case WM_COMMAND:{
        WORD id=LOWORD(wp);
        if(id==IDC_GROUP_SEL && HIWORD(wp)==CBN_SELCHANGE){ RefreshGroupUI(hw); }
        else if(id==IDC_GROUP_ADD){
            if(g_config.groups.size()>=MAX_GROUPS){ MessageBoxW(hw,L"已达到最大组数。",L"提示",MB_OK); break; }
            SaveGroupFromUI(hw);
            ActionGroup ng; ng.name=L"新组"; ng.minMod=MOD_CONTROL|MOD_ALT; ng.minVk='M'; ng.killMod=MOD_CONTROL|MOD_ALT; ng.killVk='K';
            g_config.groups.push_back(ng); ReloadGroupCombo(hw); ComboBox_SetCurSel(GetDlgItem(hw,IDC_GROUP_SEL),(int)g_config.groups.size()-1); RefreshGroupUI(hw);
        }
        else if(id==IDC_GROUP_DEL){
            if(g_config.groups.size()<=1){ MessageBoxW(hw,L"至少保留一个组。",L"提示",MB_OK); break; }
            int idx=ComboBox_GetCurSel(GetDlgItem(hw,IDC_GROUP_SEL)); if(idx>=0) g_config.groups.erase(g_config.groups.begin()+idx);
            ReloadGroupCombo(hw);
        }
        else if(id==IDC_PROC_ADD){ wchar_t b[256]; GetDlgItemTextW(hw,IDC_PROC_EDIT,b,256); if(b[0]){ ListBox_AddString(GetDlgItem(hw,IDC_PROC_LIST),b); SetDlgItemTextW(hw,IDC_PROC_EDIT,L""); } }
        else if(id==IDC_PROC_DEL){ HWND pl=GetDlgItem(hw,IDC_PROC_LIST); int s=ListBox_GetCurSel(pl); if(s>=0) ListBox_DeleteString(pl,s); }
        else if(id==IDC_AV_ADD){
            g_avCapturing=!g_avCapturing; // 再次点击=取消录制
            if(g_avCapturing) LogDebug(L"[Avoid] 进入录制：请按任意键或右键（Esc 取消）");
            HWND add=GetDlgItem(hw,IDC_AV_ADD); if(add) SetWindowTextW(add, g_avCapturing?L"按键中…点此取消":L"添加避让键");
        }
        else if(id==IDC_AV_DEL){
            HWND lb=GetDlgItem(hw,IDC_AV_LIST); int s=ListBox_GetCurSel(lb);
            if(s>=0 && s<(int)g_config.avKeys.size()){ g_config.avKeys.erase(g_config.avKeys.begin()+s); AvRebuild(); AvRefreshList(hw); }
        }
        else if(id==IDC_AV_ENABLE){   // 勾选即时生效，不必等保存
            g_config.avEnabled=IsDlgButtonChecked(hw,IDC_AV_ENABLE)==BST_CHECKED;
            AvRebuild();
            LogDebug(std::wstring(L"[Avoid] 避让已")+(g_config.avEnabled?L"启用":L"禁用")+L"（即时生效，点保存可持久化到配置）");
        }
        else if(id==IDC_BTN_SAVE){
            int  oldKsSeconds=g_config.ksSeconds, oldKsInterval=g_config.ksInterval;
            int  oldKsMovePx=g_config.ksMovePx,   oldKsPort=g_config.ksPort;
            bool oldKsEnabled=g_config.ksEnabled, oldKsPortEnabled=g_config.ksPortEnabled;
            SaveGroupFromUI(hw);
            g_config.uiMod=ReadModCbs(hw,IDC_HK_UI_MOD_CTRL); g_config.uiVk=ReadKeyCombo(GetDlgItem(hw,IDC_HK_UI_KEY));
            g_config.acHotkeyMod=ReadModCbs(hw,IDC_HK_AC_MOD_CTRL); g_config.acHotkeyVk=ReadKeyCombo(GetDlgItem(hw,IDC_HK_AC_KEY));
            wchar_t b[32];
            GetDlgItemTextW(hw,IDC_HK_UI_COUNT,b,32); g_config.uiThreshold=_wtoi(b); if(g_config.uiThreshold<1)g_config.uiThreshold=1;
            GetDlgItemTextW(hw,IDC_TIMEWINDOW,b,32); g_config.uiTimeWindow=(DWORD)_wtoi(b)*1000; if(g_config.uiTimeWindow<500)g_config.uiTimeWindow=500;
            g_config.autoStart=IsDlgButtonChecked(hw,IDC_AUTOSTART)==BST_CHECKED;
            g_config.runAsAdmin=IsDlgButtonChecked(hw,IDC_RUNASADMIN)==BST_CHECKED;
            { wchar_t rb[256]; GetDlgItemTextW(hw,IDC_SELF_RENAME,rb,256); if(rb[0])g_config.selfRename=rb; }
            GetDlgItemTextW(hw,IDC_AC_TRIGGER_CLICKS,b,32); g_config.acTriggerClicks=_wtoi(b); if(g_config.acTriggerClicks<2)g_config.acTriggerClicks=2;
            GetDlgItemTextW(hw,IDC_AC_CPS_MIN,b,32); g_config.acCPSMin=_wtoi(b); if(g_config.acCPSMin<5)g_config.acCPSMin=5;
            GetDlgItemTextW(hw,IDC_AC_CPS_MAX,b,32); g_config.acCPSMax=_wtoi(b); if(g_config.acCPSMax<g_config.acCPSMin)g_config.acCPSMax=g_config.acCPSMin;
            GetDlgItemTextW(hw,IDC_AC_TRIGGER_WINDOW,b,32); g_config.acTriggerWindow=_wtoi(b); if(g_config.acTriggerWindow<200)g_config.acTriggerWindow=200;
            SetDlgItemTextW(hw,IDC_HK_UI_COUNT,std::to_wstring(g_config.uiThreshold).c_str());
            SetDlgItemTextW(hw,IDC_TIMEWINDOW,std::to_wstring(g_config.uiTimeWindow/1000).c_str());
            SetDlgItemTextW(hw,IDC_AC_TRIGGER_CLICKS,std::to_wstring(g_config.acTriggerClicks).c_str());
            SetDlgItemTextW(hw,IDC_AC_CPS_MIN,std::to_wstring(g_config.acCPSMin).c_str());
            SetDlgItemTextW(hw,IDC_AC_CPS_MAX,std::to_wstring(g_config.acCPSMax).c_str());
            SetDlgItemTextW(hw,IDC_AC_TRIGGER_WINDOW,std::to_wstring(g_config.acTriggerWindow).c_str());
            g_config.acUseArduino=IsDlgButtonChecked(hw,IDC_AC_USEARDUINO)==BST_CHECKED;
            GetDlgItemTextW(hw,IDC_AC_COMPORT,b,32); if(b[0])g_config.acComPort=b;
            g_config.acBeep=IsDlgButtonChecked(hw,IDC_AC_BEEP)==BST_CHECKED;
            g_config.ksEnabled=IsDlgButtonChecked(hw,IDC_KS_ENABLE)==BST_CHECKED;
            g_config.ksPortEnabled=IsDlgButtonChecked(hw,IDC_KS_PORTEN)==BST_CHECKED;
            GetDlgItemTextW(hw,IDC_KS_SECONDS,b,32); g_config.ksSeconds=_wtoi(b);
            GetDlgItemTextW(hw,IDC_KS_INTERVAL,b,32); g_config.ksInterval=_wtoi(b); if(g_config.ksInterval<1)g_config.ksInterval=1;
            GetDlgItemTextW(hw,IDC_KS_PORT,b,32); g_config.ksPort=_wtoi(b); if(g_config.ksPort<1||g_config.ksPort>65535)g_config.ksPort=18888;
            GetDlgItemTextW(hw,IDC_KS_MOVEPX,b,32); g_config.ksMovePx=_wtoi(b); if(g_config.ksMovePx<1)g_config.ksMovePx=1;
            // 输入避让
            g_config.avEnabled=IsDlgButtonChecked(hw,IDC_AV_ENABLE)==BST_CHECKED;
            GetDlgItemTextW(hw,IDC_AV_HOLDMS,b,32); g_config.avHoldMs=_wtoi(b); if(g_config.avHoldMs<0)g_config.avHoldMs=0;
            AvRebuild();
            // 回写已钳制的实际生效值到输入框(必须在读取之后，否则旧值被立刻读回)
            SetDlgItemTextW(hw,IDC_KS_SECONDS,std::to_wstring(g_config.ksSeconds).c_str());
            SetDlgItemTextW(hw,IDC_KS_INTERVAL,std::to_wstring(g_config.ksInterval).c_str());
            SetDlgItemTextW(hw,IDC_KS_PORT,std::to_wstring(g_config.ksPort).c_str());
            SetDlgItemTextW(hw,IDC_KS_MOVEPX,std::to_wstring(g_config.ksMovePx).c_str());
            SaveConfig(); SetAutoStart(g_config.autoStart);
            // 立即把防睡参数应用到运行中的线程(否则改参数只是写 INI，须重启才生效)
            bool ksChanged = (oldKsEnabled!=g_config.ksEnabled) || (oldKsSeconds!=g_config.ksSeconds)
                          || (oldKsInterval!=g_config.ksInterval) || (oldKsMovePx!=g_config.ksMovePx);
            if(ksChanged){
                LogDebug(std::wstring(L"[Config] 防睡参数变更，立即重新应用：enabled=")+(g_config.ksEnabled?L"1":L"0")
                        +L" dur="+std::to_wstring(g_config.ksSeconds)+L" iv="+std::to_wstring(g_config.ksInterval)+L"s px=±"+std::to_wstring(g_config.ksMovePx));
                if(g_config.ksEnabled) SetKeepAwake(true,g_config.ksSeconds,g_config.ksInterval,g_config.ksMovePx);
                else                   StopKeepAwake();
            }
            if(oldKsPortEnabled!=g_config.ksPortEnabled || oldKsPort!=g_config.ksPort){
                StopPortServer();
                if(g_config.ksPortEnabled){ g_port.port=g_config.ksPort; StartPortServer(); }
            }
            UnregisterAllHotkeys(); RegisterAllHotkeys();
            MessageBoxW(hw,L"配置已保存并生效！",L"提示",MB_OK|MB_ICONINFORMATION);
        }
        else if(id==IDC_BTN_RESET){ LoadConfig(); EnumChildWindows(hw,DestroyChildProc,0); SendMessageW(hw,WM_CREATE,0,0); }
        else if(id==IDC_BTN_CLOSE) DestroyWindow(hw);
        break;
    }
    case WM_CLOSE: DestroyWindow(hw); return 0;
    case WM_DESTROY: g_hWnd=nullptr; g_hLog=nullptr; return 0;
    }
    return DefWindowProcW(hw,msg,wp,lp);
}

void ShowConfigUI(){
    if(g_hWnd&&IsWindow(g_hWnd)){ ShowWindow(g_hWnd,SW_RESTORE); SetForegroundWindow(g_hWnd); return; }
    static bool reg=false; if(!reg){ WNDCLASSW wc={0}; wc.lpfnWndProc=ConfigWndProc; wc.hInstance=g_hInst; wc.lpszClassName=L"BKConfig"; wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1); wc.hCursor=LoadCursor(nullptr,IDC_ARROW); wc.hIcon=LoadIcon(nullptr,IDI_APPLICATION); RegisterClassW(&wc); reg=true; }
    int ww=620,wh=1160; int sx=(GetSystemMetrics(SM_CXSCREEN)-ww)/2,sy=(GetSystemMetrics(SM_CYSCREEN)-wh)/2; if(sx<0)sx=0; if(sy<0)sy=0;
    g_hWnd=CreateWindowExW(WS_EX_CONTROLPARENT,L"BKConfig",(std::wstring(APP_VER)+L" - 配置面板").c_str(),WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,sx,sy,ww,wh,nullptr,nullptr,g_hInst,nullptr);
    if(g_hWnd){ ShowWindow(g_hWnd,SW_SHOW); UpdateWindow(g_hWnd); SetForegroundWindow(g_hWnd); }
}

// ---- 主入口 ---------------------------------------------------------------
int WINAPI wWinMain(HINSTANCE hI,HINSTANCE,LPWSTR cmd,int){
    g_hInst=hI; bool renamed=(cmd&&wcsstr(cmd,L"--renamed"));
    HANDLE hM=CreateMutexW(nullptr,TRUE,SINGLE_INSTANCE); if(GetLastError()==ERROR_ALREADY_EXISTS) return 0;

    wchar_t md[MAX_PATH]; GetModuleDir(md,MAX_PATH); swprintf_s(g_cfgPath,MAX_PATH,L"%s\\config.ini",md);
    { wchar_t ddir[MAX_PATH]; wcsncpy_s(ddir,MAX_PATH,g_cfgPath,MAX_PATH); wchar_t* sl=wcsrchr(ddir,L'\\'); if(sl)*(sl+1)=0; swprintf_s(g_dbgPath,MAX_PATH,L"%sbosskey_debug.log",ddir); }
    InitializeCriticalSection(&g_logCs);
    // 调试日志文件句柄一次性打开(追加)，退出时关闭 —— 避免每行 open/close 的开销
    g_hDbgLog=CreateFileW(g_dbgPath,GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(g_hDbgLog!=INVALID_HANDLE_VALUE) SetFilePointer(g_hDbgLog,0,nullptr,FILE_END);

    DWORD attr=GetFileAttributesW(g_cfgPath);
    if(attr==INVALID_FILE_ATTRIBUTES){ CleanupOldAutoStart(); if(!RunInstaller(g_cfgPath,MAX_PATH)){ if(g_hDbgLog!=INVALID_HANDLE_VALUE)CloseHandle(g_hDbgLog); ReleaseMutex(hM); CloseHandle(hM); return 0; } }
    LoadConfig();

    if(!renamed){
        wchar_t sp[MAX_PATH],*sn; GetModuleFileNameW(nullptr,sp,MAX_PATH); sn=wcsrchr(sp,L'\\'); sn=sn?sn+1:sp;
        if(_wcsicmp(sn,g_config.selfRename.c_str())!=0){ wchar_t np[MAX_PATH]; swprintf_s(np,MAX_PATH,L"%s\\%s",md,g_config.selfRename.c_str()); CopyFileW(sp,np,FALSE); SHELLEXECUTEINFOW si={sizeof(si)}; si.lpFile=np; si.lpParameters=L"--renamed"; si.nShow=SW_HIDE; ShellExecuteExW(&si); if(g_hDbgLog!=INVALID_HANDLE_VALUE)CloseHandle(g_hDbgLog); ReleaseMutex(hM); CloseHandle(hM); return 0; }
    }
    if(g_config.runAsAdmin&&!IsRunningAsAdmin()){ wchar_t sp[MAX_PATH]; GetModuleFileNameW(nullptr,sp,MAX_PATH); SHELLEXECUTEINFOW si={sizeof(si),0,nullptr,L"runas",sp,nullptr,nullptr,SW_HIDE}; ShellExecuteExW(&si); if(g_hDbgLog!=INVALID_HANDLE_VALUE)CloseHandle(g_hDbgLog); ReleaseMutex(hM); CloseHandle(hM); return 0; }
    if(g_config.autoStart) SetAutoStart(true);
    RegisterAllHotkeys();
    AvRebuild();
    g_ac.enabled=g_config.acEnabled;
    g_ac.hook=SetWindowsHookExW(WH_MOUSE_LL,MouseLLHook,nullptr,0);            // 常驻：auto-click 触发 + 输入避让(右键)检测共用
    g_avKbHook=SetWindowsHookExW(WH_KEYBOARD_LL,KeyboardLLHook,nullptr,0);       // 输入避让：键盘任意键捕获/检测

    if(g_config.ksEnabled) SetKeepAwake(true,g_config.ksSeconds,g_config.ksInterval,g_config.ksMovePx);
    if(g_config.ksPortEnabled){ g_port.port=g_config.ksPort; StartPortServer(); }

    // 注册 Raw Input 鼠标监听(独立窗口过程处理 WM_INPUT，弹窗阻塞主泵时仍生效)
    {
        WNDCLASSEXW wcx={sizeof(wcx)};
        wcx.lpfnWndProc=RawInputWndProc; wcx.hInstance=g_hInst; wcx.lpszClassName=L"BKRawInputWnd";
        if(!GetClassInfoExW(g_hInst,L"BKRawInputWnd",&wcx)) RegisterClassExW(&wcx);
        HWND hMsgWnd=CreateWindowExW(0,L"BKRawInputWnd",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,g_hInst,nullptr);
        RAWINPUTDEVICE rid={0};
        rid.usUsagePage=0x01; rid.usUsage=0x02;
        rid.dwFlags=RIDEV_INPUTSINK; rid.hwndTarget=hMsgWnd;
        RegisterRawInputDevices(&rid,1,sizeof(rid));
    }

    MSG m;
    while(GetMessage(&m,nullptr,0,0)>0){
        g_asyncLeftDown=(GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0;
        if(m.message==WM_HOTKEY){
            UINT id=(UINT)m.wParam;
            if(id==ID_HOTKEY_SHOWUI){
                DWORD now=GetTickCount();
                if(g_uiLast&&(now-g_uiLast)>g_config.uiTimeWindow) g_uiCount=0;
                g_uiCount++; g_uiLast=now;
                if(g_uiCount>=g_config.uiThreshold){ g_uiCount=0; ShowConfigUI(); }
            } else if(id>=HOTKEY_BASE_MIN&&id<HOTKEY_BASE_MIN+MAX_GROUPS){
                ActOnGroupByIndex(id-HOTKEY_BASE_MIN,false);
            } else if(id>=HOTKEY_BASE_KILL&&id<HOTKEY_BASE_KILL+MAX_GROUPS){
                ActOnGroupByIndex(id-HOTKEY_BASE_KILL,true);
            } else if(id==ID_HOTKEY_ACTOGGLE){
                ToggleAutoClick();
            }
        } else if(m.message==WM_INPUT){
            DispatchMessage(&m); continue;
        }
        TranslateMessage(&m); DispatchMessage(&m);
    }

    StopKeepAwake(); StopPortServer();
    UnregisterAllHotkeys();
    if(g_ac.hook){ UnhookWindowsHookEx(g_ac.hook); g_ac.hook=nullptr; }
    if(g_avKbHook){ UnhookWindowsHookEx(g_avKbHook); g_avKbHook=nullptr; }
    g_ac.stop=true; g_ac.active=false; if(g_ac.thread){ WaitForSingleObject(g_ac.thread,500); CloseHandle(g_ac.thread); }
    if(g_hDbgLog!=INVALID_HANDLE_VALUE){ CloseHandle(g_hDbgLog); g_hDbgLog=INVALID_HANDLE_VALUE; }
    ReleaseMutex(hM); CloseHandle(hM);
    return 0;
}
