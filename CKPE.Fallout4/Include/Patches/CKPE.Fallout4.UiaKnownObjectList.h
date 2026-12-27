#pragma once
#include <objbase.h>
#include "native_provider.hpp"
#include <cwchar>
#include <string>

namespace ck_uia {

inline bool ObjectWindowOptInEnabled() noexcept {
 try {
  wchar_t exe[32768]{};
  auto n=GetModuleFileNameW(nullptr,exe,32768);
  if(!n||n>=32768)return false;
  auto* slash=wcsrchr(exe,L'\\');
  if(!slash)return false;
  slash[1]=0;
  std::wstring marker=std::wstring(exe)+L"CKPEPlugins\\ckpe-uia.experimental.enable";
  auto attr=GetFileAttributesW(marker.c_str());
  return attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_DIRECTORY);
 }catch(...){return false;}
}

inline bool AttachKnownObjectList(HWND parent,HWND list) noexcept {
 if(!IsWindow(parent)||!IsWindow(list)||GetParent(list)!=parent||GetDlgCtrlID(list)!=1041)return false;
 DWORD ownerPid=0,parentPid=0;
 auto tid=GetCurrentThreadId(),pid=GetCurrentProcessId();
 if(GetWindowThreadProcessId(parent,&parentPid)!=tid||parentPid!=pid)return false;
 if(GetWindowThreadProcessId(list,&ownerPid)!=tid||ownerPid!=pid)return false;
 wchar_t cls[64]{};
 if(!GetClassNameW(list,cls,64)||_wcsicmp(cls,WC_LISTVIEWW)!=0)return false;
 const auto style=GetWindowLongPtrW(list,GWL_STYLE);
 if((style&LVS_TYPEMASK)!=LVS_REPORT||(style&LVS_OWNERDATA))return false;
 APTTYPE apt{};APTTYPEQUALIFIER qualifier{};
 if(FAILED(CoGetApartmentType(&apt,&qualifier))||(apt!=APTTYPE_STA&&apt!=APTTYPE_MAINSTA))return false;
 return Provider::Attach(list);
}

}
