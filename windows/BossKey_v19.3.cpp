// BossKey v19.3.cpp — 分组版 + 鼠标连击辅助 + 精确进程名匹配 + 硬件鼠标 + 防止睡眠 + 调试日志
// 编译: g++ -O2 -municode -mwindows -static BossKey.cpp -o BossKey.exe -luser32 -lshell32 -ladvapi32 -lpsapi -lole32 -luuid -lwinmm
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
#include <psapi.h>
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
#pragma comment(lib,"psapi.lib")
#pragma comment(lib,"winmm.lib")

// ---- 常量 ----------------------------------------------------------------
#define SINGLE_INSTANCE_MUTEX L"BossKey_SingleInstance_v18"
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

// ---- 数据类型 ------------------------------------------------------------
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
    std::wstring selfRename=L"BossKey.exe";
    // 自动点击
    bool  acEnabled=false;
    UINT  acHotkeyMod=MOD_CONTROL|MOD_ALT, acHotkeyVk='A';
    int   acTriggerClicks=5;
    DWORD acTriggerWindow=1000;
    int   acCPSMin=20, acCPSMax=30;
    // Arduino 硬件鼠标（用于 Raw Input 游戏）
    bool acUseArduino=false;
    std::wstring acComPort=L"COM9";
    bool acBeep=true;
    // 防止睡眠（保持系统/显示器唤醒，对抗因长期无操作进入睡眠或锁屏）
    bool  ksEnabled=false;      // 启动时是否启用防止睡眠
    int   ksSeconds=-1;         // 持续时间(秒)，-1=长期
    int   ksInterval=60;        // 刷新周期(秒)：周期性重声明执行状态+轻量输入，防止锁屏
    int   ksMovePx=1;           // 每次轻量输入移动的像素(±px)，防止锁屏；可调
    bool  ksPortEnabled=true;   // 是否启用本地控制端口（仅监听 127.0.0.1）
    int   ksPort=18888;         // 控制端口，供其它程序 ON/OFF/STATUS
} g_config;

// 自动点击运行时状态
struct AutoClickState {
    bool enabled=false, active=false, leftDown=false;
    int clickCount=0; DWORD lastClickTime=0;
    HANDLE thread=nullptr; volatile bool stop=false;
    HHOOK hook=nullptr;
    volatile bool arming=false; HANDLE armThread=nullptr;   // 长按确认：第6下按住≥阈值才触发（v18.999 起仅长按触发）
} g_ac;
DWORD WINAPI AutoClickThread(LPVOID);
DWORD WINAPI ArmThread(LPVOID);
bool IsRunningAsAdmin();

// 防止睡眠运行时状态
struct KeepAwakeState {
    volatile bool active=false;
    int durationSec=-1;     // -1=长期
    int intervalSec=60;
    int movePx=1;            // 每次轻量输入移动像素(±)，可调
    DWORD startTick=0;
    HANDLE thread=nullptr;
    volatile bool stop=false;
} g_ks;
// 本地控制端口运行时状态（仅监听 127.0.0.1，供其它程序控制防止睡眠）
struct PortState {
    volatile bool enabled=false;
    int port=18888;
    SOCKET listenSock=INVALID_SOCKET;
    HANDLE thread=nullptr;
    volatile bool stop=false;
} g_port;
// 声明
void SetKeepAwake(bool on,int seconds,int interval,int movePx=-1);
void StopKeepAwake();
void StartPortServer();
void StopPortServer();
DWORD WINAPI KeepAwakeThread(LPVOID);
DWORD WINAPI PortServerThread(LPVOID);
void HandleClient(SOCKET cs);

// Raw Input 物理鼠标追踪：区分物理鼠标和 Arduino 虚拟鼠标
// 关键：GetAsyncKeyState 是全局状态，Arduino 的 Mouse.click 产生的 up 事件
// 会清除全局左键状态，导致误判"用户松开"。必须按设备句柄区分。
static HANDLE g_physMouse=nullptr;          // 物理鼠标设备句柄（动态刷新，应对开机重枚举）
static std::wstring g_physMouseName=L"";      // 物理鼠标的稳定设备名（规避 hDevice 开机重枚举变化，Arduino 名不同自然被忽略）

