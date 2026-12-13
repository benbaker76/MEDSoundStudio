// A minimal <windows.h> stand-in for building the discoDSP HighLife engine
// (third_party/highlife) on non-Windows platforms. Only on the include path
// when not building for Windows (libmed/CMakeLists.txt); MSVC uses the real
// header.
//
// It declares just what the compiled upstream files name: the handle and
// struct types, and the window / GDI / menu / dialog / critical-section calls
// of HighLife's constructor, editor and window procedures. Those calls do
// nothing here: libmed builds HighLife's engine without its Win32 editor
// (docs/PLAN.md, HighLife). MessageBox answers IDNO / IDOK without showing
// anything (HighLife asks "Load as stereo?" for .raw files: no = mono).
#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "hl_crt.h"

// ---- basic types -----------------------------------------------------------
typedef int BOOL;
typedef unsigned char BYTE;
typedef unsigned char UCHAR;
typedef unsigned short WORD;
typedef uint32_t DWORD;
typedef unsigned int UINT;
typedef int32_t LONG;
typedef intptr_t LONG_PTR;
typedef uintptr_t UINT_PTR;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM;
typedef intptr_t LRESULT;
typedef void* LPVOID;
typedef void* HANDLE;
typedef char CHAR;
typedef char* LPSTR;
typedef const char* LPCSTR;
typedef DWORD COLORREF;

struct HWND__;    typedef HWND__* HWND;
struct HDC__;     typedef HDC__* HDC;
struct HBITMAP__; typedef HBITMAP__* HBITMAP;
struct HCURSOR__; typedef HCURSOR__* HCURSOR;
struct HMENU__;   typedef HMENU__* HMENU;
struct HINSTANCE__; typedef HINSTANCE__* HINSTANCE;
struct HICON__;   typedef HICON__* HICON;
struct HBRUSH__;  typedef HBRUSH__* HBRUSH;
typedef void* HGDIOBJ;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#define WINAPI
#define APIENTRY
#define CALLBACK

#ifndef _MAX_PATH
#define _MAX_PATH 260
#endif
#ifndef MAX_PATH
#define MAX_PATH 260
#endif

#define LOWORD(l) ((WORD)(((uintptr_t)(l)) & 0xffff))
#define HIWORD(l) ((WORD)((((uintptr_t)(l)) >> 16) & 0xffff))
#define MAKEINTRESOURCE(i) ((LPSTR)((uintptr_t)((WORD)(i))))

struct POINT { LONG x; LONG y; };
struct RECT { LONG left; LONG top; LONG right; LONG bottom; };
struct PAINTSTRUCT { HDC hdc; BOOL fErase; RECT rcPaint; BOOL fRestore; BOOL fIncUpdate; BYTE rgbReserved[32]; };

typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
struct WNDCLASS {
    UINT style; WNDPROC lpfnWndProc; int cbClsExtra; int cbWndExtra; HINSTANCE hInstance;
    HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR lpszMenuName; LPCSTR lpszClassName;
};

struct MENUITEMINFO {
    UINT cbSize; UINT fMask; UINT fType; UINT fState; UINT wID; HMENU hSubMenu;
    HBITMAP hbmpChecked; HBITMAP hbmpUnchecked; UINT_PTR dwItemData; LPSTR dwTypeData; UINT cch;
};

struct OPENFILENAME {
    DWORD lStructSize; HWND hwndOwner; HINSTANCE hInstance; LPCSTR lpstrFilter; LPSTR lpstrCustomFilter;
    DWORD nMaxCustFilter; DWORD nFilterIndex; LPSTR lpstrFile; DWORD nMaxFile; LPSTR lpstrFileTitle;
    DWORD nMaxFileTitle; LPCSTR lpstrInitialDir; LPCSTR lpstrTitle; DWORD Flags; WORD nFileOffset;
    WORD nFileExtension; LPCSTR lpstrDefExt; LPARAM lCustData; void* lpfnHook; LPCSTR lpTemplateName;
};

// ---- constants -------------------------------------------------------------
#define MB_OK 0x0u
#define MB_YESNO 0x4u
#define MB_ICONERROR 0x10u
#define MB_ICONQUESTION 0x20u
#define MB_ICONWARNING 0x30u
#define MB_ICONINFORMATION 0x40u
#define IDOK 1
#define IDYES 6
#define IDNO 7

#define IDC_ARROW MAKEINTRESOURCE(32512)
#define IDC_IBEAM MAKEINTRESOURCE(32513)
#define IDC_SIZENWSE MAKEINTRESOURCE(32642)
#define IDC_SIZEWE MAKEINTRESOURCE(32644)
#define IDC_SIZENS MAKEINTRESOURCE(32645)
#define IDC_SIZEALL MAKEINTRESOURCE(32646)

