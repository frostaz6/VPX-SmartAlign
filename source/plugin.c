#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdbool.h>
#include <strsafe.h>

#ifndef HOST_HASH
#define HOST_HASH "0FADE422A9F6A0AEEFA743220B3C13CB631BF73826DC8D39BC6A015B0469634D"
#endif
#define N 32768
static wchar_t path[N], home[N], old[N], value[N], profile[N], logFile[N];
// One decision path for the settings window, private launch and automatic plugin.
// 0 incompatible, 1 verified, 2 undecided, 3 opted in, 4 skipped.
static bool fingerprint(const wchar_t *path,char hex[65]) {
    FILE *f=_wfopen(path,L"rb");
    if (!f) return false;
    HCRYPTPROV provider=0;
    HCRYPTHASH hash=0;
    BYTE block[16384], digest[32];
    DWORD size=sizeof digest;
    bool ok=CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)
        && CryptCreateHash(provider,CALG_SHA_256,0,0,&hash);
    size_t got;
    while (ok && (got=fread(block,1,sizeof block,f))!=0)
        ok=CryptHashData(hash,block,(DWORD)got,0);
    ok=ok && !ferror(f) && CryptGetHashParam(hash,HP_HASHVAL,digest,&size,0);
    fclose(f);
    if(hash) CryptDestroyHash(hash);
    if(provider) CryptReleaseContext(provider,0);
    if(!ok) return false;

    for(int i=0;i<32;i++) sprintf(hex+2*i,"%02X",digest[i]);
    return true;
}
static bool candidate(const wchar_t *exe,DWORD *ms,DWORD *ls){
    FILE *f=_wfopen(exe,L"rb");
    if(!f)return false;
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    bool ok=fread(&dos,1,sizeof dos,f)==sizeof dos && dos.e_magic==IMAGE_DOS_SIGNATURE &&
        dos.e_lfanew>0 && !fseek(f,dos.e_lfanew,SEEK_SET) && fread(&nt,1,sizeof nt,f)==sizeof nt &&
        nt.Signature==IMAGE_NT_SIGNATURE && nt.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64 &&
        nt.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC && !(nt.FileHeader.Characteristics&IMAGE_FILE_DLL);
    fclose(f);
    if(!ok)return false;
    DWORD ignored=0,n=GetFileVersionInfoSizeW(exe,&ignored);
    if(!n)return false;
    void *data=malloc(n);
    if(!data)return false;
    VS_FIXEDFILEINFO *v=NULL;
    WORD *langs=NULL;
    UINT len=0;
    ok=GetFileVersionInfoW(exe,0,n,data) && VerQueryValueW(data,L"\\",(void**)&v,&len)
        && len>=sizeof(*v) && v->dwSignature==VS_FFI_SIGNATURE;
    if(ok){
        *ms=v->dwFileVersionMS;*ls=v->dwFileVersionLS;
        ok=(*ms>MAKELONG(8,10) || (*ms==MAKELONG(8,10) && *ls>=MAKELONG(5436,1)));
    }
    bool product=false;
    if(ok && VerQueryValueW(data,L"\\VarFileInfo\\Translation",(void**)&langs,&len)){
        for(UINT i=0;i+1<len/sizeof(WORD);i+=2){
            wchar_t key[96],*name=NULL;UINT chars=0;
            swprintf(key,96,L"\\StringFileInfo\\%04x%04x\\ProductName",langs[i],langs[i+1]);
            if(VerQueryValueW(data,key,(void**)&name,&chars) && chars &&
                wcsstr(name,L"Visual Pinball") && wcsstr(name,L"BGFX"))product=true;
        }
    }
    free(data);
    return ok && product;
}
__declspec(dllexport) int SmartAlignCheckBuild(const wchar_t *exe,const wchar_t *root,int ask){
    char hex[65];
    const wchar_t *name=wcsrchr(exe,L'\\');
    if(!name || _wcsicmp(name+1,L"VPinballX_BGFX64.exe") || !fingerprint(exe,hex))return 0;
    if(!strcmp(hex,HOST_HASH))return 1;
    DWORD ms=0,ls=0;
    if(!candidate(exe,&ms,&ls))return 0;
    wchar_t file[N],message[768];
    if(FAILED(StringCchPrintfW(file,N,L"%ls\\settings\\compat-%hs.txt",root,hex)))return 0;
    FILE *f=_wfopen(file,L"rb");
    char decision[16]={0};
    if(f){fread(decision,1,sizeof(decision)-1,f);fclose(f);}
    int state=!strcmp(decision,"allow")?3:!strcmp(decision,"skip")?4:2;
    if(!ask || (ask==1 && state!=2))return state;
    StringCchPrintfW(message,768,L"VPX BGFX %u.%u.%u.%u has not been verified with VPX SmartAlign.\n\n"
        L"Try VR alignment with this build? Tracking or table placement may be wrong if VPX changed its controller handling.\n\n"
        L"Yes enables a trial. No skips alignment. SmartAlign remembers your choice for this executable only. "
        L"Delete the saved compatibility choice with VPX closed to change it. Cancel keeps your previous choice.",
        HIWORD(ms),LOWORD(ms),HIWORD(ls),LOWORD(ls));
    int answer=MessageBoxW(NULL,message,L"VPX SmartAlign  /  Untested VPX build",
        MB_YESNOCANCEL|MB_ICONWARNING|MB_DEFBUTTON2|MB_SETFOREGROUND);
    if(answer!=IDYES && answer!=IDNO)return state;
    f=_wfopen(file,L"wb");
    bool saved=false;
    if(f){bool wrote=fputs(answer==IDYES?"allow":"skip",f)>=0;saved=fclose(f)==0 && wrote;}
    if(!saved){
        MessageBoxW(NULL,L"Could not save your choice in SmartAlign settings. Alignment was skipped.",L"VPX SmartAlign",MB_ICONWARNING);
        return 2;
    }
    return answer==IDYES?3:4;
}
static bool prepend(const wchar_t *key,const wchar_t *item) {
    old[0]=0;
    if(GetEnvironmentVariableW(key,old,N)>=N) return false;
    if(FAILED(StringCchPrintfW(value,N,L"%ls%ls%ls",item,*old?L";":L"",old))) return false;
    return SetEnvironmentVariableW(key,value)!=0;
}
__declspec(dllexport) void SmartAlignPluginLoad(uint32_t session,const void *api) {
    (void)session; (void)api;
    if(GetEnvironmentVariableW(L"SMARTALIGN_PROFILE",value,N))return;
    DWORD len=GetModuleFileNameW(NULL,value,N);
    if(!len || len>=N || !wcsrchr(value,L'\\') ||
       _wcsicmp(wcsrchr(value,L'\\')+1,L"VPinballX_BGFX64.exe"))return;
    HMODULE mod;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCWSTR)&SmartAlignPluginLoad,&mod)) return;
    DWORD n=GetModuleFileNameW(mod,path,N);
    if(!n || n>=N || !wcsrchr(path,L'\\')) return;
    *wcsrchr(path,L'\\')=0;
    if(FAILED(StringCchCopyW(home,N,path)))return;
    FILE *f;
    if(FAILED(StringCchPrintfW(profile,N,L"%ls\\settings\\cabinet.txt",home)) ||
       FAILED(StringCchPrintfW(logFile,N,L"%ls\\settings\\alignment.log",home)) ||
       FAILED(StringCchPrintfW(path,N,L"%ls\\layer\\SmartAlign.dll",home)) ||
       GetFileAttributesW(profile)==INVALID_FILE_ATTRIBUTES || GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES) return;
    int state=SmartAlignCheckBuild(value,home,1);
    if(state!=1 && state!=3){
        f=_wfopen(logFile,L"a");
        if(f){fprintf(f,"Alignment skipped. %s See the SmartAlign settings folder.\n",
            state==0?"Expected a Windows x64 VPX BGFX build from 10.8.1.5436 onward.":"Untested build not enabled.");fclose(f);}
        return;
    }
    *wcsrchr(path,L'\\')=0;
    if(state==3){if(!SetEnvironmentVariableW(L"SMARTALIGN_TRIAL",L"1"))return;}
    else SetEnvironmentVariableW(L"SMARTALIGN_TRIAL",NULL);
    if(!SetEnvironmentVariableW(L"SMARTALIGN_LOG",logFile) ||
       !SetEnvironmentVariableW(L"SMARTALIGN_PROFILE",profile) ||
       !prepend(L"XR_API_LAYER_PATH",path) ||
       !prepend(L"XR_ENABLE_API_LAYERS",L"XR_APILAYER_LOCAL_smart_align")) return;
    SetEnvironmentVariableW(L"DISABLE_XR_APILAYER_VIRTUALDESKTOP_OCULUS_COMPATIBILITY",L"1");
    f=_wfopen(logFile,L"a");
    if(f){fprintf(f,"Automatic SmartAlign enabled in VPX (PID %lu).\n",GetCurrentProcessId()); fclose(f);}
}
__declspec(dllexport) void SmartAlignPluginUnload(void) { /* process-local layer remains available */ }
