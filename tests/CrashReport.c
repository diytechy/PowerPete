// When the test program crashes on Windows, says where: the kind of fault, then the functions it was in, innermost first.
// Without this an early end looks the same as a test that ran out of time.
#ifdef _WIN32
#undef NOUSER
#undef NOGDI
#include <windows.h>
#include <dbghelp.h>
#include <stdio.h>
#pragma comment(lib, "dbghelp.lib")
static LONG WINAPI SayWhere(EXCEPTION_POINTERS* e)
{
 void* frames[48]; int count=RtlCaptureStackBackTrace(0,48,frames,NULL); HANDLE self=GetCurrentProcess();
 fprintf(stderr,"CRASH: code %08lX at %p, address %p, thread %lu\n",e->ExceptionRecord->ExceptionCode,e->ExceptionRecord->ExceptionAddress,
  e->ExceptionRecord->NumberParameters>1 ? (void*)e->ExceptionRecord->ExceptionInformation[1] : NULL,GetCurrentThreadId());
 SymSetOptions(SYMOPT_LOAD_LINES|SYMOPT_UNDNAME); SymInitialize(self,NULL,TRUE);
 for (int i=0;i<count;i++)
 {
  union { SYMBOL_INFO info; char room[sizeof(SYMBOL_INFO)+256]; } s; IMAGEHLP_LINE64 line; DWORD64 in=0; DWORD off=0;
  ZeroMemory(&s,sizeof(s)); s.info.SizeOfStruct=sizeof(SYMBOL_INFO); s.info.MaxNameLen=255; ZeroMemory(&line,sizeof(line)); line.SizeOfStruct=sizeof(line);
  BOOL named=SymFromAddr(self,(DWORD64)frames[i],&in,&s.info), placed=SymGetLineFromAddr64(self,(DWORD64)frames[i],&off,&line);
  fprintf(stderr," %s %s:%lu\n",named ? s.info.Name : "?",placed ? line.FileName : "?",placed ? line.LineNumber : 0);
 }
 fflush(stderr); return EXCEPTION_CONTINUE_SEARCH;
}
void CoopReportCrashes(void) { SetUnhandledExceptionFilter(SayWhere); }
#else
void CoopReportCrashes(void) {}
#endif