#define GWL_USERDATA (-21)
#define GWLP_USERDATA (-21)
#define WM_PAINT 0x000F
#define WM_CLOSE 0x0010
#define WM_ERASEBKGND 0x0014
#define WM_COMMAND 0x0111
#define WM_TIMER 0x0113
#define WM_MOUSEMOVE 0x0200
#define WM_LBUTTONDOWN 0x0201
#define WM_LBUTTONUP 0x0202
#define WS_CHILD 0x40000000L
#define WS_VISIBLE 0x10000000L
#define SRCCOPY 0x00CC0020u
#define MIIM_ID 0x2u
#define MIIM_TYPE 0x10u
#define MIIM_SUBMENU 0x4u
#define MFT_STRING 0x0u
#define MFT_SEPARATOR 0x800u
#define TPM_LEFTALIGN 0x0u
#define OFN_EXPLORER 0x80000u
#define OFN_ALLOWMULTISELECT 0x200u

// ---- calls: no-ops (no Win32 editor in libmed) -------------------------------
inline int MessageBox(HWND, LPCSTR, LPCSTR, UINT type) { return (type & MB_YESNO) ? IDNO : IDOK; }
inline HCURSOR LoadCursor(HINSTANCE, LPCSTR) { return nullptr; }
inline HBITMAP LoadBitmap(HINSTANCE, LPCSTR) { return nullptr; }
inline BOOL DeleteObject(HGDIOBJ) { return TRUE; }
inline HGDIOBJ SelectObject(HDC, HGDIOBJ) { return nullptr; }
inline HDC CreateCompatibleDC(HDC) { return nullptr; }
inline BOOL DeleteDC(HDC) { return TRUE; }
inline BOOL BitBlt(HDC, int, int, int, int, HDC, int, int, DWORD) { return TRUE; }
inline HDC BeginPaint(HWND, PAINTSTRUCT* ps) { if (ps) std::memset(ps, 0, sizeof *ps); return nullptr; }
inline BOOL EndPaint(HWND, const PAINTSTRUCT*) { return TRUE; }
inline BOOL GetCursorPos(POINT* p) { if (p) p->x = p->y = 0; return TRUE; }
inline BOOL ScreenToClient(HWND, POINT*) { return TRUE; }
inline BOOL ClientToScreen(HWND, POINT*) { return TRUE; }
inline LONG_PTR GetWindowLongPtr(HWND, int) { return 0; }
inline LONG SetWindowLong(HWND, int, LONG_PTR) { return 0; }
inline LRESULT DefWindowProc(HWND, UINT, WPARAM, LPARAM) { return 0; }
inline unsigned short RegisterClass(const WNDCLASS*) { return 1; }
inline BOOL UnregisterClass(LPCSTR, HINSTANCE) { return TRUE; }
inline HWND CreateWindowEx(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID) { return nullptr; }
inline BOOL DestroyWindow(HWND) { return TRUE; }
inline UINT_PTR SetTimer(HWND, UINT_PTR, UINT, void*) { return 0; }
inline BOOL KillTimer(HWND, UINT_PTR) { return TRUE; }
inline HWND GetForegroundWindow() { return nullptr; }
inline HMENU CreatePopupMenu() { return nullptr; }
inline BOOL DestroyMenu(HMENU) { return TRUE; }
inline BOOL InsertMenuItem(HMENU, UINT, BOOL, const MENUITEMINFO*) { return TRUE; }
inline BOOL TrackPopupMenu(HMENU, UINT, int, int, int, HWND, const RECT*) { return FALSE; }
inline BOOL GetOpenFileName(OPENFILENAME*) { return FALSE; }
inline BOOL GetSaveFileName(OPENFILENAME*) { return FALSE; }
inline BOOL CreateDirectory(LPCSTR, void*) { return FALSE; }
inline BOOL SetCurrentDirectory(LPCSTR) { return FALSE; }
inline BOOL DeleteFile(LPCSTR path) { return std::remove(path) == 0; }

// ---- critical sections: never entered (MED built crs_lock / crs_unlock,
// 0x40E0F0 / 0x40E100, empty; libmed does the same in HighLifeStubs.cpp) ----
struct CRITICAL_SECTION { int unused; };
inline void InitializeCriticalSection(CRITICAL_SECTION*) {}
inline void DeleteCriticalSection(CRITICAL_SECTION*) {}
inline void EnterCriticalSection(CRITICAL_SECTION*) {}
inline void LeaveCriticalSection(CRITICAL_SECTION*) {}