// 用 PlaySound 播放内存中的正弦 WAV（比 Beep 可靠：走正常声卡路径，不被 PC 扬声器模拟静音影响）
static void PlayTone(int freq, int durMs){
    if(freq<=0||durMs<=0) return;
    const int sr=44100;
    int n=(int)(sr*(durMs/1000.0)); if(n<1) n=1;
    std::vector<unsigned char> wav;
    int dataBytes=n*2;
    DWORD dw; WORD w;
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
static volatile bool g_physLeftDown=false;  // 物理鼠标左键状态（Raw Input 追踪）
// 注：自 v18.999 起连点仅支持"长按触发"（第6下按住≥250ms），触发后恒为 HOLD 模式（松开即停），
//     不再有 QUICK 模式，因此移除 g_acQuickMode / g_acQuickArmed。
static DWORD g_lastPhysRawTime=0;           // 上次收到物理鼠标 Raw Input 的时间（判断 Raw Input 是否就绪）
static volatile bool g_asyncLeftDown=false; // 主线程采样的左键异步状态（兜底用，绕开连点线程不 pump 消息的问题）
static DWORD g_asyncUpSince=0;              // 兜底去抖：左键持续松开起始时间

// 判断 Raw Input 设备是否是 Arduino/Pico（VID_2E8A = Raspberry Pi）
bool IsArduinoDevice(HANDLE dev){
    UINT sz=0;
    GetRawInputDeviceInfoW(dev,RIDI_DEVICENAME,nullptr,&sz);
    if(sz<=1) return false;
    std::vector<wchar_t> name(sz);
    UINT written=GetRawInputDeviceInfoW(dev,RIDI_DEVICENAME,name.data(),&sz);
    if(written==(UINT)-1 || written==0) return false;
    bool isArd = wcsstr(name.data(),L"VID_2E8A")!=nullptr;
    return isArd;
}

// 枚举找到物理鼠标（非 Arduino 的鼠标设备），作为 g_physMouse 的兜底确定
HANDLE FindPhysMouse(){
    UINT n=0;
    GetRawInputDeviceList(nullptr,&n,sizeof(RAWINPUTDEVICELIST));
    if(!n) return nullptr;
    std::vector<RAWINPUTDEVICELIST> list(n);
    if(GetRawInputDeviceList(list.data(),&n,sizeof(RAWINPUTDEVICELIST))==(UINT)-1) return nullptr;
    // 优先返回第一个明确非 Arduino 的鼠标；若全部被 IsArduinoDevice 误判，则退回第一个鼠标，保证有兜底
    HANDLE firstMouse=nullptr;
    for(UINT i=0;i<n;i++){
        if(list[i].dwType!=RIM_TYPEMOUSE) continue;
        if(firstMouse==nullptr) firstMouse=list[i].hDevice;
        if(!IsArduinoDevice(list[i].hDevice)) return list[i].hDevice;
    }
    return firstMouse;
}

HINSTANCE g_hInst; HWND g_hWnd=nullptr; wchar_t g_cfgPath[MAX_PATH]={0};
// 调试日志：同时写文件(与 config.ini 同目录的 bosskey_debug.log) 与配置面板的实时文本框
HWND g_hLog=nullptr; std::wstring g_logBuf; CRITICAL_SECTION g_logCs; wchar_t g_dbgPath[MAX_PATH]={0};
void LogDebug(const std::wstring& msg){
    wchar_t ts[32]; swprintf_s(ts,32,L"[%lu] ",GetTickCount());
    std::wstring line=std::wstring(ts)+msg+L"\r\n";
    EnterCriticalSection(&g_logCs);
    g_logBuf+=line;
    if(g_logBuf.size()>16000) g_logBuf.erase(0,g_logBuf.size()-16000); // 环形缓冲，上限 16K
    std::wstring buf=g_logBuf;
    LeaveCriticalSection(&g_logCs);
    if(g_dbgPath[0]){
        HANDLE hf=CreateFileW(g_dbgPath,GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(hf!=INVALID_HANDLE_VALUE){ SetFilePointer(hf,0,nullptr,FILE_END); DWORD w=0; WriteFile(hf,line.c_str(),(DWORD)(line.size()*sizeof(wchar_t)),&w,nullptr); CloseHandle(hf); }
    }
    if(g_hLog&&IsWindow(g_hLog)){
        SetWindowTextW(g_hLog,buf.c_str());
        int len=GetWindowTextLengthW(g_hLog);
        SendMessageW(g_hLog,EM_SETSEL,(WPARAM)len,(LPARAM)len);
        SendMessageW(g_hLog,EM_SCROLLCARET,0,0);
    }
}
int g_uiCount=0; DWORD g_uiLast=0;

// ---- 工具函数 ------------------------------------------------------------
std::wstring ToLower(std::wstring s){ std::transform(s.begin(),s.end(),s.begin(),::towlower); return s; }
std::wstring Trim(const std::wstring& s){ size_t a=s.find_first_not_of(L" \t\r\n"),b=s.find_last_not_of(L" \t\r\n"); return (a==std::wstring::npos)?L"":s.substr(a,b-a+1); }
void GetModuleDir(wchar_t*p,size_t sz){ GetModuleFileNameW(nullptr,p,(DWORD)sz); wchar_t*x=wcsrchr(p,L'\\'); if(x)*x=0; }
std::wstring ModToStr(UINT m){ std::wstring s; if(m&MOD_CONTROL)s+=L"Ctrl+"; if(m&MOD_ALT)s+=L"Alt+"; if(m&MOD_SHIFT)s+=L"Shift+"; if(m&MOD_WIN)s+=L"Win+"; if(!s.empty())s.pop_back(); return s; }
std::wstring VkToName(UINT vk){ if(vk>='A'&&vk<='Z')return std::wstring(1,(wchar_t)vk); if(vk>=VK_F1&&vk<=VK_F12)return L"F"+std::to_wstring(vk-VK_F1+1); return L"?"; }
void ParseHotkey(const std::wstring& s,UINT&mod,UINT&vk){ mod=0;vk=0; std::wstring t=ToLower(s); size_t p=0; std::wstring tok; while((p=t.find(L'+'))!=std::wstring::npos){ tok=Trim(t.substr(0,p)); if(tok==L"ctrl")mod|=MOD_CONTROL; else if(tok==L"alt")mod|=MOD_ALT; else if(tok==L"shift")mod|=MOD_SHIFT; else if(tok==L"win")mod|=MOD_WIN; t=t.substr(p+1); } tok=Trim(t); if(tok.size()==1)vk=towupper(tok[0]); else if(tok[0]==L'f'&&tok.size()>1){int n=_wtoi(tok.c_str()+1); if(n>=1&&n<=12)vk=VK_F1+n-1;} }

// ---- 配置读写 ------------------------------------------------------------
void LoadConfig(){
    g_config=Config();
    wchar_t buf[4096];
    // UI 热键
    GetPrivateProfileStringW(L"UI",L"Hotkey",L"Ctrl+Alt+H",buf,256,g_cfgPath); ParseHotkey(buf,g_config.uiMod,g_config.uiVk);
    g_config.uiThreshold=GetPrivateProfileIntW(L"UI",L"Threshold",5,g_cfgPath);
    g_config.uiTimeWindow=GetPrivateProfileIntW(L"UI",L"TimeWindow",3000,g_cfgPath);
    g_config.autoStart=GetPrivateProfileIntW(L"UI",L"AutoStart",1,g_cfgPath)!=0;
    g_config.runAsAdmin=GetPrivateProfileIntW(L"UI",L"RunAsAdmin",1,g_cfgPath)!=0;
    GetPrivateProfileStringW(L"UI",L"SelfRename",L"BossKey.exe",buf,256,g_cfgPath); g_config.selfRename=buf;
    // 读取组
    for(int i=1;i<=MAX_GROUPS;i++){
        std::wstring sec=L"Group."+std::to_wstring(i);
        wchar_t nameBuf[128]={0};
        GetPrivateProfileStringW(sec.c_str(),L"Name",L"",nameBuf,128,g_cfgPath);
        if(!nameBuf[0]) continue;
        ActionGroup g;
        g.name=nameBuf;
        GetPrivateProfileStringW(sec.c_str(),L"Minimize",L"Ctrl+Alt+M",buf,256,g_cfgPath); ParseHotkey(buf,g.minMod,g.minVk);
        GetPrivateProfileStringW(sec.c_str(),L"Kill",L"Ctrl+Alt+K",buf,256,g_cfgPath); ParseHotkey(buf,g.killMod,g.killVk);
        // 进程列表（分号分割）
        GetPrivateProfileStringW(sec.c_str(),L"Processes",L"",buf,4096,g_cfgPath);
        if(buf[0]){ std::wstring pl(buf); std::wistringstream ss(pl); std::wstring item; while(std::getline(ss,item,L';')){ item=Trim(item); if(!item.empty()) g.processes.push_back(item); } }
        g_config.groups.push_back(g);
    }
    if(g_config.groups.empty()){
        ActionGroup d; d.name=L"默认组"; d.minMod=MOD_CONTROL|MOD_ALT; d.minVk='M'; d.killMod=MOD_CONTROL|MOD_ALT; d.killVk='K';
        g_config.groups.push_back(d);
    }
    // 自动点击（热键+参数持久化，但 enabled 状态不落盘——启动时总是 disabled）
    GetPrivateProfileStringW(L"AutoClick",L"Hotkey",L"Ctrl+Alt+A",buf,256,g_cfgPath); ParseHotkey(buf,g_config.acHotkeyMod,g_config.acHotkeyVk);
    g_config.acTriggerClicks=GetPrivateProfileIntW(L"AutoClick",L"TriggerClicks",5,g_cfgPath);
    g_config.acTriggerWindow=GetPrivateProfileIntW(L"AutoClick",L"TriggerWindow",1000,g_cfgPath);
    g_config.acCPSMin=GetPrivateProfileIntW(L"AutoClick",L"CPSMin",20,g_cfgPath);
    g_config.acCPSMax=GetPrivateProfileIntW(L"AutoClick",L"CPSMax",30,g_cfgPath);
    g_config.acUseArduino=GetPrivateProfileIntW(L"AutoClick",L"UseArduino",0,g_cfgPath)!=0;
    GetPrivateProfileStringW(L"AutoClick",L"ComPort",L"COM9",buf,64,g_cfgPath); g_config.acComPort=buf;
    g_config.acBeep=GetPrivateProfileIntW(L"AutoClick",L"Beep",1,g_cfgPath)!=0;
    g_config.acEnabled=false;
    // 防止睡眠
    g_config.ksEnabled=GetPrivateProfileIntW(L"KeepAwake",L"Enabled",0,g_cfgPath)!=0;
    g_config.ksSeconds=GetPrivateProfileIntW(L"KeepAwake",L"Seconds",-1,g_cfgPath);
    g_config.ksInterval=GetPrivateProfileIntW(L"KeepAwake",L"Interval",60,g_cfgPath);
    g_config.ksMovePx=GetPrivateProfileIntW(L"KeepAwake",L"MovePx",1,g_cfgPath);
    g_config.ksPortEnabled=GetPrivateProfileIntW(L"KeepAwake",L"PortEnabled",1,g_cfgPath)!=0;
    g_config.ksPort=GetPrivateProfileIntW(L"KeepAwake",L"Port",18888,g_cfgPath);
}
void SaveConfig(){
    // 清除所有旧组段
    for(int i=1;i<=MAX_GROUPS+2;i++) WritePrivateProfileStringW((L"Group."+std::to_wstring(i)).c_str(),nullptr,nullptr,g_cfgPath);
    // 写入 UI 设置
    WritePrivateProfileStringW(L"UI",L"Hotkey",(ModToStr(g_config.uiMod)+L"+"+VkToName(g_config.uiVk)).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"UI",L"Threshold",std::to_wstring(g_config.uiThreshold).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"UI",L"TimeWindow",std::to_wstring(g_config.uiTimeWindow).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"UI",L"AutoStart",g_config.autoStart?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"UI",L"RunAsAdmin",g_config.runAsAdmin?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"UI",L"SelfRename",g_config.selfRename.c_str(),g_cfgPath);
    // 写入组
    for(size_t i=0;i<g_config.groups.size();i++){
        auto& g=g_config.groups[i];
        std::wstring sec=L"Group."+std::to_wstring(i+1);
        WritePrivateProfileStringW(sec.c_str(),L"Name",g.name.c_str(),g_cfgPath);
        WritePrivateProfileStringW(sec.c_str(),L"Minimize",(ModToStr(g.minMod)+L"+"+VkToName(g.minVk)).c_str(),g_cfgPath);
        WritePrivateProfileStringW(sec.c_str(),L"Kill",(ModToStr(g.killMod)+L"+"+VkToName(g.killVk)).c_str(),g_cfgPath);
        std::wstring pl; for(size_t j=0;j<g.processes.size();j++){ if(j)pl+=L";"; pl+=g.processes[j]; }
        WritePrivateProfileStringW(sec.c_str(),L"Processes",pl.c_str(),g_cfgPath);
    }
    // 清理多余空段
    for(size_t i=g_config.groups.size()+1;i<=(size_t)MAX_GROUPS;i++) WritePrivateProfileStringW((L"Group."+std::to_wstring(i)).c_str(),nullptr,nullptr,g_cfgPath);
    // 自动点击 (enabled 不持久化)
    WritePrivateProfileStringW(L"AutoClick",L"Enabled",L"0",g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"Hotkey",(ModToStr(g_config.acHotkeyMod)+L"+"+VkToName(g_config.acHotkeyVk)).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"TriggerClicks",std::to_wstring(g_config.acTriggerClicks).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"TriggerWindow",std::to_wstring(g_config.acTriggerWindow).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"CPSMin",std::to_wstring(g_config.acCPSMin).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"CPSMax",std::to_wstring(g_config.acCPSMax).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"UseArduino",g_config.acUseArduino?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"ComPort",g_config.acComPort.c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"AutoClick",L"Beep",g_config.acBeep?L"1":L"0",g_cfgPath);
    // 防止睡眠
    WritePrivateProfileStringW(L"KeepAwake",L"Enabled",g_config.ksEnabled?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"KeepAwake",L"Seconds",std::to_wstring(g_config.ksSeconds).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"KeepAwake",L"Interval",std::to_wstring(g_config.ksInterval).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"KeepAwake",L"MovePx",std::to_wstring(g_config.ksMovePx).c_str(),g_cfgPath);
    WritePrivateProfileStringW(L"KeepAwake",L"PortEnabled",g_config.ksPortEnabled?L"1":L"0",g_cfgPath);
    WritePrivateProfileStringW(L"KeepAwake",L"Port",std::to_wstring(g_config.ksPort).c_str(),g_cfgPath);
}
void CreateDefaultConfig(){ SaveConfig(); }

// ---- 安装向导 ------------------------------------------------------------
bool RunInstaller(wchar_t* outCfg, size_t sz){
    MessageBoxW(nullptr,L"欢迎使用 BossKey v19.3！\n\n请选择安装目录。\n程序将创建 BossKey.exe、config.ini 和 README.txt。\n\n选择完成后将自动打开 README。",L"BossKey 安装向导",MB_OK|MB_ICONINFORMATION);
    wchar_t installDir[MAX_PATH]={0}; bool ok=false;
    HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE); bool nu=SUCCEEDED(hr);
    IFileOpenDialog*pDlg=nullptr;
    if(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_ALL,IID_IFileOpenDialog,(void**)&pDlg))){
        DWORD opt=0; pDlg->GetOptions(&opt); pDlg->SetOptions(opt|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DEFAULTNOMINIMODE);
        pDlg->SetTitle(L"请选择 BossKey 的安装目录");
        if(SUCCEEDED(pDlg->Show(nullptr))){ IShellItem*pi=nullptr; if(SUCCEEDED(pDlg->GetResult(&pi))){ PWSTR ps=nullptr; if(SUCCEEDED(pi->GetDisplayName(SIGDN_FILESYSPATH,&ps))){ wcscpy_s(installDir,MAX_PATH,ps); CoTaskMemFree(ps); ok=true; } pi->Release(); } }
        pDlg->Release();
    }
    if(nu) CoUninitialize();
    if(!ok) return false;

    wchar_t src[MAX_PATH],dst[MAX_PATH]; GetModuleFileNameW(nullptr,src,MAX_PATH);
    swprintf_s(dst,MAX_PATH,L"%s\\BossKey.exe",installDir);
    if(_wcsicmp(src,dst)!=0){ if(!CopyFileW(src,dst,FALSE)){ MessageBoxW(nullptr,L"复制失败，请检查权限和磁盘空间。",L"错误",MB_OK|MB_ICONERROR); return false; } }
    swprintf_s(outCfg,sz,L"%s\\config.ini",installDir);
    wcscpy_s(g_cfgPath,MAX_PATH,outCfg);
    CreateDefaultConfig();
    // README
    wchar_t rp[MAX_PATH]; swprintf_s(rp,MAX_PATH,L"%s\\README.txt",installDir);
    HANDLE hR=CreateFileW(rp,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(hR!=INVALID_HANDLE_VALUE){ WORD b=0xFEFF; DWORD w; const wchar_t* txt=L"BossKey v19.3 - 老板键工具（分组版 + 鼠标连击 + 防止睡眠）\r\n"
    L"=====================================================\r\n\r\n"
    L"功能一览:\r\n"
    L"  1. 进程隐藏/杀死 - 多组独立热键, 每组独立进程列表\r\n"
    L"  2. 鼠标连击辅助 - 热键开关, 单击5次长按触发, 随机抖动防检测\r\n"
    L"  3. 管理员提权 - 任务计划+注册表双保险, 开机不弹UAC\r\n"
    L"  4. 自身进程伪装 - 可重命名exe文件名, 防IT黑名单\r\n"
    L"  5. 精确进程名匹配 - 填\"chrome.exe\"只匹配chrome, 不误伤其他\r\n\r\n"
    L"默认快捷键:\r\n"
    L"  默认组最小化:    Ctrl+Alt+M  (隐藏该组配置的所有进程窗口)\r\n"
    L"  默认组杀死:      Ctrl+Alt+K  (强制结束该组配置的所有进程)\r\n"
    L"  配置面板呼出:    Ctrl+Alt+H  连按5次 (3秒内)\r\n"
    L"  鼠标连击开关:    Ctrl+Alt+A  按一次启用, 再按关闭\r\n\r\n"
    L"开机自启动与管理员权限:\r\n"
    L"  打开配置面板→高级设置→勾选\"开机自启动\"+\"管理员运行\"\r\n"
    L"  保存后程序通过Windows任务计划以最高权限启动, 不弹UAC\r\n"
    L"  也可手动编辑 config.ini 的[UI]段 AutoStart=1 RunAsAdmin=1\r\n\r\n"
    L"配置文件: config.ini (与BossKey.exe同目录)\r\n"
    L"  修改后需在配置面板点\"保存配置\"或手动重新加载\r\n"
    L"  首次启动若无此文件, 程序会自动创建默认配置\r\n\r\n"
    L"常见进程名参考 (填准确进程名, 可省略.exe后缀):\r\n"
    L"  游戏平台: Steam.exe EpicGamesLauncher.exe Battle.net.exe Origin.exe RiotClientServices.exe ubisoftconnect.exe XboxApp.exe\r\n"
    L"  热门网游: YuanShen.exe BH3.exe StarRail.exe GenshinImpact.exe Wuthering Waves.exe Client-Win64-Shipping.exe\r\n"
    L"  竞技类: League of Legends.exe VALORANT.exe csgo.exe r5apex.exe FortniteClient-Win64-Shipping.exe Overwatch.exe RainbowSix.exe RocketLeague.exe\r\n"
    L"  Steam游戏: dota2.exe cs2.exe Palworld.exe eldenring.exe MonsterHunterWorld.exe GTA5.exe RDR2.exe Cyberpunk2077.exe bg3.exe\r\n"
    L"  魂系/单机: DarkSoulsIII.exe sekiro.exe ArmoredCore6.exe GhostOfTsushima.exe HorizonZeroDawn.exe HogwartsLegacy.exe\r\n"
    L"  模拟/策略: Cities.exe stellaris.exe ck3.exe CivilizationVI.exe TotalWar.exe factorio.exe satisfactory.exe RimWorld.exe\r\n"
    L"  生存/沙盒: Minecraft.exe Terraria.exe valheim.exe Raft.exe SonsOfTheForest.exe Subnautica.exe DayZ.exe ARK.exe Rust.exe\r\n"
    L"  浏览器: chrome.exe msedge.exe firefox.exe brave.exe opera.exe iexplore.exe\r\n"
    L"  聊天: WeChat.exe DingTalk.exe QQ.exe Feishu.exe Telegram.exe Discord.exe Slack.exe Teams.exe\r\n"
    L"  办公: EXCEL.EXE WINWORD.EXE POWERPNT.EXE wps.exe Notepad.exe\r\n"
    L"  开发: Code.exe devenv.exe idea64.exe pycharm64.exe Cursor.exe sublime_text.exe\r\n"
    L"  影音: Spotify.exe Netflix.exe vlc.exe PotPlayer.exe YY.exe\r\n"
    L"  其他: explorer.exe taskmgr.exe regedit.exe cmd.exe powershell.exe\r\n\r\n"
    L"运行: 双击 BossKey.exe (无窗口, 已在后台运行)\r\n"
    L"退出: 任务管理器 → 找到 BossKey.exe → 结束进程\r\n\r\n"
    L"注意: 杀高权限进程须启用\"管理员运行\", 否则可能失败\r\n"
    L"      DirectX全屏游戏用SW_FORCEMINIMIZE强制最小化\r\n"
    L"      鼠标连击每次重启后需重新Ctrl+Alt+A开启(保护硬盘)\r\n";
    WriteFile(hR,&b,sizeof(b),&w,nullptr); WriteFile(hR,txt,(DWORD)(wcslen(txt)*sizeof(wchar_t)),&w,nullptr); CloseHandle(hR); }
    ShellExecuteW(nullptr,L"open",rp,nullptr,nullptr,SW_SHOW);
    if(_wcsicmp(src,dst)!=0){ MessageBoxW(nullptr,(std::wstring(L"安装完成！\n")+installDir+L"\n\nREADME.txt 已打开，新位置程序即将启动。").c_str(),L"BossKey",MB_OK|MB_ICONINFORMATION); SHELLEXECUTEINFOW si={sizeof(si)}; si.lpFile=dst; si.nShow=SW_HIDE; ShellExecuteExW(&si); return false; }
    return true;
}

