#include "experience.h"
#include <mmsystem.h>
#include <commdlg.h>
namespace{
vector<BYTE> current;
constexpr int rate=44100;
struct Header{
    char riff[4]={'R','I','F','F'};
    DWORD size=0;
    char kind[8]={'W','A','V','E','f','m','t',' '};
    DWORD len=16;
    WORD codec=1,channels=1;
    DWORD hz=rate,bytes=rate*2;
    WORD stride=2,bits=16;
    char data[4]={'d','a','t','a'};
    DWORD count=0;
};
static_assert(sizeof(Header)==44);
}
vector<BYTE> synth(int index,int theme,int volume){
    constexpr int pairs[][2]={{2,9},{9,2},{14,19},{7,14},{2,-3},{4,12},{12,4},{9,14},{0,7},{2,14},{16,12},{9,16}};
    if(index<0||index>=int(std::size(pairs))||volume<0||volume>100)return {};
    Header h;
    int durationMs = theme==2 ? 39 : theme==3 ? 36 : 32;
    int count=rate*durationMs/100;
    h.count=count*2;
    h.size=h.count+36;
    vector<BYTE> bytes(h.size+8);
    memcpy(bytes.data(),&h,sizeof(h));
    for(int i=0;i<count;i++){
        double v=0;
        for(int j=0;j<2;j++){
            double lag = theme==2 ? .079 : theme==3 ? .055 : .045;
            double t=double(i)/rate-j*lag;
            if(t<0) continue;
            double baseHz = theme==2 ? 261.626 : theme==3 ? 523.251 : 392.;
            double phase=6.283185307*t*baseHz*exp2(pairs[index][j]/12.);
            if(theme==3){
                // Crystal bell harmonic profile inspired by optical glass resonance
                v+=(0.78*sin(phase)+0.22*sin(phase*2.756)+0.09*sin(phase*4.01))*
                   (1-exp(-t*380))*exp(-t*19.5)*(j?.72:1.);
            }else{
                v+=(sin(phase)+.14*sin(phase*2.002))*(1-exp(-t*260))*exp(-t*(theme==2?15:21))*(j?.7:1.);
            }
        }
        short sample=short(v*volume*94*std::min(1.,(count-i)/660.));
        memcpy(bytes.data()+44+i*2,&sample,2);
    }
    return bytes;
}
bool loadWave(const wstring& name,vector<BYTE>& dst,int volume){
    if(!local(name)||!lower(name).ends_with(L".wav")||volume<0||volume>100)return false;
    HANDLE f=CreateFileW(name.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    Header h; DWORD n=0; LARGE_INTEGER len{};
    bool ok=GetFileSizeEx(f,&len)&&len.QuadPart>44&&len.QuadPart<=384044&&ReadFile(f,&h,44,&n,nullptr)&&n==44&&
        !memcmp(h.riff,"RIFF",4)&&!memcmp(h.kind,"WAVEfmt ",8)&&!memcmp(h.data,"data",4)&&h.len==16&&h.codec==1&&h.bits==16&&
        (h.channels==1||h.channels==2)&&h.hz>=8000&&h.hz<=48000&&h.stride==2*h.channels&&h.bytes==h.hz*h.stride&&
        h.count==len.QuadPart-44&&h.size==h.count+36&&h.count<=2*h.bytes&&h.count%h.stride==0;
    if(ok){
        dst.resize(h.count+44);
        memcpy(dst.data(),&h,44);
        ok=ReadFile(f,dst.data()+44,h.count,&n,nullptr)&&n==h.count;
    }
    CloseHandle(f);
    if(ok) for(size_t i=44;i<dst.size();i+=2){
        short s;memcpy(&s,dst.data()+i,2);s=short(s*volume/100);memcpy(dst.data()+i,&s,2);
    }
    return ok;
}
void stopCues(){
    if(!current.empty())PlaySoundW(nullptr,nullptr,0);
    current.clear();
}
void playCue(int index,bool preview){
    auto& c=app.cfg;
    if(app.testing||app.locked||app.quitting||!c.volume||index<0||index>=12||
       (!preview&&(!c.sounds||!(c.cues&(1<<index))||quietNow(index==FileTone?Transfer:index==RestoreTone?Workspace:index==Attached||index==Detached?System:Dock))))return;
    stopCues();
    if(c.sounds==4){
        if(!loadWave(c.wave,current,c.volume)){
            current.clear();
            if(preview)warn(app.fly,L"Local WAV unavailable. Select a new file.");
            return;
        }
    }else current=synth(index,c.sounds,c.volume);
    if(!PlaySoundW(reinterpret_cast<const wchar_t*>(current.data()),nullptr,SND_ASYNC|SND_MEMORY|SND_NODEFAULT)&&preview)
        warn(app.fly,L"Windows could not play this cue.");
}
void chooseWave(HWND h){
    if(app.testing)return;
    wchar_t file[2049]{};
    OPENFILENAMEW o{sizeof o};o.hwndOwner=h;o.lpstrFile=file;o.nMaxFile=2049;
    o.lpstrFilter=L"16-bit PCM WAV, up to 2 seconds\0*.wav\0";o.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT;
    if(!GetOpenFileNameW(&o))return;
    vector<BYTE> data;
    if(!loadWave(file,data,100))return warn(h,L"Choose a local PCM WAV up to two seconds, 16-bit mono or stereo, 8–48 kHz, standard 44-byte header.");
    auto old=app.cfg.wave;
    app.cfg.wave=file;
    saveChoice(&Settings::sounds,4);
    if(app.cfg.sounds!=4)app.cfg.wave=old;
}