// ---- 进程操作 ------------------------------------------------------------
bool MatchProcess(const std::wstring& rule, const std::wstring& exeName){
    std::wstring r=ToLower(Trim(rule));
    std::wstring e=ToLower(exeName);
    // 精确匹配（不区分大小写）；用户未写 .exe 后缀时自动补上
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
                break; // 匹配到一个规则就够了
            }
        } while(Process32NextW(hSnap,&pe));
    }
    CloseHandle(hSnap);

    if(!kill){
        // 最小化：额外枚举窗口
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

// ---- 鼠标连击辅助 ----------------------------------------------------------
// WH_JOURNALPLAYBACK 回放队列（回放事件不带注入标志，可绕过反作弊检测）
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
            return 0; // 立即回放
        }
        LeaveCriticalSection(&g_jpCS);
        return 1; // 无回放事件，走真实输入
    }
    return CallNextHookEx(nullptr,nCode,wParam,lParam);
}

// 物理左键是否已松开（用于停止连点）
// 主检测：Raw Input 物理鼠标状态（即时、准确），由 WM_INPUT 维护 g_physLeftDown
// 兜底：若 Raw Input 设备尚未枚举就绪（如开机后首次运行、句柄未匹配），
//       改用主线程采样的 g_asyncLeftDown 去抖检测——以"持续松开 40ms"判定，
//       避开 Arduino 虚拟鼠标点击造成的瞬态（短按瞬开瞬合）。
// 注意：GetAsyncKeyState 必须在会 pump 消息的主线程调用，连点线程不 pump 会读到陈旧状态。
bool PhysButtonReleased(){
    if(g_physMouse==nullptr) g_physMouse=FindPhysMouse();
    if(g_physMouse!=nullptr){
        return !g_physLeftDown;          // HOLD 模式：物理鼠标松开即停（v18.999 起唯一模式）
    }
    if(g_asyncLeftDown){ g_asyncUpSince=0; return false; }
    if(g_asyncUpSince==0) g_asyncUpSince=GetTickCount();
    return (GetTickCount()-g_asyncUpSince)>=40;
}

DWORD WINAPI AutoClickThread(LPVOID p){
    AutoClickState* s=(AutoClickState*)p;
    std::mt19937 rng((unsigned)GetTickCount());
    if(!g_jpInited){ InitializeCriticalSection(&g_jpCS); g_jpInited=true; }
    LogDebug(L"[AutoClick] 连点开始 CPS="+std::to_wstring(g_config.acCPSMin)+L"-"+std::to_wstring(g_config.acCPSMax)+(g_config.acUseArduino?L" Arduino=ON":L" Arduino=OFF"));
    DWORD lastClickLog=0;

    // 尝试打开 Arduino 串口（硬件鼠标通道，对 Raw Input 游戏有效）
    HANDLE hCom=INVALID_HANDLE_VALUE;
    if(g_config.acUseArduino){
        std::wstring port=L"\\\\.\\"+g_config.acComPort;
        hCom=CreateFileW(port.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
        if(hCom!=INVALID_HANDLE_VALUE){
            // 关键：用 GetCommState 拿系统默认 DCB，保留 DTR 默认（HANDSHAKE）。
            // Mbed RP2040 的 USBSerial 靠 DTR 判断"主机已连接"，禁用 DTR 会导致不收发数据。
            DCB dcb={0}; dcb.DCBlength=sizeof(dcb);
            GetCommState(hCom,&dcb);
            dcb.BaudRate=CBR_115200;
            dcb.ByteSize=8;
            dcb.Parity=NOPARITY;
            dcb.StopBits=ONESTOPBIT;
            dcb.fBinary=TRUE;
            dcb.fOutxCtsFlow=FALSE;
            dcb.fOutxDsrFlow=FALSE;
            dcb.fDsrSensitivity=FALSE;
            dcb.fOutX=FALSE;
            dcb.fInX=FALSE;
            dcb.fErrorChar=FALSE;
            dcb.fNull=FALSE;
            dcb.fAbortOnError=FALSE;
            // 关键：必须显式 DTR_CONTROL_ENABLE 持续拉高 DTR。
            // Mbed RP2040 的 USBSerial 靠 DTR 判断"主机已连接"，
            // 默认的 DTR_CONTROL_HANDSHAKE 空闲时会拉低 DTR，导致 Mbed 不回执。
            dcb.fDtrControl=DTR_CONTROL_ENABLE;
            dcb.fRtsControl=RTS_CONTROL_ENABLE;
            SetCommState(hCom,&dcb);
            COMMTIMEOUTS to={0}; to.WriteTotalTimeoutConstant=200; to.ReadTotalTimeoutConstant=500; to.ReadIntervalTimeout=0;
            SetCommTimeouts(hCom,&to);
            PurgeComm(hCom,PURGE_RXCLEAR|PURGE_TXCLEAR);
            Sleep(300); // 等 CDC 就绪（Pico 不会因 DTR 复位，无需长时间等待）
        } else {
            PlayTone(600,300); // 诊断：Arduino 串口打开失败
        }
    }

    // 触发方式：自 v18.999 起仅支持"长按触发"，ArmThread 已确认第6下按住≥250ms 才启动本线程，
    // 因此恒为 HOLD 模式（松开即停）。不再等待/判定 QUICK 模式，避免快速松手被误判为"需再点一下"。
    g_asyncUpSince=0;
    if(g_physMouse==nullptr) g_physMouse=FindPhysMouse();

    // 安装 journal playback 钩子（回放事件无注入标志）
    HHOOK jpHook=SetWindowsHookExW(WH_JOURNALPLAYBACK,JournalPlaybackProc,g_hInst,0);

    // 连点循环：每发一次点击命令，Sleep 后在间隙检测物理左键状态
    while(!s->stop){
        int baseDelay=1000/(g_config.acCPSMin+(rng()%(g_config.acCPSMax-g_config.acCPSMin+1)));
        int jitter=(int)(baseDelay*0.18*((int)(rng()%200)-100)/100.0);
        int delay=baseDelay+jitter; if(delay<8)delay=8;

        // Arduino 被动模式：发 C 让 Arduino 点一下，等回执 K
        if(hCom!=INVALID_HANDLE_VALUE){
            char cmd='C'; DWORD w=0;
            if(!WriteFile(hCom,&cmd,1,&w,nullptr)||w!=1){
                PlayTone(200,200); // 诊断：写串口失败
            }
            // 循环读回执，跳过残留字节，直到读到 'K' 或超时
            char ack=0; DWORD n=0; bool gotK=false;
            DWORD t0=GetTickCount();
            while(GetTickCount()-t0<500){  // 500ms 超时，给 Arduino click 偶发阻塞留时间
                if(ReadFile(hCom,&ack,1,&n,nullptr)&&n==1){
                    if(ack=='K'){ gotK=true; break; }
                    // 非 K 残留字节，继续读
                } else { break; } // 读超时/失败，退出
            }
            // 先检测物理鼠标状态（松开立即停止，不等音效阻塞）
            if(PhysButtonReleased()) break;
            // 松开检测通过，才响提示音（连点仍在继续）
            // 每次 Arduino 点击都给反馈（已确认硬件在动），不依赖是否收到 K 回执，保证用户能听到
            if(g_config.acBeep) PlayTone(1500,30);
            if(!gotK) PlayTone(250,120); // 诊断：本次 500ms 内没收到回执 K（轻微提示）
            // 按 CPS 间隔 Sleep（分段，及时检测松开）
            DWORD slStart=GetTickCount();
            while(GetTickCount()-slStart < (DWORD)delay){
                Sleep(10);
                if(PhysButtonReleased()) break;
            }
            if(PhysButtonReleased()) break;
            if(GetTickCount()-lastClickLog>=1000){ LogDebug(L"[AutoClick] CLICK (Arduino通道)"); lastClickLog=GetTickCount(); }
            continue;
        }

        // 用户态 fallback
        POINT pt; GetCursorPos(&pt);
        DWORD now=GetTickCount();

        EnterCriticalSection(&g_jpCS);
        EVENTMSG down; ZeroMemory(&down,sizeof(down));
        down.message=WM_LBUTTONDOWN; down.paramL=pt.x; down.paramH=pt.y;
        down.time=now; down.hwnd=WindowFromPoint(pt);
        g_jpQueue.push_back(down);
        EVENTMSG up=down; up.message=WM_LBUTTONUP; up.time=now+1;
        g_jpQueue.push_back(up);
        LeaveCriticalSection(&g_jpCS);

        // journal playback 不可用时兜底用 SendInput
        if(!jpHook){
            INPUT in[2]={{INPUT_MOUSE,{0,0,0,MOUSEEVENTF_LEFTDOWN,0,0}},{INPUT_MOUSE,{0,0,0,MOUSEEVENTF_LEFTUP,0,0}}};
            SendInput(2,in,sizeof(INPUT));
        }

        Sleep(delay);
        // 间隙检测用户是否松开（用 Raw Input 物理鼠标状态，未就绪时走 GetAsyncKeyState 去抖兜底）
        if(GetTickCount()-lastClickLog>=1000){ wchar_t pos[40]; swprintf_s(pos,40,L"@(%d,%d)",pt.x,pt.y); LogDebug(L"[AutoClick] CLICK "+std::wstring(pos)); lastClickLog=GetTickCount(); }
        if(PhysButtonReleased()) break;
    }

    // 诊断：记录本次连点停止时的状态，便于复测定位（追加写任务文件夹 rawinput_diag.txt）
    {
        FILE* df=_wfopen(L"rawinput_diag.txt",L"a");
        if(df){
            bool rActive=g_lastPhysRawTime!=0&&(GetTickCount()-g_lastPhysRawTime)<1000;
            fwprintf(df,L"[stop] t=%lu userStop=%d mode=HOLD physDown=%d asyncDown=%d rawActive=%d g_physMouse=%p\n",
                     GetTickCount(),(int)s->stop,(int)g_physLeftDown,(int)g_asyncLeftDown,(int)rActive,(void*)g_physMouse);
            fclose(df);
        }
    }

    // 停止 Arduino 连点
    if(hCom!=INVALID_HANDLE_VALUE){
        char cmd='S'; DWORD w; WriteFile(hCom,&cmd,1,&w,nullptr);
        CloseHandle(hCom);
    }
    if(jpHook) UnhookWindowsHookEx(jpHook);
    LogDebug(L"[AutoClick] 连点停止 (userStop="+std::to_wstring((int)s->stop)+L")");
    s->active=false;
    s->clickCount=0;       // 重置计数，避免下次点一下就触发
    s->leftDown=false;
    return 0;
}

// 长按确认线程：第6下按下后启动。等待 HOLD_THRESHOLD_MS，若用户仍按住 -> 确认"长按触发"
// （HOLD 模式，松开即停）；若提前松开（快速连点）-> 取消，不触发。
// 自 v18.999 起连点仅长按触发，彻底去掉 QUICK（再点一下才停）模式。
static const DWORD AC_HOLD_THRESHOLD_MS=250;
DWORD WINAPI ArmThread(LPVOID p){
    (void)p;
    Sleep(AC_HOLD_THRESHOLD_MS);
    if(!g_ac.arming) return 0; // 已被其它路径取消（理论上不会）
    if(g_physMouse==nullptr) g_physMouse=FindPhysMouse();
    bool stillDown = (g_physMouse!=nullptr)
        ? g_physLeftDown
        : ((GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0); // 设备未就绪时兜底采样
    if(stillDown){
        // 确认长按 -> 触发连点（HOLD 模式）
        g_ac.arming=false;
        g_ac.active=true; g_ac.stop=false;
        if(g_physMouse==nullptr) g_physMouse=FindPhysMouse();
        g_physLeftDown=true; g_asyncUpSince=0;
        PlayTone(1200,80); // 触发成功提示音
        g_ac.thread=CreateThread(nullptr,0,AutoClickThread,&g_ac,0,nullptr);
    } else {
        // 提前松开 = 快速连点，取消，不触发
        g_ac.arming=false;
        g_ac.clickCount=0; g_ac.leftDown=false;
    }
    return 0;
}

LRESULT CALLBACK MouseLLHook(int nCode,WPARAM wp,LPARAM lp){
    if(nCode<0||!g_ac.enabled) return CallNextHookEx(nullptr,nCode,wp,lp);
    auto* m=(MSLLHOOKSTRUCT*)lp;
    if(m->flags&0x01) return CallNextHookEx(nullptr,nCode,wp,lp); // 过滤注入事件

    // 连点激活期间忽略左键事件（Arduino 的真实点击会干扰计数）
    if(g_ac.active) return CallNextHookEx(nullptr,nCode,wp,lp);
    // 长按确认期间（第6下按住等待≥阈值）忽略额外按下，避免重复 arming
    if(g_ac.arming) return CallNextHookEx(nullptr,nCode,wp,lp);

    DWORD now=GetTickCount();
    if(wp==WM_LBUTTONDOWN){
        if(!g_ac.leftDown){
            g_ac.leftDown=true;
            // 已完成 trigger 次完整点击，这次按下进入"长按确认"阶段（不直接触发）。
            // 由 ArmThread 等待按住≥阈值；提前松开视为快速连点 -> 取消，不触发。
            if(g_ac.clickCount>=g_config.acTriggerClicks){
                g_ac.arming=true;
                HANDLE h=CreateThread(nullptr,0,ArmThread,&g_ac,0,nullptr);
                if(h) CloseHandle(h); // 线程自管理，句柄无需保留
            }
        }
    } else if(wp==WM_LBUTTONUP){
        if(!g_ac.leftDown) return CallNextHookEx(nullptr,nCode,wp,lp);
        g_ac.leftDown=false;
        // 长按确认期间释放：交给 ArmThread 判定为"提前松开"并取消，这里不计入连点
        if(g_ac.arming) return CallNextHookEx(nullptr,nCode,wp,lp);
        // 完成一次完整点击，计数 +1
        if(!g_ac.lastClickTime||(now-g_ac.lastClickTime)>g_config.acTriggerWindow) g_ac.clickCount=1;
        else g_ac.clickCount++;
        g_ac.lastClickTime=now;
    }
    return CallNextHookEx(nullptr,nCode,wp,lp);
}

void ToggleAutoClick(){
    g_config.acEnabled=!g_config.acEnabled; g_ac.enabled=g_config.acEnabled;
    if(g_ac.enabled){
        if(!g_ac.hook) g_ac.hook=SetWindowsHookExW(WH_MOUSE_LL,MouseLLHook,nullptr,0);
        // 重置状态，避免上次连点残留导致异常触发
        g_ac.clickCount=0; g_ac.leftDown=false; g_ac.active=false; g_ac.stop=false; g_ac.arming=false;
        g_physMouse=nullptr; g_physMouseName.clear(); g_physLeftDown=false; g_asyncUpSince=0; g_lastPhysRawTime=0;
        std::wstring msg=L"AutoClick enabled\n\nClick "+std::to_wstring(g_config.acTriggerClicks)+L" times, then HOLD the next click (keep it pressed) to start; release to stop. (Quick taps no longer trigger.)";
        if(g_config.runAsAdmin&&!IsRunningAsAdmin()){
            msg+=L"\n\n注意: 当前非管理员权限。若游戏以管理员运行, 连点会被UIPI拦截无效。\n请以管理员身份重新运行 BossKey。";
        }
        MessageBoxW(nullptr,msg.c_str(),L"BossKey",MB_OK|MB_ICONINFORMATION);
        // MessageBox 的"确定"点击会被鼠标钩子计数，重置避免干扰触发次数
        g_ac.clickCount=0; g_ac.leftDown=false;
    } else {
        if(g_ac.hook){ UnhookWindowsHookEx(g_ac.hook); g_ac.hook=nullptr; }
        g_ac.stop=true; g_ac.leftDown=false; g_ac.active=false; g_ac.arming=false; g_ac.clickCount=0;
        g_physMouse=nullptr; g_physMouseName.clear(); g_physLeftDown=false; g_asyncUpSince=0; g_lastPhysRawTime=0;
        if(g_ac.thread){ WaitForSingleObject(g_ac.thread,500); CloseHandle(g_ac.thread); g_ac.thread=nullptr; }
        MessageBoxW(nullptr,L"AutoClick disabled.",L"BossKey",MB_OK|MB_ICONINFORMATION);
    }
    SaveConfig();
}

// ===================== 防止睡眠 =====================
// 机制：SetThreadExecutionState(ES_CONTINUOUS|ES_SYSTEM_REQUIRED|ES_DISPLAY_REQUIRED) 告知系统保持
// 系统+显示器唤醒；并按刷新周期再注入一次"净位移为 0 的鼠标轻移"以对抗强制锁屏策略。
// 注入事件带 LLMHF_INJECTED 标志，MouseLLHook 已过滤，不会干扰连点计数。
void StopKeepAwake(){
    // 注意：用局部变量缓存句柄。线程退出时会自行把 g_ks.thread 置 nullptr，
    // 若此处再读 g_ks.thread 会读到 nullptr 导致句柄泄漏（每次重启都会漏一个）。
    HANDLE th=g_ks.thread;
    if(th){
        g_ks.stop=true;
        WaitForSingleObject(th,2000);
        CloseHandle(th);
    }
    g_ks.thread=nullptr;
    g_ks.active=false;
}
void SetKeepAwake(bool on,int seconds,int interval,int movePx){
    if(on){
        if(g_ks.active) StopKeepAwake(); // 以新参数重启
        g_ks.durationSec = (seconds<0)?-1:seconds;
        g_ks.intervalSec = (interval<1)?1:interval;
        g_ks.movePx = (movePx<1)?1:movePx;
        g_ks.startTick=0; g_ks.stop=false; g_ks.active=true;
        g_ks.thread=CreateThread(nullptr,0,KeepAwakeThread,&g_ks,0,nullptr);
    } else {
        StopKeepAwake();
    }
}
DWORD WINAPI KeepAwakeThread(LPVOID p){
    KeepAwakeState* s=(KeepAwakeState*)p;
    s->startTick=GetTickCount();
    LogDebug(L"[KeepAwake] START dur="+std::to_wstring(s->durationSec)+L" iv="+std::to_wstring(s->intervalSec)+L"s px=±"+std::to_wstring(s->movePx));
    while(!s->stop){
        // 主机制：声明保持系统+显示器唤醒（持续有效）
        SetThreadExecutionState(ES_CONTINUOUS|ES_SYSTEM_REQUIRED|ES_DISPLAY_REQUIRED);
        // 轻量输入：移动 ±movePx 像素再移回，净位移为 0，仅刷新会话空闲计时器（防锁屏）
        INPUT in[2]={0};
        in[0].type=INPUT_MOUSE; in[0].mi.dx=(LONG)s->movePx; in[0].mi.dy=0; in[0].mi.dwFlags=MOUSEEVENTF_MOVE;
        in[1].type=INPUT_MOUSE; in[1].mi.dx=-(LONG)s->movePx; in[1].mi.dy=0; in[1].mi.dwFlags=MOUSEEVENTF_MOVE;
        SendInput(2,in,sizeof(INPUT));
        LogDebug(L"[KeepAwake] MOVE ±"+std::to_wstring(s->movePx)+L"px (保持系统/显示器唤醒)");
        // 持续时间判定
        if(s->durationSec>0){
            DWORD el=(GetTickCount()-s->startTick)/1000;
            if((int)el>=(int)s->durationSec) break;
        }
        // 分段休眠，保证停止指令能及时响应
        int total=s->intervalSec*1000; if(total<400)total=400;
        const int chunk=400;
        for(int t=0;t<total;){
            if(s->stop) break;
            int sl=(total-t<chunk)?(total-t):chunk;
            Sleep(sl); t+=sl;
        }
    }
    SetThreadExecutionState(ES_CONTINUOUS); // 清除要求，恢复正常睡眠
    LogDebug(L"[KeepAwake] STOP");
    s->active=false; s->thread=nullptr;
    return 0;
}

// ===================== 本地控制端口 =====================
// 文本协议（每行一条命令，仅监听 127.0.0.1）：
//   ON [seconds] [interval]   启用防止睡眠（参数缺省用配置值，-1=长期）
//   OFF                      停用
//   STATUS                   返回 ACTIVE/DURATION/INTERVAL/REMAIN
// 响应以 \r\n 结尾。
static bool IEqualsPrefix(const std::string& s,const char* pre){
    size_t n=strlen(pre);
    if(s.size()<n) return false;
    for(size_t i=0;i<n;i++) if(tolower((unsigned char)s[i])!=tolower((unsigned char)pre[i])) return false;
    return true;
}
void HandleClient(SOCKET cs){
    char buf[256]; int total=0;
    timeval tv; tv.tv_sec=3; tv.tv_usec=0; fd_set rfds;
    // 读取一行（以 \n 结束），按字符读取，避免粘包
    while(total<(int)sizeof(buf)-1){
        FD_ZERO(&rfds); FD_SET(cs,&rfds);
        int sel=select(0,&rfds,nullptr,nullptr,&tv);
        if(sel<=0) break;
        char c; int r=recv(cs,&c,1,0);
        if(r<=0) break;
        if(c=='\n') break;
        if(c!='\r') buf[total++]=c; // 去掉 \r，仅保留 \n 之前的内容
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
        int sel=select(0,&rfds,nullptr,nullptr,&tv);
        if(sel>0 && FD_ISSET(ls,&rfds)){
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
    // 等待上限放到 5s：HandleClient 在 select 上最长阻塞 3s（客户端连上却不发数据），
    // 若 2s 就放弃会留下仍存活的监听线程，随后 StartPortServer 会二次 bind 同端口。
    HANDLE th=g_port.thread;
    if(th){ WaitForSingleObject(th,5000); CloseHandle(th); }
    g_port.thread=nullptr;
}

// 物理鼠标 Raw Input 处理：用稳定设备名区分物理鼠标与 Arduino 虚拟鼠标，追踪 g_physLeftDown。
// 关键设计：用独立 WndProc 而非在主消息泵内联处理。这样即便主泵被模态弹窗
// （启用提示框、配置对话框等）阻塞，模态循环内部的 DispatchMessage 仍会回调本过程，
// g_physLeftDown 持续更新 -> 解决"弹窗开着时触发连点 -> 松开无法自动停止"。
static LRESULT CALLBACK RawInputWndProc(HWND hw,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INPUT){
        UINT sz=0;
        GetRawInputData((HRAWINPUT)lp,RID_INPUT,nullptr,&sz,sizeof(RAWINPUTHEADER));
        if(sz>0 && sz<=4096){
            std::vector<BYTE> buf(sz);
            UINT written=GetRawInputData((HRAWINPUT)lp,RID_INPUT,buf.data(),&sz,sizeof(RAWINPUTHEADER));
            if(written!=(UINT)-1 && written>0){
                RAWINPUT* raw=(RAWINPUT*)buf.data();
                if(raw->header.dwType==RIM_TYPEMOUSE){
                    HANDLE dev=raw->header.hDevice;
                    USHORT f=raw->data.mouse.usButtonFlags;
                    bool down=(f&RI_MOUSE_LEFT_BUTTON_DOWN)!=0;
                    bool up=(f&RI_MOUSE_LEFT_BUTTON_UP)!=0;
                    if(down||up){
                        std::wstring dname;
                        { UINT sz=0; GetRawInputDeviceInfoW(dev,RIDI_DEVICENAME,nullptr,&sz);
                          if(sz>1){ std::vector<wchar_t> b(sz);
                            if(GetRawInputDeviceInfoW(dev,RIDI_DEVICENAME,b.data(),&sz)!=(UINT)-1) dname=b.data(); } }
                        // 物理鼠标名未定：以第一个产生 left-down 的设备名为基准。
                        // Arduino 的 down 在连点开始后才产生，故首个 down 必为用户物理鼠标，无需依赖 VID 区分。
                        if(g_physMouseName.empty() && down && !dname.empty()){
                            g_physMouseName=dname; g_physMouse=dev;
                        }
                        if(!g_physMouseName.empty()){
                            // 仅处理设备名匹配物理鼠标的事件；Arduino 鼠标名不同，自然被忽略（彻底免疫 VID 漏判）
                            if(dname==g_physMouseName){
                                g_physMouse=dev; // 动态刷新 hDevice（应对重枚举）
                                g_lastPhysRawTime=GetTickCount();
                                if(down) g_physLeftDown=true;
                                if(up)   g_physLeftDown=false;
                                // （v18.999 起仅 HOLD 模式，松开即停；不再需要 QUICK armed 逻辑）
                            }
                        } else {
                            // 物理鼠标名未知（极端首机）：保守按 hDevice 匹配，避免 Arduino 污染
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
// 首次运行时清理旧版本的开机自启动残留
void CleanupOldAutoStart(){
    RunSchtasks(L"/Delete /TN \"BossKey\" /F",false);
    HKEY hk; if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_SET_VALUE,&hk)==ERROR_SUCCESS){ RegDeleteValueW(hk,L"BossKey"); RegCloseKey(hk); }
}
void SetAutoStart(bool on){
    RunSchtasks(L"/Delete /TN \"BossKey\" /F",false);
    HKEY hk; if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_SET_VALUE,&hk)==ERROR_SUCCESS){ RegDeleteValueW(hk,L"BossKey"); RegCloseKey(hk); }
    if(!on) return;
    wchar_t ep[MAX_PATH]; GetModuleFileNameW(nullptr,ep,MAX_PATH);
    if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_SET_VALUE,&hk)==ERROR_SUCCESS){ RegSetValueExW(hk,L"BossKey",0,REG_SZ,(const BYTE*)ep,(DWORD)((wcslen(ep)+1)*sizeof(wchar_t))); RegCloseKey(hk); }
    if(g_config.runAsAdmin){ std::wstring a=L"/Create /TN \"BossKey\" /TR \"\\\""+std::wstring(ep)+L"\\\"\" /SC ONLOGON /RL HIGHEST /F"; RunSchtasks(a.c_str(),true); }
}
bool IsAutoStartEnabled(){
    wchar_t sd[MAX_PATH]; GetSystemDirectoryW(sd,MAX_PATH); std::wstring cmd=std::wstring(sd)+L"\\schtasks.exe /Query /TN \"BossKey\" /FO CSV /NH";
    STARTUPINFOW si={sizeof(si),0,0,0,0,0,0,0,0,0,0,STARTF_USESHOWWINDOW,0,0,nullptr,0,0,0}; si.wShowWindow=SW_HIDE; PROCESS_INFORMATION pi={0};
    std::vector<wchar_t> cb(cmd.begin(),cmd.end()); cb.push_back(0);
    if(CreateProcessW(nullptr,cb.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)){ WaitForSingleObject(pi.hProcess,3000); DWORD ec=0; GetExitCodeProcess(pi.hProcess,&ec); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); if(ec==0) return true; }
    HKEY hk; if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_READ,&hk)==ERROR_SUCCESS){ wchar_t v[MAX_PATH]={0}; DWORD sz=sizeof(v),ty=0; LONG r=RegQueryValueExW(hk,L"BossKey",nullptr,&ty,(BYTE*)v,&sz); RegCloseKey(hk); return r==ERROR_SUCCESS; }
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
        
        // ===== 热键设置 GroupBox =====
        grp=CreateWindowExW(0,L"BUTTON",L"热键设置（修改后点保存生效）",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,10,5,595,175,hw,nullptr,g_hInst,nullptr);
        SendMessage(grp,WM_SETFONT,(WPARAM)hf,TRUE);
        
        // 动作组行
        CreateWindowExW(0,L"STATIC",L"当前组:",WS_CHILD|WS_VISIBLE,22,24,55,22,hw,nullptr,g_hInst,nullptr);
        HWND gs=CreateWindowExW(0,L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,78,22,140,200,hw,(HMENU)IDC_GROUP_SEL,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"+组",WS_CHILD|WS_VISIBLE,225,20,50,24,hw,(HMENU)IDC_GROUP_ADD,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"删除组",WS_CHILD|WS_VISIBLE,280,20,60,24,hw,(HMENU)IDC_GROUP_DEL,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"名称:",WS_CHILD|WS_VISIBLE,348,24,40,22,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE,390,22,120,22,hw,(HMENU)IDC_GROUP_NAME,g_hInst,nullptr);
        
        // 四行热键：最小化/杀死/显示UI/连击
        const wchar_t* hkRowLabels[4]={L"最小化:",L"杀死:",L"显示界面:",L"连击开关:"};
        int hkModBases[4]={IDC_HK_MIN_MOD_CTRL,IDC_HK_KILL_MOD_CTRL,IDC_HK_UI_MOD_CTRL,IDC_HK_AC_MOD_CTRL};
        int hkKeyIds[4]={IDC_HK_MIN_KEY,IDC_HK_KILL_KEY,IDC_HK_UI_KEY,IDC_HK_AC_KEY};
        const wchar_t* modNames[]={L"Ctrl",L"Alt",L"Shift",L"Win"};
        
        for(int i=0;i<4;i++){
            int y=52+i*28;
            CreateWindowExW(0,L"STATIC",hkRowLabels[i],WS_CHILD|WS_VISIBLE|SS_RIGHT,22,y+2,68,20,hw,nullptr,g_hInst,nullptr);
            for(int j=0;j<4;j++){
                int x=98+j*58;
                bt=CreateWindowExW(0,L"BUTTON",modNames[j],WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,x,y,52,20,hw,(HMENU)(hkModBases[i]+j),g_hInst,nullptr);
            }
            CreateWindowExW(0,L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,335,y,50,200,hw,(HMENU)hkKeyIds[i],g_hInst,nullptr);
        }
        // 显示界面行尾部: 连按次数
        CreateWindowExW(0,L"STATIC",L"连按",WS_CHILD|WS_VISIBLE,392,112,30,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"5",WS_CHILD|WS_VISIBLE|ES_NUMBER,425,110,38,22,hw,(HMENU)IDC_HK_UI_COUNT,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"次呼出",WS_CHILD|WS_VISIBLE,466,112,45,20,hw,nullptr,g_hInst,nullptr);
        
        // ===== 进程列表 GroupBox =====
        grp=CreateWindowExW(0,L"BUTTON",L"进程列表 (精确进程名, 可省略.exe)",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,10,185,595,175,hw,nullptr,g_hInst,nullptr);
        SendMessage(grp,WM_SETFONT,(WPARAM)hf,TRUE);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE,22,208,440,22,hw,(HMENU)IDC_PROC_EDIT,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"+添加",WS_CHILD|WS_VISIBLE,470,207,65,24,hw,(HMENU)IDC_PROC_ADD,g_hInst,nullptr);
        HWND pl=CreateWindowExW(WS_EX_CLIENTEDGE,L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|LBS_NOTIFY,22,236,440,110,hw,(HMENU)IDC_PROC_LIST,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"删除选中",WS_CHILD|WS_VISIBLE,470,260,65,28,hw,(HMENU)IDC_PROC_DEL,g_hInst,nullptr);
        
        // ===== 鼠标连击 GroupBox =====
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
        // 第二行：Arduino 硬件鼠标
        CreateWindowExW(0,L"BUTTON",L"启用Arduino硬件鼠标",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,22,416,150,22,hw,(HMENU)IDC_AC_USEARDUINO,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"COM口:",WS_CHILD|WS_VISIBLE,180,418,50,20,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"COM11",WS_CHILD|WS_VISIBLE,230,416,80,22,hw,(HMENU)IDC_AC_COMPORT,g_hInst,nullptr);
        CreateWindowExW(0,L"BUTTON",L"提示音",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,320,416,70,22,hw,(HMENU)IDC_AC_BEEP,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"(游戏战斗场景连点用)",WS_CHILD|WS_VISIBLE,395,418,160,20,hw,nullptr,g_hInst,nullptr);
        
        // ===== 高级设置 GroupBox =====
        grp=CreateWindowExW(0,L"BUTTON",L"高级设置",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,10,465,595,65,hw,nullptr,g_hInst,nullptr);
        SendMessage(grp,WM_SETFONT,(WPARAM)hf,TRUE);
        CreateWindowExW(0,L"STATIC",L"时间窗口(秒):",WS_CHILD|WS_VISIBLE,22,492,80,22,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"3",WS_CHILD|WS_VISIBLE|ES_NUMBER,105,490,40,22,hw,(HMENU)IDC_TIMEWINDOW,g_hInst,nullptr);
        CreateWindowExW(0,L"BUTTON",L"开机自启动",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,155,492,100,22,hw,(HMENU)IDC_AUTOSTART,g_hInst,nullptr);
        CreateWindowExW(0,L"BUTTON",L"管理员运行",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,258,492,100,22,hw,(HMENU)IDC_RUNASADMIN,g_hInst,nullptr);
        CreateWindowExW(0,L"STATIC",L"进程名:",WS_CHILD|WS_VISIBLE,362,494,50,22,hw,nullptr,g_hInst,nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"BossKey.exe",WS_CHILD|WS_VISIBLE,412,490,110,22,hw,(HMENU)IDC_SELF_RENAME,g_hInst,nullptr);
        
        // ===== 防止睡眠 GroupBox =====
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

        // ===== 按钮 =====
        bt=CreateWindowExW(0,L"BUTTON",L"保存配置",WS_CHILD|WS_VISIBLE,100,725,90,30,hw,(HMENU)IDC_BTN_SAVE,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"重置",WS_CHILD|WS_VISIBLE,200,725,60,30,hw,(HMENU)IDC_BTN_RESET,g_hInst,nullptr);
        bt=CreateWindowExW(0,L"BUTTON",L"关闭",WS_CHILD|WS_VISIBLE,270,725,60,30,hw,(HMENU)IDC_BTN_CLOSE,g_hInst,nullptr);

        // ===== 调试日志 GroupBox =====
        grp=CreateWindowExW(0,L"BUTTON",L"调试日志（实时显示端口收发 / 连点 / 移动鼠标 / 结束进程等操作）",WS_CHILD|WS_VISIBLE|BS_GROUPBOX,10,765,595,170,hw,nullptr,g_hInst,nullptr);
        SendMessage(grp,WM_SETFONT,(WPARAM)hf,TRUE);
        g_hLog=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,22,785,571,140,hw,(HMENU)IDC_DBG_LOG,g_hInst,nullptr);
        SendMessage(g_hLog,EM_LIMITTEXT,(WPARAM)64000,0);
        
        // 设置字体
        for(HWND c=GetWindow(hw,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)) SendMessage(c,WM_SETFONT,(WPARAM)hf,TRUE);
        // 填充数据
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
        // 防止睡眠控件初值
        CheckDlgButton(hw,IDC_KS_ENABLE,g_config.ksEnabled?BST_CHECKED:BST_UNCHECKED);
        CheckDlgButton(hw,IDC_KS_PORTEN,g_config.ksPortEnabled?BST_CHECKED:BST_UNCHECKED);
        SetDlgItemTextW(hw,IDC_KS_SECONDS,std::to_wstring(g_config.ksSeconds).c_str());
        SetDlgItemTextW(hw,IDC_KS_INTERVAL,std::to_wstring(g_config.ksInterval).c_str());
        SetDlgItemTextW(hw,IDC_KS_PORT,std::to_wstring(g_config.ksPort).c_str());
        SetDlgItemTextW(hw,IDC_KS_MOVEPX,std::to_wstring(g_config.ksMovePx).c_str());
        // 调试日志：填入配置面板打开前已累积的缓冲（面板关闭期间日志仍在文件 + g_logBuf 中累积）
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
        else if(id==IDC_BTN_SAVE){
            // 记录旧的防睡/端口参数：保存后据此判断是否需要立即重新应用到正在运行的线程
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
            { wchar_t renameBuf[256]; GetDlgItemTextW(hw,IDC_SELF_RENAME,renameBuf,256); if(renameBuf[0])g_config.selfRename=renameBuf; }
            GetDlgItemTextW(hw,IDC_AC_TRIGGER_CLICKS,b,32); g_config.acTriggerClicks=_wtoi(b); if(g_config.acTriggerClicks<2)g_config.acTriggerClicks=2;
            GetDlgItemTextW(hw,IDC_AC_CPS_MIN,b,32); g_config.acCPSMin=_wtoi(b); if(g_config.acCPSMin<5)g_config.acCPSMin=5;
            GetDlgItemTextW(hw,IDC_AC_CPS_MAX,b,32); g_config.acCPSMax=_wtoi(b); if(g_config.acCPSMax<g_config.acCPSMin)g_config.acCPSMax=g_config.acCPSMin;
            GetDlgItemTextW(hw,IDC_AC_TRIGGER_WINDOW,b,32); g_config.acTriggerWindow=_wtoi(b); if(g_config.acTriggerWindow<200)g_config.acTriggerWindow=200;
            // 保存后把实际生效值回写到输入框，防止用户看到旧值误以为没保存/被截断
            SetDlgItemTextW(hw,IDC_HK_UI_COUNT,std::to_wstring(g_config.uiThreshold).c_str());
            SetDlgItemTextW(hw,IDC_TIMEWINDOW,std::to_wstring(g_config.uiTimeWindow/1000).c_str());
            SetDlgItemTextW(hw,IDC_AC_TRIGGER_CLICKS,std::to_wstring(g_config.acTriggerClicks).c_str());
            SetDlgItemTextW(hw,IDC_AC_CPS_MIN,std::to_wstring(g_config.acCPSMin).c_str());
            SetDlgItemTextW(hw,IDC_AC_CPS_MAX,std::to_wstring(g_config.acCPSMax).c_str());
            SetDlgItemTextW(hw,IDC_AC_TRIGGER_WINDOW,std::to_wstring(g_config.acTriggerWindow).c_str());
            g_config.acUseArduino=IsDlgButtonChecked(hw,IDC_AC_USEARDUINO)==BST_CHECKED;
            GetDlgItemTextW(hw,IDC_AC_COMPORT,b,32); if(b[0])g_config.acComPort=b;
            g_config.acBeep=IsDlgButtonChecked(hw,IDC_AC_BEEP)==BST_CHECKED;
            // 防止睡眠
            g_config.ksEnabled=IsDlgButtonChecked(hw,IDC_KS_ENABLE)==BST_CHECKED;
            g_config.ksPortEnabled=IsDlgButtonChecked(hw,IDC_KS_PORTEN)==BST_CHECKED;
            GetDlgItemTextW(hw,IDC_KS_SECONDS,b,32); g_config.ksSeconds=_wtoi(b); // -1=长期，其它=秒
            GetDlgItemTextW(hw,IDC_KS_INTERVAL,b,32); g_config.ksInterval=_wtoi(b); if(g_config.ksInterval<1)g_config.ksInterval=1;
            GetDlgItemTextW(hw,IDC_KS_PORT,b,32); g_config.ksPort=_wtoi(b); if(g_config.ksPort<1||g_config.ksPort>65535)g_config.ksPort=18888;
            GetDlgItemTextW(hw,IDC_KS_MOVEPX,b,32); g_config.ksMovePx=_wtoi(b); if(g_config.ksMovePx<1)g_config.ksMovePx=1;
            // 保存后把实际生效（已钳制）的防睡值回写到输入框——必须在“读取控件”之后执行，否则先写入旧配置值会被立刻读回，覆盖用户输入
            SetDlgItemTextW(hw,IDC_KS_SECONDS,std::to_wstring(g_config.ksSeconds).c_str());
            SetDlgItemTextW(hw,IDC_KS_INTERVAL,std::to_wstring(g_config.ksInterval).c_str());
            SetDlgItemTextW(hw,IDC_KS_PORT,std::to_wstring(g_config.ksPort).c_str());
            SetDlgItemTextW(hw,IDC_KS_MOVEPX,std::to_wstring(g_config.ksMovePx).c_str());
            SaveConfig(); SetAutoStart(g_config.autoStart);
            // 立即把防睡参数应用到正在运行的线程：否则改"刷新周期/移动像素/持续时间"只是写进 INI，
            // 当前线程仍按启动时的旧参数跑（表现为"设成 1 秒却没动静"，必须重启程序才生效）。
            bool ksChanged = (oldKsEnabled!=g_config.ksEnabled) || (oldKsSeconds!=g_config.ksSeconds)
                          || (oldKsInterval!=g_config.ksInterval) || (oldKsMovePx!=g_config.ksMovePx);
            if(ksChanged){
                LogDebug(std::wstring(L"[Config] 防睡参数变更，立即重新应用：enabled=")+(g_config.ksEnabled?L"1":L"0")
                        +L" dur="+std::to_wstring(g_config.ksSeconds)+L" iv="+std::to_wstring(g_config.ksInterval)
                        +L"s px=±"+std::to_wstring(g_config.ksMovePx));
                if(g_config.ksEnabled) SetKeepAwake(true,g_config.ksSeconds,g_config.ksInterval,g_config.ksMovePx);
                else                   StopKeepAwake();
            }
            // 端口：端口号或启用开关变化时，停旧监听再按新端口启动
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
    int ww=620,wh=960; int sx=(GetSystemMetrics(SM_CXSCREEN)-ww)/2,sy=(GetSystemMetrics(SM_CYSCREEN)-wh)/2; if(sx<0)sx=0; if(sy<0)sy=0;
    g_hWnd=CreateWindowExW(WS_EX_CONTROLPARENT,L"BKConfig",L"BossKey v19.3 - 配置面板",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,sx,sy,ww,wh,nullptr,nullptr,g_hInst,nullptr);
    if(g_hWnd){ ShowWindow(g_hWnd,SW_SHOW); UpdateWindow(g_hWnd); SetForegroundWindow(g_hWnd); }
}

// ---- 主入口 ---------------------------------------------------------------
int WINAPI wWinMain(HINSTANCE hI,HINSTANCE,LPWSTR cmd,int){
    g_hInst=hI; bool renamed=(cmd&&wcsstr(cmd,L"--renamed"));
    HANDLE hM=CreateMutexW(nullptr,TRUE,SINGLE_INSTANCE_MUTEX); if(GetLastError()==ERROR_ALREADY_EXISTS) return 0;

    wchar_t md[MAX_PATH]; GetModuleDir(md,MAX_PATH); swprintf_s(g_cfgPath,MAX_PATH,L"%s\\config.ini",md);
    // 调试日志路径（与 config.ini 同目录）
    { wchar_t ddir[MAX_PATH]; wcsncpy_s(ddir,MAX_PATH,g_cfgPath,MAX_PATH); wchar_t* sl=wcsrchr(ddir,L'\\'); if(sl)*(sl+1)=0; swprintf_s(g_dbgPath,MAX_PATH,L"%sbosskey_debug.log",ddir); }
    InitializeCriticalSection(&g_logCs);
    DWORD attr=GetFileAttributesW(g_cfgPath);
    if(attr==INVALID_FILE_ATTRIBUTES){ CleanupOldAutoStart(); if(!RunInstaller(g_cfgPath,MAX_PATH)){ ReleaseMutex(hM); CloseHandle(hM); return 0; } }
    LoadConfig();

    if(!renamed){
        wchar_t sp[MAX_PATH],*sn; GetModuleFileNameW(nullptr,sp,MAX_PATH); sn=wcsrchr(sp,L'\\'); sn=sn?sn+1:sp;
        if(_wcsicmp(sn,g_config.selfRename.c_str())!=0){ wchar_t np[MAX_PATH]; swprintf_s(np,MAX_PATH,L"%s\\%s",md,g_config.selfRename.c_str()); CopyFileW(sp,np,FALSE); SHELLEXECUTEINFOW si={sizeof(si)}; si.lpFile=np; si.lpParameters=L"--renamed"; si.nShow=SW_HIDE; ShellExecuteExW(&si); ReleaseMutex(hM); CloseHandle(hM); return 0; }
    }
    if(g_config.runAsAdmin&&!IsRunningAsAdmin()){ wchar_t sp[MAX_PATH]; GetModuleFileNameW(nullptr,sp,MAX_PATH); SHELLEXECUTEINFOW si={sizeof(si),0,nullptr,L"runas",sp,nullptr,nullptr,SW_HIDE}; ShellExecuteExW(&si); ReleaseMutex(hM); CloseHandle(hM); return 0; }
    if(g_config.autoStart) SetAutoStart(true);
    RegisterAllHotkeys();
    if(g_config.acEnabled){ g_ac.enabled=true; g_ac.hook=SetWindowsHookExW(WH_MOUSE_LL,MouseLLHook,nullptr,0); }

    // 防止睡眠：按配置启动（开机自启）
    if(g_config.ksEnabled) SetKeepAwake(true,g_config.ksSeconds,g_config.ksInterval,g_config.ksMovePx);
    if(g_config.ksPortEnabled){ g_port.port=g_config.ksPort; StartPortServer(); }

    // 注册 Raw Input 鼠标监听，用于区分物理鼠标和 Arduino 虚拟鼠标
    // 关键：RIDEV_INPUTSINK 必须指定 hwndTarget，用 message-only 窗口接收
    {
        // 注册专用窗口类（自带 WndProc 处理 WM_INPUT）。用内联处理会在模态弹窗阻塞主泵时失效。
        WNDCLASSEXW wcx={sizeof(wcx)};
        wcx.lpfnWndProc=RawInputWndProc;
        wcx.hInstance=g_hInst;
        wcx.lpszClassName=L"BKRawInputWnd";
        if(!GetClassInfoExW(g_hInst,L"BKRawInputWnd",&wcx)) RegisterClassExW(&wcx);
        HWND hMsgWnd=CreateWindowExW(0,L"BKRawInputWnd",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,g_hInst,nullptr);
        RAWINPUTDEVICE rid={0};
        rid.usUsagePage=0x01; rid.usUsage=0x02; // Generic Desktop / Mouse
        rid.dwFlags=RIDEV_INPUTSINK;            // 后台也接收
        rid.hwndTarget=hMsgWnd;                 // 必须指定窗口（其 WndProc 处理 WM_INPUT）
        RegisterRawInputDevices(&rid,1,sizeof(rid));
    }

    MSG m;
    while(GetMessage(&m,nullptr,0,0)>0){
        // 主线程（会 pump 消息）采样左键异步状态，供连点线程的兜底停止检测使用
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
            // 派发给 RawInputWndProc（独立窗口过程）处理。
            // 关键：即便主泵被模态弹窗（启用提示框/配置框）阻塞，模态循环内部的 DispatchMessage
            // 仍会回调 RawInputWndProc，物理鼠标状态 g_physLeftDown 持续更新，
            // 从而彻底解决"弹窗开着时触发连点 -> 松开无法自动停止"。
            DispatchMessage(&m);
            continue;
        }
        TranslateMessage(&m); DispatchMessage(&m);
    }
    // 防止睡眠：停止线程与端口服务
    StopKeepAwake();
    StopPortServer();
    UnregisterAllHotkeys(); 
    if(g_ac.hook){ UnhookWindowsHookEx(g_ac.hook); g_ac.hook=nullptr; }
    g_ac.stop=true; g_ac.active=false; if(g_ac.thread){ WaitForSingleObject(g_ac.thread,500); CloseHandle(g_ac.thread); }
    ReleaseMutex(hM); CloseHandle(hM);
    return 0;
}
